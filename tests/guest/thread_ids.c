#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int release;

static void *quick(void *argument)
{
    return argument;
}

static void *waiter(void *argument)
{
    pthread_mutex_lock(&lock);
    while (!release) pthread_cond_wait(&changed, &lock);
    pthread_mutex_unlock(&lock);
    return argument;
}

int main(void)
{
    int distinct = 0, joined = 0, values = 0;
    for (int round = 0; round < 20; ++round) {
        pthread_t a, b;
        release = 0;
        pthread_create(&a, NULL, quick, (void *)(intptr_t)(100 + round));
        usleep(20000);
        pthread_create(&b, NULL, waiter, (void *)(intptr_t)(200 + round));
        distinct += !pthread_equal(a, b);
        void *value = NULL;
        joined += pthread_join(a, &value) == 0;
        values += (intptr_t)value == 100 + round;
        pthread_mutex_lock(&lock);
        release = 1;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&lock);
        value = NULL;
        joined += pthread_join(b, &value) == 0;
        values += (intptr_t)value == 200 + round;
    }
    printf("distinct ids %d of 20\n", distinct);
    printf("joins %d of 40, values %d of 40\n", joined, values);

    pthread_t c;
    pthread_create(&c, NULL, quick, NULL);
    usleep(20000);
    printf("detach after exit %d\n", pthread_detach(c));

    pthread_t d;
    pthread_create(&d, NULL, waiter, NULL);
    printf("detach running %d\n", pthread_detach(d));
    usleep(20000);

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t e;
    pthread_create(&e, &attr, quick, NULL);
    pthread_attr_destroy(&attr);
    usleep(20000);
    pthread_t f;
    pthread_create(&f, NULL, quick, (void *)7);
    void *value = NULL;
    printf("join after detached thread %d %d\n", pthread_join(f, &value), (int)(intptr_t)value);
    return 0;
}
