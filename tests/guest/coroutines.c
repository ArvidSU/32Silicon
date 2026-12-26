// sdk: 10.6
#define _XOPEN_SOURCE 600
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static ucontext_t main_context, first, second, again;
static char stacks[3][65536] __attribute__((aligned(16)));
static int turns;

static int inside(int which)
{
    char here;
    return &here >= stacks[which] && &here < stacks[which] + sizeof(stacks[which]);
}

static void count(int from, int to, int step)
{
    double sum = 0.5;
    printf("count %d %d %d on its stack %d aligned %d\n", from, to, step, inside(0), (int)((uintptr_t)__builtin_frame_address(0) & 15));
    for (int k = from; k <= to; k += step) {
        sum += k * 0.25;
        printf("  first %d %.2f\n", k, sum);
        swapcontext(&first, &second);
    }
}

static void spell(const char *word)
{
    printf("spell %s on its stack %d\n", word, inside(1));
    for (; *word; ++word) {
        printf("  second %c\n", *word);
        swapcontext(&second, &first);
    }
    printf("spelled\n");
}

static int descending(const void *a, const void *b) { return *(const int *)b - *(const int *)a; }

static void many(int a, int b, int c, int d, int e, int f, int g, int h)
{
    printf("many %d %d %d %d %d %d %d %d\n", a, b, c, d, e, f, g, h);
    int order[] = {a, h, c, f, e};
    qsort(order, 5, sizeof(int), descending);
    printf("sorted there %d %d %d %d %d\n", order[0], order[1], order[2], order[3], order[4]);
}

static void last(void)
{
    printf("last without a link\n");
}

static void goodbye(void) { printf("exit handlers run\n"); }

static void *other_thread(void *unused)
{
    static ucontext_t back, there;
    getcontext(&there);
    there.uc_stack.ss_sp = stacks[2];
    there.uc_stack.ss_size = sizeof(stacks[2]);
    there.uc_link = &back;
    makecontext(&there, (void (*)(void))many, 8, 1, 2, 3, 4, 5, 6, 7, 8);
    int r = swapcontext(&back, &there);
    printf("thread back %d\n", r);
    return 0;
}

int main(void)
{
    volatile int kept = 5;
    double held = 2.5;
    int r = getcontext(&again);
    printf("getcontext %d turn %d kept %d held %.1f\n", r, turns, kept, held);
    if (++turns < 3) {
        kept += 10;
        setcontext(&again);
        printf("not here\n");
    }
    printf("context %d %d size %d\n", again.uc_mcontext == (mcontext_t)&again.__mcontext_data, (int)again.uc_mcsize,
           (int)sizeof(ucontext_t));
    printf("stack %d flags %d link %d\n", (int)again.uc_stack.ss_size, again.uc_stack.ss_flags, again.uc_link != 0);

    getcontext(&first);
    first.uc_stack.ss_sp = stacks[0];
    first.uc_stack.ss_size = sizeof(stacks[0]);
    first.uc_link = &main_context;
    makecontext(&first, (void (*)(void))count, 3, 3, 9, 3);
    getcontext(&second);
    second.uc_stack.ss_sp = stacks[1];
    second.uc_stack.ss_size = sizeof(stacks[1]);
    second.uc_link = &first;
    makecontext(&second, (void (*)(void))spell, 1, "abcd");
    r = swapcontext(&main_context, &first);
    printf("main again %d\n", r);

    sigset_t set, old;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    sigprocmask(SIG_BLOCK, &set, 0);
    static ucontext_t blocked;
    static volatile int times;
    getcontext(&blocked);
    sigprocmask(SIG_BLOCK, 0, &old);
    printf("blocked %d saved %d\n", sigismember(&old, SIGUSR1), sigismember(&blocked.uc_sigmask, SIGUSR1));
    if (!times++) {
        sigprocmask(SIG_UNBLOCK, &set, 0);
        setcontext(&blocked);
    }
    sigprocmask(SIG_UNBLOCK, &set, 0);

    static ucontext_t small;
    getcontext(&small);
    small.uc_stack.ss_sp = stacks[2];
    small.uc_stack.ss_size = 512;
    makecontext(&small, last, 0);
    printf("too small a stack %d\n", (int)small.uc_mcsize);

    pthread_t t;
    pthread_create(&t, 0, other_thread, 0);
    pthread_join(t, 0);

    atexit(goodbye);
    getcontext(&first);
    first.uc_stack.ss_sp = stacks[0];
    first.uc_stack.ss_size = sizeof(stacks[0]);
    first.uc_link = 0;
    makecontext(&first, last, 0);
    setcontext(&first);
    printf("not here\n");
    return 1;
}
