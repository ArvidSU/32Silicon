/* Work that only the main thread may do, handed over by another one. Mac OS X let any thread make and change windows, so
   programs do that while they hold a lock the main thread waits for, or before the semaphore it waits for; those waits
   therefore do the work too. */
#include "bridge.h"

#include <Block.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <mach/mach.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <time.h>

struct job {
    void (^block)(void);
    struct job *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct job *first, **last = &first;
static dispatch_semaphore_t wake;
static int handed_over, waiting;
pthread_mutex_t *s32_main_wants;

/* What the main thread waits for now: a semaphore, or a condition with its mutex */
static semaphore_t in_semaphore;
static pthread_mutex_t *in_mutex;
static pthread_cond_t *in_cond;
static thread_t main_port;
static int woken;

__attribute__((constructor)) static void prepare(void) { wake = dispatch_semaphore_create(0); }

static int run_one(void)
{
    pthread_mutex_lock(&lock);
    struct job *j = first;
    if (j && !(first = j->next)) last = &first;
    if (j) __atomic_sub_fetch(&waiting, 1, __ATOMIC_SEQ_CST);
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

static void wake_wait(void)
{
    pthread_mutex_lock(&lock);
    /* this wakes the main thread alone and counts for nothing; it may still be on its way into the wait */
    while (in_semaphore && !woken) {
        kern_return_t r = semaphore_signal_thread(in_semaphore, main_port);
        if (r == KERN_SUCCESS) woken = 1;
        if (r != KERN_NOT_WAITING) break;
        pthread_mutex_unlock(&lock);
        sched_yield();
        pthread_mutex_lock(&lock);
    }
    if (in_cond) {
        pthread_mutex_lock(in_mutex);
        pthread_cond_broadcast(in_cond);
        pthread_mutex_unlock(in_mutex);
    }
    pthread_mutex_unlock(&lock);
}

void s32_main_later(void (^block)(void))
{
    struct job *j = malloc(sizeof(*j));
    *j = (struct job){Block_copy(block), NULL};
    __atomic_store_n(&handed_over, 1, __ATOMIC_SEQ_CST);
    pthread_mutex_lock(&lock);
    *last = j;
    last = &j->next;
    __atomic_add_fetch(&waiting, 1, __ATOMIC_SEQ_CST);
    pthread_mutex_unlock(&lock);
    dispatch_async_f(dispatch_get_main_queue(), NULL, run_next);
    if (!pthread_main_np()) wake_wait();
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

static uint64_t nanoseconds(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

kern_return_t s32_semaphore_wait(semaphore_t semaphore, const mach_timespec_t *limit)
{
    if (!pthread_main_np()) return limit ? semaphore_timedwait(semaphore, *limit) : semaphore_wait(semaphore);
    uint64_t until = limit ? nanoseconds() + limit->tv_sec * NSEC_PER_SEC + (uint64_t)limit->tv_nsec : 0;
    for (;;) {
        pthread_mutex_lock(&lock);
        int work = first != NULL;
        if (!work) {
            in_semaphore = semaphore;
            main_port = pthread_mach_thread_np(pthread_self());
        }
        pthread_mutex_unlock(&lock);
        if (work) {
            run_one();
            continue;
        }
        kern_return_t r;
        if (limit) {
            uint64_t now = nanoseconds(), left = until > now ? until - now : 0;
            r = semaphore_timedwait(semaphore, (mach_timespec_t){(unsigned)(left / NSEC_PER_SEC), (clock_res_t)(left % NSEC_PER_SEC)});
        } else {
            r = semaphore_wait(semaphore);
        }
        pthread_mutex_lock(&lock);
        int ours = woken;
        in_semaphore = 0;
        woken = 0;
        pthread_mutex_unlock(&lock);
        if (!ours || r != KERN_SUCCESS) return r;
    }
}

/* The main thread is about to wait for this condition (NULL: no longer); it asks s32_main_has_work before every wait. */
void s32_main_waits(pthread_mutex_t *mutex, pthread_cond_t *cond)
{
    pthread_mutex_lock(&lock);
    in_mutex = mutex;
    in_cond = cond;
    pthread_mutex_unlock(&lock);
}

int s32_main_has_work(void) { return __atomic_load_n(&waiting, __ATOMIC_SEQ_CST) > 0; }
int s32_main_work(void) { return run_one(); }
