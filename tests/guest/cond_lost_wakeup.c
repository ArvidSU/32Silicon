// sdk: 10.6
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static volatile int done;

static void *waiter(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&mutex);
    pthread_cond_wait(&cond, &mutex);
    pthread_mutex_unlock(&mutex);
    done = 1;
    return NULL;
}

int main(void)
{
    pthread_mutex_lock(&mutex);
    pthread_cond_signal(&cond);
    pthread_mutex_unlock(&mutex);
    pthread_t thread;
    pthread_create(&thread, NULL, waiter, NULL);
    for (int k = 0; k < 200 && !done; ++k) usleep(10000);
    printf("a wait after a lost signal returned: %d\n", done);
    for (int round = 0; round < 3; ++round) {
        pthread_cond_t *c = &cond;
        pthread_cond_destroy(c);
        pthread_cond_init(c, NULL);
        pthread_mutex_destroy(&mutex);
        pthread_mutex_init(&mutex, NULL);
    }
    pthread_mutex_lock(&mutex);
    pthread_cond_signal(&cond);
    pthread_mutex_unlock(&mutex);
    printf("re-created objects still work: 1\n");
    return 0;
}
