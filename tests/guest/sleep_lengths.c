// sdk: 10.6
#include <CoreServices/CoreServices.h>
#include <errno.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

/* A sleep ends soon after its time and never before it. */

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static mach_timebase_info_data_t base;

static double now(void) { return (double)mach_absolute_time() * base.numer / base.denom / 1000; }

static int by_value(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void rest(int how, int us)
{
    struct timespec t = {us / 1000000, us % 1000000 * 1000};
    struct timeval v = {us / 1000000, us % 1000000};
    if (how == 0) usleep(us);
    if (how == 1) nanosleep(&t, NULL);
    if (how == 2) select(0, NULL, NULL, NULL, &v);
    if (how == 3) mach_wait_until(mach_absolute_time() + (uint64_t)us * 1000 * base.denom / base.numer);
    if (how == 4) {
        AbsoluteTime until = AddDurationToAbsolute(us > 4000 ? us / 1000 : -us, UpTime());
        MPDelayUntil(&until);
    }
    if (how == 5 || how == 6) {
        pthread_mutex_lock(&mutex);
        if (how == 5) {
            pthread_cond_timedwait_relative_np(&cond, &mutex, &t);
        } else {
            struct timeval day;
            gettimeofday(&day, NULL);
            long long ns = (day.tv_sec * 1000000LL + day.tv_usec + us) * 1000;
            struct timespec until = {(time_t)(ns / 1000000000), (long)(ns % 1000000000)};
            pthread_cond_timedwait(&cond, &mutex, &until);
        }
        pthread_mutex_unlock(&mutex);
    }
}

static void ring(int s) { (void)s; }

int main(void)
{
    static const char *const names[] = {"usleep", "nanosleep", "select", "mach_wait_until", "MPDelayUntil", "cond relative", "cond until"};
    static const int lengths[] = {300, 2000, 16000};
    mach_timebase_info(&base);
    for (int how = 0; how < 7; ++how) {
        for (int l = 0; l < 3; ++l) {
            double took[31];
            int early = 0, late = 1, count = l == 2 ? 15 : 31;
            for (int round = 0; late && round < 10; ++round) { /* another program may hold it up for a while, but not every time */
                for (int k = 0; k < count; ++k) {
                    double start = now();
                    rest(how, lengths[l]);
                    took[k] = now() - start;
                    if (took[k] < lengths[l] - (how == 6 ? 2 : 0)) early = 1;
                }
                qsort(took, count, sizeof(took[0]), by_value);
                late = took[count / 3] > lengths[l] * 1.25;
            }
            printf("%s %d: %s, %s\n", names[how], lengths[l], early ? "too early" : "not before its time", late ? "late" : "soon after");
        }
    }
    signal(SIGALRM, ring);
    struct itimerval once = {{0, 0}, {0, 30000}};
    setitimer(ITIMER_REAL, &once, NULL);
    struct timespec long_one = {2, 0}, left = {0, 0};
    int r = nanosleep(&long_one, &left);
    printf("a signal ends it: %d %d, left %d\n", r, errno == EINTR, left.tv_sec == 1 && left.tv_nsec > 500000000);
    struct timespec bad = {0, 1000000000};
    errno = 0;
    r = nanosleep(&bad, NULL);
    printf("no such time: %d %d\n", r, errno == EINVAL);
    return 0;
}
