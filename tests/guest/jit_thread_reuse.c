#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Many short threads one after another, each calling other functions through pointers: a new thread takes over memory
   of an ended one and must not find that one's translations in it. */

enum { FUNCTIONS = 64, AT_ONCE = 4 };

#define F(n) static __attribute__((noinline)) uint32_t f##n(uint32_t x) { return (x ^ (n + 1)) * (2 * n + 3) + (x >> (n & 15)); }
#define F8(n) F(n##0) F(n##1) F(n##2) F(n##3) F(n##4) F(n##5) F(n##6) F(n##7)
F(0) F(1) F(2) F(3) F(4) F(5) F(6) F(7) F8(1) F8(2) F8(3) F8(4) F8(5) F8(6) F8(7)
#undef F
#define N8(n) f##n##0, f##n##1, f##n##2, f##n##3, f##n##4, f##n##5, f##n##6, f##n##7
static uint32_t (*volatile functions[FUNCTIONS])(uint32_t) = {f0, f1, f2, f3, f4, f5, f6, f7, N8(1), N8(2), N8(3), N8(4), N8(5), N8(6), N8(7)};
static uint32_t inline_result(unsigned k, uint32_t x)
{
    uint32_t n = k < 8 ? k : (k / 8) * 10 + k % 8;
    return (x ^ (n + 1)) * (2 * n + 3) + (x >> (n & 15));
}

static uint32_t work(uint32_t seed, int direct)
{
    uint32_t x = seed, order = seed;
    for (int k = 0; k < 40; ++k) {
        order = order * 1664525u + 1013904223u;
        unsigned at = order >> 26;
        x = direct ? inline_result(at, x) : functions[at](x);
    }
    return x;
}

static void *thread(void *a)
{
    return (void *)(uintptr_t)work((uint32_t)(uintptr_t)a, 0);
}

int main(void)
{
    unsigned wrong = 0, started = 0;
    for (uint32_t round = 0; round < 300; ++round) {
        pthread_t threads[AT_ONCE];
        unsigned count = 1 + round % AT_ONCE;
        for (uint32_t k = 0; k < count; ++k) {
            if (pthread_create(&threads[k], NULL, thread, (void *)(uintptr_t)(round * 16 + k + 1))) return 1;
            ++started;
        }
        for (uint32_t k = 0; k < count; ++k) {
            void *result;
            pthread_join(threads[k], &result);
            wrong += (uint32_t)(uintptr_t)result != work(round * 16 + k + 1, 1);
        }
    }
    printf("%u threads, %u wrong\n", started, wrong);
    return 0;
}
