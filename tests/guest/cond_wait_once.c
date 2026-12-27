// sdk: 10.6
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static volatile int waiting, returned, work_done, seen;

static void *waiter(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&mutex);
    waiting = 1;
    int r = pthread_cond_wait(&cond, &mutex);
    seen = work_done;
    returned = 1;
    pthread_mutex_unlock(&mutex);
    return (void *)(long)r;
}

int main(void)
{
    for (int round = 0; round < 3; ++round) {
        waiting = returned = work_done = seen = 0;
        pthread_t thread;
        pthread_create(&thread, NULL, waiter, NULL);
        while (!waiting) usleep(1000);
        usleep(150000);
        pthread_mutex_lock(&mutex);
        printf("returned before the signal: %d\n", returned);
        work_done = 1;
        if (round == 1) pthread_cond_broadcast(&cond);
        else pthread_cond_signal(&cond);
        pthread_mutex_unlock(&mutex);
        void *result;
        pthread_join(thread, &result);
        printf("result %ld, returned %d, work done %d\n", (long)result, returned, seen);
        if (round == 2) continue;
        pthread_cond_destroy(&cond);
        pthread_cond_init(&cond, NULL);
        pthread_mutex_destroy(&mutex);
        pthread_mutex_init(&mutex, NULL);
    }
    return 0;
}
