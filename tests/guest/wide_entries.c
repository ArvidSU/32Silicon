#include <mach/mach.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xmmintrin.h>

/* A loop of several blocks that carries packed sums from one to the next, entered from several places, whose code changes
   between runs, in its own loop, in the read-only code of the program after it became writable, and by another thread. */
#define SIDE 65536

extern uint8_t loop_code[], loop_first[], loop_second[], loop_end[];
__asm__(".text\n .space 65536\n"
        ".globl _loop_code\n_loop_code:\n"
        " movl 4(%esp), %ecx\n movl 8(%esp), %edx\n xorl %eax, %eax\n"
        " movaps (%edx), %xmm0\n movaps 16(%edx), %xmm1\n movaps 32(%edx), %xmm3\n xorps %xmm4, %xmm4\n"
        " testl $2, %ecx\n jz 4f\n"
        "1: addps %xmm1, %xmm0\n movaps %xmm0, %xmm2\n mulps %xmm3, %xmm1\n"
        " .byte 0x05\n.globl _loop_first\n_loop_first: .long 3\n"
        " testl $1, %ecx\n jz 2f\n"
        " subps %xmm3, %xmm2\n"
        "2: addps %xmm2, %xmm4\n"
        " .byte 0x05\n.globl _loop_second\n_loop_second: .long 5\n"
        " pushl %ebx\n movl 48(%edx), %ebx\n testl %ebx, %ebx\n jz 3f\n movb %cl, (%ebx)\n"
        "3: popl %ebx\n"
        "4: shufps $0x39, %xmm4, %xmm4\n"
        " decl %ecx\n jg 1b\n"
        " movaps %xmm4, 64(%edx)\n movaps %xmm1, 80(%edx)\n ret\n"
        ".globl _loop_end\n_loop_end:\n"
        " .space 32768\n"
        ".globl _spin_code\n_spin_code:\n"
        " movl 4(%esp), %edx\n movaps (%edx), %xmm0\n movaps 16(%edx), %xmm1\n"
        "1: xorps %xmm1, %xmm0\n testl $1, 32(%edx)\n jz 2f\n shufps $0x39, %xmm0, %xmm0\n"
        "2: xorps %xmm0, %xmm1\n .byte 0xb8\n.globl _spin_value\n_spin_value: .long 0\n testl %eax, %eax\n jz 1b\n"
        " movaps %xmm0, (%edx)\n ret\n .space 65536\n");
extern uint8_t spin_code[], spin_value[];

typedef unsigned loop_fn(int count, void *data);
static uint32_t data[24] __attribute__((aligned(16)));

static unsigned run(uint8_t *code, int count, uint32_t *writes, uint32_t *hash)
{
    for (int k = 0; k < 12; ++k) ((float *)data)[k] = (float)(k * 7 % 5 + 1) / 4.0f + (k >= 8 ? 0.25f : 0.0f);
    data[12] = (uint32_t)writes;
    unsigned sum = ((loop_fn *)(void *)code)(count, data);
    *hash = 0;
    for (int k = 16; k < 24; ++k) *hash = *hash * 31 + data[k];
    return sum;
}

/* the same sums, without code that changes */
static uint32_t reference(int count)
{
    float a[4], b[4], c[4], s[4] = {0, 0, 0, 0}, t[4];
    for (int k = 0; k < 4; ++k) {
        a[k] = (float)(k * 7 % 5 + 1) / 4.0f;
        b[k] = (float)((k + 4) * 7 % 5 + 1) / 4.0f;
        c[k] = (float)((k + 8) * 7 % 5 + 1) / 4.0f + 0.25f;
    }
    int skip = !(count & 2);
    do {
        if (!skip)
            for (int k = 0; k < 4; ++k) {
                volatile float x = a[k] + b[k], y;
                a[k] = x;
                y = b[k] * c[k];
                b[k] = y;
                x = count & 1 ? a[k] - c[k] : a[k];
                y = s[k] + x;
                s[k] = y;
            }
        skip = 0;
        memcpy(t, s, 16);
        for (int k = 0; k < 4; ++k) s[k] = t[(k + 1) & 3];
    } while (--count > 0);
    uint32_t hash = 0, u[4];
    memcpy(u, s, 16);
    for (int k = 0; k < 4; ++k) hash = hash * 31 + u[k];
    memcpy(u, b, 16);
    for (int k = 0; k < 4; ++k) hash = hash * 31 + u[k];
    return hash;
}

static void check(const char *name, uint8_t *code)
{
    uint32_t *first = (uint32_t *)(void *)(code + (loop_first - loop_code)), *second = (uint32_t *)(void *)(code + (loop_second - loop_code));
    unsigned bad = 0, wrong = 0;
    for (int round = 0; round < 40; ++round) {
        if (round) *(round & 1 ? first : second) += (uint32_t)round;
        for (int count = 1; count < 24; ++count) {
            int own = round % 3 == 2;
            uint32_t hash, add = *second, want = 0;
            for (int k = count; k; --k) {
                if (k == count && !(k & 2)) continue;
                want += *first + add;
                if (own) add = (add & ~255u) | (uint32_t)k;
            }
            bad += run(code, count, own ? second : NULL, &hash) != want;
            wrong += hash != reference(count);
        }
    }
    printf("%s: %u integer and %u packed results differ\n", name, bad, wrong);
}

static volatile int left;

static void *spin(void *unused)
{
    static uint32_t values[12] __attribute__((aligned(16))) = {1, 2, 3, 4, 5, 6, 7, 8};
    unsigned value = ((unsigned (*)(void *))(void *)spin_code)(values);
    left = (int)value;
    return unused;
}

static int make_writable(void *code)
{
    return vm_protect(mach_task_self(), (vm_address_t)code & ~4095u, 8192, FALSE, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE | VM_PROT_COPY);
}

int main(void)
{
    size_t size = (size_t)(loop_end - loop_code);
    uint8_t *code = mmap(NULL, SIDE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
    memcpy(code, loop_code, size);
    check("writable code", code);

    uint32_t hash;
    unsigned sum = 0;
    for (int k = 0; k < 100; ++k) sum += run(loop_code, 22, NULL, &hash);
    printf("read-only code: %u %d\n", sum, hash == reference(22));
    if (make_writable(loop_code)) printf("vm_protect failed\n");
    check("the same, made writable", loop_code);

    pthread_t thread;
    pthread_create(&thread, NULL, spin, NULL);
    usleep(50000);
    int before = left;
    if (make_writable(spin_code)) printf("vm_protect failed\n");
    *(uint32_t *)(void *)spin_value = 7;
    for (int k = 0; k < 500 && !left; ++k) usleep(10000);
    printf("a loop another thread changes: %d %d\n", before, left);
    return 0;
}
