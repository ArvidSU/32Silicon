#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The x87 unit left rounding toward zero, or to another side, while SSE code, libc and other threads go on rounding to
   nearest between its instructions. */
static const uint16_t words[] = {0x0e7f, 0x0f7f, 0x027f, 0x067f, 0x0a7f, 0x0c7f, 0x037f};
static double in[64];
static float narrow[64];

static __attribute__((noinline)) void rows(const double *a, const float *b, float *to, double *sum, int n)
{
    __asm__ volatile("fldl (%3)\n"
                     "1: fldl (%0)\n fmull 8(%0)\n fadds (%1)\n fsts (%2)\n fdivl 16(%0)\n faddp\n"
                     "addl $8, %0\n addl $4, %1\n addl $4, %2\n decl %4\n jnz 1b\n fstpl (%3)"
                     : "+r"(a), "+r"(b), "+r"(to), "+r"(sum), "+r"(n) : : "cc", "memory", "st", "st(1)");
}

static __attribute__((noinline)) double root(double a, double b)
{
    double r;
    __asm__ volatile("fldl %1\n fsqrt\n fldl %2\n fsubrp\n fsubrl %1\n fstpl %0" : "=m"(r) : "m"(a), "m"(b) : "st", "st(1)");
    return r;
}

/* one block with both kinds of arithmetic, and one that changes the control word */
static __attribute__((noinline)) double both(double a, double b, float *f)
{
    double r;
    __asm__ volatile("movsd %1, %%xmm0\n fldl %1\n divsd %2, %%xmm0\n fdivl %2\n movsd %%xmm0, %%xmm1\n fsts %3\n cvtsd2ss %%xmm1, %%xmm1\n"
                     "faddl %2\n addsd %2, %%xmm0\n movss %%xmm1, 4%3\n fsubl %1\n addsd %%xmm0, %%xmm0\n fstpl %0\n movsd %%xmm0, 8%3"
                     : "=m"(r) : "m"(a), "m"(b), "m"(*f) : "xmm0", "xmm1", "st", "memory");
    return r;
}

static __attribute__((noinline)) double change(double a, double b, const uint16_t *other)
{
    double r;
    uint16_t was;
    __asm__ volatile("fnstcw %1\n fldl %2\n fdivl %3\n fldcw %4\n fldl %3\n fdivl %2\n fsts -4(%%esp)\n fldcw %1\n faddp\n fstpl %0"
                     : "=m"(r), "=m"(was) : "m"(a), "m"(b), "m"(*other) : "st", "st(1)");
    return r;
}

static uint32_t mix(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n--) h = (h ^ *b++) * 16777619u;
    return h;
}

struct sums { uint32_t x87, sse, libc, single; };

static struct sums work(uint16_t word, int turns)
{
    struct sums s = {2166136261u, 2166136261u, 2166136261u, 2166136261u};
    float out[64], pair[4];
    double total = 0.1, near = 0.1;
    static const uint16_t usual = 0x037f;
    __asm__ volatile("fninit\n fldcw %0" : : "m"(word));
    for (int turn = 0; turn < turns; ++turn) {
        rows(in, narrow, out, &total, 61);
        s.x87 = mix(mix(s.x87, out, 61 * 4), &total, 8);
        for (int k = 0; k < 61; ++k) near += in[k] / in[k + 1] * 0.3;
        s.sse = mix(s.sse, &near, 8);
        double r = root(in[turn % 60], near), b = both(in[turn % 60], in[turn % 60 + 1], pair), c = change(in[turn % 60], in[turn % 60 + 2], &usual);
        s.x87 = mix(mix(mix(mix(s.x87, &r, 8), &b, 8), &c, 8), pair, 4);
        s.sse = mix(s.sse, pair + 1, 12);
        double l = floor(near * 3.7) + fmod(near, 0.7);
        s.libc = mix(s.libc, &l, 8);
        float f = (float)near * 1.1f + (float)in[turn % 60];
        s.single = mix(s.single, &f, 4);
        if (total > 1e6) total = 0.1;
        if (near > 1e6) near = 0.1;
    }
    __asm__ volatile("fninit");
    return s;
}

static void *other(void *p)
{
    *(struct sums *)p = work(0x037f, 400);
    return NULL;
}

int main(void)
{
    uint32_t seed = 7;
    for (int k = 0; k < 64; ++k) {
        seed = seed * 1103515245u + 12345u;
        in[k] = 0.5 + (double)(seed >> 4) / 3e7;
        narrow[k] = (float)in[k] / 3;
    }
    for (int turn = 0; turn < 2; ++turn)
        for (unsigned w = 0; w < sizeof(words) / sizeof(words[0]); ++w) {
            struct sums s = work(words[w], 400), t;
            pthread_t thread;
            pthread_create(&thread, NULL, other, &t);
            struct sums u = work(words[w], 400);
            pthread_join(thread, NULL);
            printf("%04x x87 %08x sse %08x libc %08x single %08x%s; thread %08x %08x\n", words[w], s.x87, s.sse, s.libc, s.single,
                   memcmp(&s, &u, sizeof(s)) ? " then different" : "", t.x87, t.sse);
        }
    return 0;
}
