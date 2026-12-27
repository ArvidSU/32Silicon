#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Variables on one thread's stack whose addresses another thread has: their loads and stores keep x86's order too. No
   fences and no locked instructions while the threads talk. */

#define SLOTS 256

struct line { volatile uint32_t v; uint32_t pad[31]; };
struct shared { struct line first; struct line inside; struct line data[SLOTS]; struct line ready[SLOTS]; };

static struct line outside[SLOTS] __attribute__((aligned(128)));
static struct line tail __attribute__((aligned(128)));
static struct line *volatile told;
static struct shared *volatile whole;
static uint32_t rounds;

static struct shared *of_inside(struct line *inside) { return (struct shared *)((char *)inside - sizeof(struct line)); }

/* the waiter's flags are on its stack, the data is not */
static void *set_flags(void *a)
{
    while (!told) {}
    struct line *flags = told;
    for (uint32_t i = 1; i <= rounds; ++i) {
        while (i - tail.v > 7) {}
        outside[i * 37 % SLOTS].v = i;
        flags[i % 8].v = i;
    }
    return a;
}

static __attribute__((noinline)) uint32_t wait_on_stack(void)
{
    struct line flags[8] __attribute__((aligned(128)));
    uint32_t bad = 0;
    for (int k = 0; k < 8; ++k) flags[k].v = 0;
    tail.v = 0;
    told = flags;
    for (uint32_t i = 1; i <= rounds; i += 4) {
        while (flags[1].v != i && flags[5].v != i) {}
        if (outside[i * 37 % SLOTS].v != i) ++bad;
        while (flags[2].v != i + 1 && flags[6].v != i + 1) {}
        if (outside[(i + 1) * 37 % SLOTS].v != i + 1) ++bad;
        while (flags[3].v != i + 2 && flags[7].v != i + 2) {}
        if (outside[(i + 2) * 37 % SLOTS].v != i + 2) ++bad;
        while (flags[0].v != i + 3 && flags[4].v != i + 3) {}
        if (outside[(i + 3) * 37 % SLOTS].v != i + 3) ++bad;
        tail.v = i + 3;
    }
    return bad;
}

/* data and flag are on the writer's stack, and the other thread was only told an address in the middle */
static void *read_stack(void *a)
{
    while (!whole) {}
    struct shared *s = whole;
    uint32_t bad = 0;
    for (uint32_t i = 1; i <= rounds; ++i) {
        while (s->first.v < i) {}
        if (s->data[0].v < i) ++bad;
        s->inside.v = i;
    }
    *(uint32_t *)a = bad;
    return a;
}

static __attribute__((noinline)) void write_stack(void)
{
    struct shared s __attribute__((aligned(128)));
    s.first.v = s.inside.v = s.data[0].v = 0;
    whole = of_inside(&s.inside);
    for (uint32_t i = 1; i <= rounds; ++i) {
        s.data[0].v = i;
        s.first.v = i;
        while (s.inside.v != i) {}
    }
}

/* an argument whose address is given away */
static struct line *volatile lent;
static volatile uint32_t answer;

static void *set_argument(void *a)
{
    for (uint32_t i = 1; i <= rounds; ++i) {
        while (!lent) {}
        volatile uint32_t *to = (volatile uint32_t *)lent;
        lent = 0;
        answer = i;
        *to = i;
    }
    return a;
}

static __attribute__((noinline)) uint32_t wait_on_argument(volatile uint32_t argument, uint32_t want)
{
    lent = (struct line *)&argument;
    while (argument != want) {}
    return answer != want;
}

/* arguments further from the frame than a short displacement reaches, each a pointer that is followed at once */
#define TEN(a, n) a(n##0) a(n##1) a(n##2) a(n##3) a(n##4) a(n##5) a(n##6) a(n##7) a(n##8) a(n##9)
#define TAKE(n) const uint32_t *p##n,
#define ADD(n) sum = sum * 3 + *p##n;
#define GIVE(n) &values[1##n - 100],

static __attribute__((noinline)) uint32_t many(TEN(TAKE, 0) TEN(TAKE, 1) TEN(TAKE, 2) TEN(TAKE, 3) TEN(TAKE, 4) TEN(TAKE, 5)
                                               TEN(TAKE, 6) TEN(TAKE, 7) TEN(TAKE, 8) TEN(TAKE, 9) uint32_t sum)
{
    TEN(ADD, 0) TEN(ADD, 1) TEN(ADD, 2) TEN(ADD, 3) TEN(ADD, 4) TEN(ADD, 5) TEN(ADD, 6) TEN(ADD, 7) TEN(ADD, 8) TEN(ADD, 9)
    return sum;
}

int main(int argc, char **argv)
{
    static uint32_t values[100];
    uint32_t want = 1;
    for (uint32_t k = 0; k < 100; ++k) values[k] = k * k + 1, want = want * 3 + values[k];
    __typeof__(many) *volatile call = many;
    uint32_t got = call(TEN(GIVE, 0) TEN(GIVE, 1) TEN(GIVE, 2) TEN(GIVE, 3) TEN(GIVE, 4) TEN(GIVE, 5)
                        TEN(GIVE, 6) TEN(GIVE, 7) TEN(GIVE, 8) TEN(GIVE, 9) 1);
    printf("a hundred arguments: %d\n", got == want);
    rounds = argc > 1 ? (uint32_t)atoi(argv[1]) : 1000000;
    pthread_t t;
    pthread_create(&t, NULL, set_flags, NULL);
    uint32_t bad = wait_on_stack();
    pthread_join(t, NULL);
    printf("flags on the waiter's stack: %u stale\n", bad);
    pthread_create(&t, NULL, read_stack, &bad);
    write_stack();
    pthread_join(t, NULL);
    printf("data on the writer's stack: %u stale\n", bad);
    bad = 0;
    pthread_create(&t, NULL, set_argument, NULL);
    for (uint32_t i = 1; i <= rounds; ++i) bad += wait_on_argument(0, i);
    pthread_join(t, NULL);
    printf("an argument lent: %u stale\n", bad);
    return 0;
}
