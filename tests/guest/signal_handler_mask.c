// The handler of a busy thread runs with that thread's mask, its sa_mask and its signal blocked, and nothing else: a
// signal that every thread blocks stays pending, also for a thread in sigwait, and doesn't end the program.
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile int stop, begun;
static volatile sigset_t during;

static void show(const char *what, sigset_t set)
{
    printf("%s: ALRM %d USR1 %d USR2 %d TERM %d\n", what, sigismember(&set, SIGALRM), sigismember(&set, SIGUSR1),
           sigismember(&set, SIGUSR2), sigismember(&set, SIGTERM));
}

static sigset_t mask_now(void)
{
    sigset_t now;
    pthread_sigmask(SIG_BLOCK, NULL, &now);
    return now;
}

static void sends(int sig)
{
    during = mask_now();
    kill(getpid(), SIGUSR1);
    usleep(50000);
    stop = 1;
}

static void takes_long(int sig)
{
    begun = 1;
    for (int k = 0; k < 40; ++k) usleep(5000);
    stop = 1;
}

static void *waiter(void *set)
{
    int got = 0;
    int r = sigwait(set, &got);
    printf("thread: sigwait %d signal %d\n", r, got);
    return NULL;
}

static void *sender(void *unused)
{
    while (!begun) usleep(1000);
    usleep(20000);
    kill(getpid(), SIGUSR1);
    return NULL;
}

static void work_until_alarm(void (*handler)(int))
{
    struct sigaction act;
    memset(&act, 0, sizeof(act));
    act.sa_handler = handler;
    sigaddset(&act.sa_mask, SIGUSR2);
    sigaction(SIGALRM, &act, NULL);
    stop = 0;
    ualarm(100000, 0);
    while (!stop) {}
}

int main(void)
{
    sigset_t set, pending;
    pthread_t a, b;
    int got = 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &set, NULL);

    work_until_alarm(sends);
    show("handler", during);
    show("after", mask_now());
    sigpending(&pending);
    show("pending", pending);
    int r = sigwait(&set, &got);
    printf("main: sigwait %d signal %d\n", r, got);

    pthread_create(&a, NULL, waiter, &set);
    pthread_create(&b, NULL, sender, NULL);
    work_until_alarm(takes_long);
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    printf("done\n");
    return 0;
}
