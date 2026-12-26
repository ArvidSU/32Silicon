#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t never = PTHREAD_COND_INITIALIZER;
static volatile int waiting, release_b, cleanups;
static const char *volatile last_cleanup = "none";

static void unlock_cleanup(void *argument)
{
    ++cleanups;
    last_cleanup = argument;
    pthread_mutex_unlock(&lock);
}

static void note_cleanup(void *argument)
{
    ++cleanups;
    last_cleanup = argument;
}

static void *waiter(void *argument)
{
    pthread_mutex_lock(&lock);
    pthread_cleanup_push(unlock_cleanup, "waiter");
    waiting = 1;
    for (;;) pthread_cond_wait(&never, &lock);
    pthread_cleanup_pop(1);
    return NULL;
}

static void *shielded(void *argument)
{
    int old = -1;
    pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
    printf("shielded: old state enabled %d\n", old == PTHREAD_CANCEL_ENABLE);
    pthread_cleanup_push(note_cleanup, "shielded");
    while (!release_b) usleep(1000);
    printf("shielded: survived the cancel\n");
    pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old);
    pthread_testcancel();
    printf("shielded: not reached\n");
    pthread_cleanup_pop(0);
    return NULL;
}

static void *exiter(void *argument)
{
    pthread_cleanup_push(note_cleanup, "exiter");
    pthread_exit((void *)7);
    pthread_cleanup_pop(0);
    return NULL;
}

int main(void)
{
    pthread_t a, b, c;
    void *value = NULL;
    pthread_create(&a, NULL, waiter, NULL);
    while (!waiting) usleep(1000);
    pthread_mutex_lock(&lock);
    pthread_mutex_unlock(&lock);
    printf("cancel waiter: %d\n", pthread_cancel(a));
    printf("join waiter: %d, cancelled %d\n", pthread_join(a, &value), value == PTHREAD_CANCELED);
    printf("cleanup %s\n", last_cleanup);
    printf("mutex free after cancel: %d\n", pthread_mutex_trylock(&lock) == 0);
    pthread_mutex_unlock(&lock);
    printf("cancel joined thread: %d\n", pthread_cancel(a) == ESRCH);

    pthread_create(&b, NULL, shielded, NULL);
    usleep(20000);
    printf("cancel shielded: %d\n", pthread_cancel(b));
    usleep(20000);
    release_b = 1;
    printf("join shielded: %d, cancelled %d\n", pthread_join(b, &value), value == PTHREAD_CANCELED);
    printf("cleanup %s\n", last_cleanup);

    pthread_create(&c, NULL, exiter, NULL);
    printf("join exiter: %d, value %ld\n", pthread_join(c, &value), (long)value);
    printf("cleanup %s\n", last_cleanup);
    printf("cleanups: %d\n", cleanups);
    return 0;
}
