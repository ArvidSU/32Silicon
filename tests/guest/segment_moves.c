#include <architecture/i386/table.h>
#include <i386/user_ldt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Every size and form of mov through fs, with the segment changed between runs of the same code; and jumps on parity. */
static uint8_t areas[2][64] __attribute__((aligned(16)));

static uint16_t segment(void *at)
{
    uint32_t base = (uint32_t)at, entry[2] = {(base & 0xffff) << 16 | 63, (base & 0xff000000) | 0x0040f200 | (base >> 16 & 0xff)};
    return (uint16_t)(i386_set_ldt(LDT_AUTO_ALLOC, (const union ldt_entry *)entry, 1) << 3 | 7);
}

static __attribute__((noinline)) uint32_t moves(uint16_t fs, uint32_t v, uint32_t at)
{
    uint32_t a = 0, b = v, c = at;
    __asm__ volatile("pushl %%fs\n movw %w3, %%fs\n"
                     "movl %1, %%fs:(%2)\n movw %w1, %%fs:4(%2)\n movb %b1, %%fs:6(%2)\n movb %h1, %%fs:7(,%2,1)\n"
                     "movl $0x01020304, %%fs:8(%2)\n movw $0x0506, %%fs:12(%2)\n movb $7, %%fs:14(%2)\n"
                     "movl %%fs:0, %%eax\n xorl %%fs:4, %%eax\n movw %%fs:8, %%ax\n movb %%fs:14, %%al\n movb %%fs:7(%2), %%ah\n"
                     "movl %%eax, %%fs:32\n movw %%ax, %%fs:36\n movb %%al, %%fs:38\n movl %%fs:32(%2), %1\n movw %%fs:12(%2), %w1\n movb %%fs:6(%2), %b1\n"
                     "popl %%fs"
                     : "+a"(a), "+d"(b), "+c"(c) : "r"((uint32_t)fs) : "cc", "memory");
    return a * 31 + b * 7 + c;
}

static __attribute__((noinline)) int parity(uint32_t a, uint32_t b)
{
    int r = 0;
    __asm__ volatile("testb %b1, %b2\n jp 1f\n orl $1, %0\n1: cmpb %b1, %b2\n jnp 2f\n orl $2, %0\n2: addl %1, %2\n jpe 3f\n orl $4, %0\n"
                     "3: movl %1, %2\n incl %2\n jpo 4f\n orl $8, %0\n4: shll $3, %2\n jp 5f\n orl $16, %0\n5: testb $0x44, %h1\n jp 6f\n orl $32, %0\n6:"
                     : "+S"(r), "+a"(a), "+d"(b) : : "cc");
    return r;
}

int main(void)
{
    uint16_t fs[2] = {segment(areas[0]), segment(areas[1])};
    uint32_t sum = 0, bits = 0;
    int wrong = 0;
    for (uint32_t turn = 0; turn < 3000; ++turn) {
        uint32_t v = turn * 2654435761u;
        sum = sum * 16777619u + moves(fs[turn % 7 == 0], v, turn % 16);
        int p = parity(v, v >> 9);
        bits = bits * 16777619u + (uint32_t)p;
        wrong += (p & 1) != (__builtin_popcount(v & v >> 9 & 0xff) & 1);
        wrong += (p >> 1 & 1) == (__builtin_popcount(((v >> 9) - v) & 0xff) & 1);
        wrong += (p >> 5 & 1) != (__builtin_popcount(v >> 8 & 0x44) & 1);
    }
    for (int k = 0; k < 2; ++k)
        for (int n = 0; n < 64; ++n) printf("%02x%s", areas[k][n], n % 32 == 31 ? "\n" : "");
    printf("%08x %08x, %d wrong\n", sum, bits, wrong);
    return 0;
}
