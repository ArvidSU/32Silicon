#include <libkern/OSAtomic.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef union { double d; uint64_t u; struct { uint32_t low, high; } w; } box;

static const uint64_t values[] = {
    0xffffff8812345678ull, 0xffffff81ffffffffull, 0xffffff8700000001ull, 0xffffff8500000010ull, 0x7ff8000000000000ull,
    0xfff8000000000001ull, 0x7ff0000000000000ull, 0x0000000000000001ull, 0x800fffffffffffffull, 0x3ff0000000000000ull,
    0x1b54195c1af0d581ull, 0x7fffffffffffffffull, 0x8000000000000001ull, 0x0020000000000001ull, 0xffdfffffffffffffull,
};
enum { COUNT = sizeof(values) / sizeof(values[0]) };

static __attribute__((noinline)) double returned(const double *p) { return *p; }
static __attribute__((noinline)) double passed(double a, double b) { return b; }
static __attribute__((noinline)) double chosen(int which, double a, double b) { return which ? a : b; }

static void show(const char *name, void (*copy)(uint64_t *, const uint64_t *))
{
    int bad = 0;
    for (int i = 0; i < COUNT; ++i) {
        uint64_t out = 0x1111111122222222ull;
        copy(&out, &values[i]);
        if (out != values[i]) {
            printf("%s: %016llx became %016llx\n", name, (unsigned long long)values[i], (unsigned long long)out);
            ++bad;
        }
    }
    if (!bad) printf("%s: kept\n", name);
}

#define COPY(name, ...) static void name(uint64_t *to, const uint64_t *from) { __VA_ARGS__; }
COPY(x87, __asm__ volatile("fldl (%1); fstpl (%0)" ::"r"(to), "r"(from) : "memory"))
COPY(x87_swapped, __asm__ volatile("fldl (%1); fld1; fxch; fstpl (%0); fstp %%st(0)" ::"r"(to), "r"(from) : "memory"))
COPY(x87_duplicated, __asm__ volatile("fldl (%1); fld %%st(0); fstpl (%0); fstp %%st(0)" ::"r"(to), "r"(from) : "memory"))
COPY(x87_extended, char t[16]; __asm__ volatile("fldl (%1); fstpt (%2); fldt (%2); fstpl (%0)" ::"r"(to), "r"(from), "r"(t) : "memory"))
COPY(x87_integer, __asm__ volatile("fildll (%1); fistpll (%0)" ::"r"(to), "r"(from) : "memory"))
COPY(x87_integers, uint64_t other[2] = {0x7123456789abcdefull}; __asm__ volatile("fildll (%1); fildll (%2); fxch; fistpll (%0); fistpll 8(%2)" ::"r"(to), "r"(from), "r"(other) : "memory"); if (other[1] != other[0]) *to = 0)
COPY(sse_scalar, __asm__ volatile("movsd (%1), %%xmm0; movsd %%xmm0, (%0)" ::"r"(to), "r"(from) : "memory", "xmm0"))
COPY(sse_registers, __asm__ volatile("movsd (%1), %%xmm0; movapd %%xmm0, %%xmm1; movsd %%xmm1, %%xmm2; movlpd %%xmm2, (%0)" ::"r"(to), "r"(from) : "memory", "xmm0", "xmm1", "xmm2"))
COPY(sse_integer, __asm__ volatile("movq (%1), %%xmm0; movq %%xmm0, (%0)" ::"r"(to), "r"(from) : "memory", "xmm0"))
COPY(sse_halves, __asm__ volatile("movd (%1), %%xmm0; movd 4(%1), %%xmm1; unpcklps %%xmm1, %%xmm0; movsd %%xmm0, (%0)" ::"r"(to), "r"(from) : "memory", "xmm0", "xmm1"))
COPY(sse_taken_apart, __asm__ volatile("movsd (%1), %%xmm0; movd %%xmm0, %%eax; psrldq $4, %%xmm0; movd %%xmm0, %%edx; movl %%eax, (%0); movl %%edx, 4(%0)" ::"r"(to), "r"(from) : "memory", "xmm0", "eax", "edx"))
COPY(mmx, __asm__ volatile("movq (%1), %%mm0; movq %%mm0, (%0); emms" ::"r"(to), "r"(from) : "memory"))
COPY(function_result, double d = returned((const double *)from); memcpy(to, &d, 8))
COPY(argument, double d = passed(1, *(const double *)from); memcpy(to, &d, 8))
COPY(choice, double d = chosen(from != to, *(const double *)from, 2); memcpy(to, &d, 8))
COPY(exchange8, uint64_t old = *to; __asm__ volatile("lock; cmpxchg8b (%0)" ::"D"(to), "A"(old), "b"((uint32_t)*from), "c"((uint32_t)(*from >> 32)) : "memory", "cc"))
COPY(atomic64, OSAtomicCompareAndSwap64Barrier((int64_t)*to, (int64_t)*from, (volatile int64_t *)(void *)to))

static uint64_t shared __attribute__((aligned(8)));
static volatile int stop;

static void *flip(void *unused)
{
    while (!stop) {
        x87_integer(&shared, &values[0]);
        sse_scalar(&shared, &values[1]);
        sse_integer(&shared, &values[2]);
        exchange8(&shared, &values[3]);
    }
    return NULL;
}

int main(void)
{
    pthread_t thread;
    int torn = 0;
    show("x87", x87);
    show("x87 swapped", x87_swapped);
    show("x87 duplicated", x87_duplicated);
    show("x87 extended", x87_extended);
    show("x87 integer", x87_integer);
    show("x87 integers", x87_integers);
    show("sse scalar", sse_scalar);
    show("sse registers", sse_registers);
    show("sse integer", sse_integer);
    show("sse halves", sse_halves);
    show("sse taken apart", sse_taken_apart);
    show("mmx", mmx);
    show("function result", function_result);
    show("argument", argument);
    show("choice", choice);
    show("cmpxchg8b", exchange8);
    show("atomic64", atomic64);

    shared = values[0];
    pthread_create(&thread, NULL, flip, NULL);
    for (int i = 0; i < 3000000; ++i) {
        uint64_t seen;
        (i & 1 ? x87_integer : sse_scalar)(&seen, &shared);
        if (seen != values[0] && seen != values[1] && seen != values[2] && seen != values[3]) ++torn;
    }
    stop = 1;
    pthread_join(thread, NULL);
    printf("read while another thread writes: %s\n", torn ? "torn" : "whole");
    return 0;
}
