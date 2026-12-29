// sdk: 10.6
/* The two functions old start files call without checking, and a call of an empty function pointer. */
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>

extern int (*mach_init_routine)(void);
extern int (*_cthread_init_routine)(void);

static sigjmp_buf back;
static void caught(int number) { siglongjmp(back, number); }

int main(void)
{
    printf("%d %d\n", mach_init_routine != 0, _cthread_init_routine != 0);
    mach_init_routine();
    _cthread_init_routine();
    printf("called\n");
    signal(SIGBUS, caught);
    signal(SIGSEGV, caught);
    signal(SIGILL, caught);
    void (*volatile nothing)(void) = 0;
    int number = sigsetjmp(back, 1);
    if (!number) nothing();
    printf("empty pointer: %s\n", number == SIGBUS || number == SIGSEGV ? "memory fault" : "something else");
    return 0;
}
