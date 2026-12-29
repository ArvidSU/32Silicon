/* Work that only the main thread may do, handed over by another one. Mac OS X let any thread make and change windows, so
   programs do that while they hold a lock the main thread waits for; that wait therefore does the work too. */
#include "bridge.h"

#include <Block.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>

struct job {
    void (^block)(void);
    struct job *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct job *first, **last = &first;
static dispatch_semaphore_t wake;
static int handed_over;
pthread_mutex_t *s32_main_wants;

__attribute__((constructor)) static void prepare(void) { wake = dispatch_semaphore_create(0); }

static int run_one(void)
{
    pthread_mutex_lock(&lock);
    struct job *j = first;
    if (j && !(first = j->next)) last = &first;
    pthread_mutex_unlock(&lock);
    if (!j) return 0;
    j->block();
    Block_release(j->block);
    free(j);
    return 1;
}

static void run_next(void *unused)
{
    (void)unused;
    run_one();
}

void s32_main_later(void (^block)(void))
{
    struct job *j = malloc(sizeof(*j));
    *j = (struct job){Block_copy(block), NULL};
    __atomic_store_n(&handed_over, 1, __ATOMIC_SEQ_CST);
    pthread_mutex_lock(&lock);
    *last = j;
    last = &j->next;
    pthread_mutex_unlock(&lock);
    dispatch_async_f(dispatch_get_main_queue(), NULL, run_next);
    if (__atomic_load_n(&s32_main_wants, __ATOMIC_SEQ_CST)) dispatch_semaphore_signal(wake);
}

void s32_main_now(void (^block)(void))
{
    if (pthread_main_np()) {
        block();
        return;
    }
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    s32_main_later(^{
        block();
        dispatch_semaphore_signal(done);
    });
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    dispatch_release(done);
}

void s32_main_unlocked(void) { dispatch_semaphore_signal(wake); }

/* The main thread's lock of a mutex somebody holds. The unlock wakes it; the millisecond is for one that just missed.
   A plain lock is quicker and lends the holder its priority: programs that waited this often without such work get that. */
#define ENOUGH_WAITS 2000

int s32_main_lock(pthread_mutex_t *mutex)
{
    static unsigned waits;
    if (!__atomic_load_n(&handed_over, __ATOMIC_SEQ_CST) && ++waits > ENOUGH_WAITS) return pthread_mutex_lock(mutex);
    pthread_mutex_t *outer = s32_main_wants;
    int r;
    __atomic_store_n(&s32_main_wants, mutex, __ATOMIC_SEQ_CST);
    while ((r = pthread_mutex_trylock(mutex)) == EBUSY)
        if (!run_one()) dispatch_semaphore_wait(wake, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_MSEC));
    __atomic_store_n(&s32_main_wants, outer, __ATOMIC_RELEASE);
    return r;
}
