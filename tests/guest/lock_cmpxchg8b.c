// lock cmpxchg8b: success and failure on aligned and misaligned operands, ZF set from the comparison and the other
// flags kept, and a 64-bit counter several threads increment with it.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

static int cas8(volatile uint64_t *p, uint64_t *expected, uint64_t desired, int carry, unsigned *flags)
{
    uint32_t lo = (uint32_t)*expected, hi = (uint32_t)(*expected >> 32);
    uint32_t dlo = (uint32_t)desired, dhi = (uint32_t)(desired >> 32);
    unsigned char zf;
    unsigned fl;
    if (carry) __asm__ volatile("stc" ::: "cc");
    else __asm__ volatile("clc" ::: "cc");
    __asm__ volatile("lock cmpxchg8b %1\n\tsetz %2\n\tpushfl\n\tpopl %3"
                     : "+a"(lo), "+m"(*p), "=m"(zf), "=m"(fl), "+d"(hi)
                     : "b"(dlo), "c"(dhi)
                     : "memory", "cc");
    *expected = (uint64_t)hi << 32 | lo;
    *flags = fl;
    return zf;
}

static volatile uint64_t counter __attribute__((aligned(8)));

static void *adder(void *arg)
{
    (void)arg;
    for (int k = 0; k < 20000; ++k) {
        uint64_t seen = counter;
        unsigned fl;
        while (!cas8(&counter, &seen, seen + 0x100000001ull, 0, &fl)) {
        }
    }
    return NULL;
}

int main(void)
{
    static uint8_t raw[32] __attribute__((aligned(8)));
    volatile uint64_t *aligned = (volatile uint64_t *)(void *)raw;
    volatile uint64_t *misaligned = (volatile uint64_t *)(void *)(raw + 12);
    volatile uint64_t *cases[2] = {aligned, misaligned};
    for (int c = 0; c < 2; ++c) {
        volatile uint64_t *p = cases[c];
        *p = 0x1122334455667788ull;
        uint64_t want = 0x1122334455667788ull;
        unsigned fl;
        int ok = cas8(p, &want, 0xaabbccdd00000001ull, 1, &fl);
        printf("%s success: zf %d cf kept %d stored %llx\n", c ? "misaligned" : "aligned", ok, fl & 1, (unsigned long long)*p);
        want = 0x1234;
        ok = cas8(p, &want, 0x5555, 0, &fl);
        printf("%s failure: zf %d cf kept %d read back %llx memory %llx\n", c ? "misaligned" : "aligned", ok, fl & 1,
               (unsigned long long)want, (unsigned long long)*p);
    }
    pthread_t t[4];
    for (int k = 0; k < 4; ++k) pthread_create(&t[k], NULL, adder, NULL);
    for (int k = 0; k < 4; ++k) pthread_join(t[k], NULL);
    printf("counter %llx\n", (unsigned long long)counter);
    return 0;
}
