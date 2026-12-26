#include <ctype.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

static volatile sig_atomic_t alarms, on_main, handler_lengths;
static pthread_t main_thread;
static const char text[] = "Signals Arrive Between Bridge Calls";

static void on_alarm(int sig)
{
    ++alarms;
    if (pthread_equal(pthread_self(), main_thread)) ++on_main;
    handler_lengths += (sig_atomic_t)strlen(text);
}

static void arm(long usec)
{
    struct itimerval t = {{0, usec}, {0, usec}};
    setitimer(ITIMER_REAL, &t, NULL);
}

static unsigned plain_upper(int c) { return (unsigned)(c >= 'a' && c <= 'z' ? c - 32 : c); }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    main_thread = pthread_self();
    struct sigaction act;
    memset(&act, 0, sizeof(act));
    act.sa_handler = on_alarm;
    sigaction(SIGALRM, &act, NULL);

    unsigned long per = 0;
    for (int k = 0; k < 64; ++k) per += plain_upper(text[k & 31]);

    arm(1000);
    unsigned long iterations = 0, sum = 0, lengths = 0;
    while (alarms < 25 && iterations < 100000000) {
        for (int k = 0; k < 64; ++k) sum += (unsigned)toupper(text[k & 31]);
        lengths += strlen(text + (iterations & 7));
        ++iterations;
    }
    arm(0);
    unsigned long want_lengths = 0;
    for (unsigned long k = 0; k < iterations; ++k) want_lengths += sizeof(text) - 1 - (k & 7);
    printf("leaf loop: alarms %d, on this thread %d, sums %d %d, handler %d\n", alarms >= 25, on_main > 0,
           sum == per * iterations, lengths == want_lengths, handler_lengths == alarms * (sig_atomic_t)(sizeof(text) - 1));

    alarms = on_main = handler_lengths = 0;
    arm(1000);
    unsigned long sizes = 0, want_sizes = 0;
    iterations = 0;
    while (alarms < 25 && iterations < 100000000) {
        sizes += malloc_good_size(iterations & 255);
        want_sizes += iterations & 255 ? ((iterations & 255) + 15) & ~15ul : 16;
        ++iterations;
    }
    arm(0);
    printf("bridge loop: alarms %d, on this thread %d, sums %d, handler %d\n", alarms >= 25, on_main > 0,
           sizes == want_sizes, handler_lengths == alarms * (sig_atomic_t)(sizeof(text) - 1));
    return 0;
}
