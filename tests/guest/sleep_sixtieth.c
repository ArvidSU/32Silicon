// sdk: 10.6
/* A thread that rests for a 60th of a second, as id Tech 4's does for each picture, wakes about 60 times a second. */
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

enum { TIMES = 60, ROUNDS = 10 };
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static mach_timebase_info_data_t base;

static double now(void) { return (double)mach_absolute_time() * base.numer / base.denom / 1000; }

static int by_value(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void *timer(void *wait)
{
    int early = 0, late = 1;
    for (int round = 0; late && round < ROUNDS; ++round) { /* other programs may hold it up for a while */
        double took[TIMES];
        for (int k = 0; k < TIMES; ++k) {
            struct timespec t = {0, 16666000};
            double start = now();
            if (wait) {
                pthread_mutex_lock(&mutex);
                pthread_cond_timedwait_relative_np(&cond, &mutex, &t);
                pthread_mutex_unlock(&mutex);
            } else {
                usleep(16666);
            }
            took[k] = now() - start;
            early |= took[k] < 16666;
        }
        qsort(took, TIMES, sizeof(took[0]), by_value);
        late = took[TIMES * 3 / 4] > 17500;
    }
    printf("%s: %s, %s\n", wait ? "wait" : "sleep", early ? "too early" : "not before its time", late ? "late" : "three of four within a millisecond");
    return NULL;
}

int main(void)
{
    mach_timebase_info(&base);
    for (intptr_t wait = 0; wait < 2; ++wait) {
        pthread_t thread;
        pthread_create(&thread, NULL, timer, (void *)wait);
        pthread_join(thread, NULL);
    }
    return 0;
}
