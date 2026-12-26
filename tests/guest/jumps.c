#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

static jmp_buf outer;
static sigjmp_buf with_mask;
static jmp_buf plain;
static int depth_reached;

static void dive(int depth)
{
    volatile char pad[64];
    pad[0] = (char)depth;
    depth_reached = depth + pad[0] - depth;
    if (depth == 5) longjmp(outer, depth * 10);
    dive(depth + 1);
}

static int compare(const void *a, const void *b)
{
    if (*(const int *)a == 3) _longjmp(plain, 3);
    return *(const int *)a - *(const int *)b;
}

int main(void)
{
    volatile int counter = 0;
    int r = setjmp(outer);
    if (r == 0) {
        counter = 1;
        dive(0);
        puts("not reached");
    }
    printf("longjmp from depth %d returned %d, counter %d\n", depth_reached, r, counter);
    r = setjmp(outer);
    if (r == 0) longjmp(outer, 0);
    printf("longjmp(0) returns %d\n", r);
    for (volatile int round = 0; round < 3; ++round) {
        if (setjmp(outer) == 0) longjmp(outer, round + 1);
        printf("round %d done\n", round);
    }
    if (sigsetjmp(with_mask, 1) == 0) {
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGUSR1);
        sigprocmask(SIG_BLOCK, &set, NULL);
        siglongjmp(with_mask, 7);
    } else {
        sigset_t now;
        sigprocmask(SIG_BLOCK, NULL, &now);
        printf("sigsetjmp restored mask: %s\n", sigismember(&now, SIGUSR1) ? "no" : "yes");
    }
    if (_setjmp(plain) == 0) {
        int values[] = {5, 4, 3, 2, 1};
        compare(&values[2], &values[0]);
        puts("not reached");
    } else {
        puts("escaped from a nested call with _longjmp");
    }
    return 0;
}
