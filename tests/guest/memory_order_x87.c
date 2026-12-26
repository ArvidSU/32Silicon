#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* memory_order.c with every shared value moved by fldl and fstpl, or by movhps: these loads and stores are seen in
   program order too. */

#define SLOTS 256

struct line { volatile uint32_t v; uint32_t pad[31]; };
struct wide { volatile double v; uint32_t pad[30]; };

static struct line tail __attribute__((aligned(128)));
static struct wide ready[SLOTS] __attribute__((aligned(128))), data[SLOTS] __attribute__((aligned(128)));
static struct wide sequence __attribute__((aligned(128))), pair[2] __attribute__((aligned(128)));
static volatile uint32_t stop;
static uint32_t rounds;

static inline __attribute__((always_inline)) void put(volatile double *p, double x, int sse)
{
    if (sse) __asm__ volatile("movhps %1, %%xmm0\n movhps %%xmm0, %0" : "=m"(*p) : "m"(x) : "xmm0");
    else __asm__ volatile("fldl %1\n fstpl %0" : "=m"(*p) : "m"(x));
}

static void *flag_writer(void *a)
{
    int sse = a != NULL;
    for (uint32_t i = 1; i <= rounds; ++i) {
        while (i - tail.v > SLOTS - 1) {}
        put(&data[i * 37 % SLOTS].v, i, sse);
        put(&ready[i % SLOTS].v, i, sse);
    }
    return a;
}

static uint32_t flag_reader(int sse)
{
    uint32_t bad = 0;
    for (uint32_t i = 1; i <= rounds; ++i) {
        double flag, value;
        do {
            if (sse)
                __asm__ volatile("movhps %2, %%xmm0\n movhps %3, %%xmm1\n movhps %%xmm0, %0\n movhps %%xmm1, %1"
                                 : "=m"(flag), "=m"(value) : "m"(ready[i % SLOTS].v), "m"(data[i * 37 % SLOTS].v) : "xmm0", "xmm1");
            else
                __asm__ volatile("fldl %2\n fldl %3\n fstpl %1\n fstpl %0"
                                 : "=m"(flag), "=m"(value) : "m"(ready[i % SLOTS].v), "m"(data[i * 37 % SLOTS].v));
        } while (flag != i);
        if (value != i) ++bad;
        tail.v = i;
    }
    return bad;
}

static void *seq_writer(void *a)
{
    int sse = a != NULL;
    for (uint32_t i = 1; !stop; ++i) {
        put(&sequence.v, 2.0 * i - 1, sse);
        put(&pair[0].v, i, sse);
        put(&pair[1].v, i, sse);
        put(&sequence.v, 2.0 * i, sse);
        for (volatile int k = 0; k < 20; ++k) {}
    }
    return a;
}

static uint32_t seq_reader(int sse)
{
    uint32_t bad = 0;
    for (uint32_t i = 0; i < 4 * rounds; ++i) {
        double before, a, b, after;
        if (sse)
            __asm__ volatile("movhps %4, %%xmm0\n movhps %5, %%xmm1\n movhps %6, %%xmm2\n movhps %7, %%xmm3\n"
                             "movhps %%xmm0, %0\n movhps %%xmm1, %1\n movhps %%xmm2, %2\n movhps %%xmm3, %3"
                             : "=m"(before), "=m"(a), "=m"(b), "=m"(after)
                             : "m"(sequence.v), "m"(pair[0].v), "m"(pair[1].v), "m"(sequence.v) : "xmm0", "xmm1", "xmm2", "xmm3");
        else
            __asm__ volatile("fldl %4\n fldl %5\n fldl %6\n fldl %7\n fstpl %3\n fstpl %2\n fstpl %1\n fstpl %0"
                             : "=m"(before), "=m"(a), "=m"(b), "=m"(after)
                             : "m"(sequence.v), "m"(pair[0].v), "m"(pair[1].v), "m"(sequence.v));
        if (before == after && !((uint64_t)before & 1) && (a != b || a != before / 2)) ++bad;
    }
    stop = 1;
    return bad;
}

static void run(const char *name, void *(*writer)(void *), uint32_t (*reader)(int), int sse)
{
    for (unsigned k = 0; k < SLOTS; ++k) data[k].v = ready[k].v = 0;
    pair[0].v = pair[1].v = sequence.v = 0;
    tail.v = stop = 0;
    pthread_t thread;
    if (pthread_create(&thread, NULL, writer, sse ? &tail : NULL)) exit(1);
    uint32_t bad = reader(sse);
    pthread_join(thread, NULL);
    if (bad) printf("%s, %s: %u stale reads in %u\n", name, sse ? "movhps" : "x87", bad, rounds);
    else printf("%s, %s: in order\n", name, sse ? "movhps" : "x87");
}

int main(void)
{
    const char *count = getenv("MEMORY_ORDER_ROUNDS");
    rounds = count ? (uint32_t)strtoul(count, NULL, 10) : 1000000;
    for (int sse = 0; sse < 2; ++sse) {
        run("flag", flag_writer, flag_reader, sse);
        run("sequence lock", seq_writer, seq_reader, sse);
    }
    return 0;
}
