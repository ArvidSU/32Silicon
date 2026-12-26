// sdk: 10.6
#include <errno.h>
#include <fcntl.h>
#include <libkern/OSAtomic.h>
#include <mach/mach.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_key_t key;
static int destroyed, once_count, ready;
static pthread_once_t once = PTHREAD_ONCE_INIT;

static void destroy(void *p) { destroyed += (int)(long)p; }
static void count_once(void) { once_count++; }

static void *worker(void *arg) {
    pthread_setspecific(key, arg);
    pthread_once(&once, count_once);
    pthread_mutex_lock(&m);
    ready++;
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&m);
    return (void *)((long)arg * 2);
}

static void *stack_info(void *arg) {
    pthread_t self = pthread_self();
    char *top = pthread_get_stackaddr_np(self);
    size_t size = pthread_get_stacksize_np(self);
    char here;
    printf("thread stack size %lu inside %d main %d\n", (unsigned long)size, &here < top && &here > top - size, pthread_main_np());
    return NULL;
}

static void *exits(void *arg) { pthread_exit((void *)77); }
static void cleanup(void *arg) { printf("cleanup %s\n", (char *)arg); }

static void *cancelled(void *arg) {
    int old;
    printf("setcanceltype %d", pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &old));
    printf(" old %d\n", old == PTHREAD_CANCEL_DEFERRED);
    pthread_cleanup_push(cleanup, "ran");
    for (;;) {
        usleep(1000);
        pthread_testcancel();
    }
    pthread_cleanup_pop(0);
    return NULL;
}

static struct timespec in_ms(long ms) {
    struct timeval now;
    gettimeofday(&now, NULL);
    long long ns = now.tv_usec * 1000LL + ms * 1000000LL;
    struct timespec t = {now.tv_sec + ns / 1000000000, ns % 1000000000};
    return t;
}

static double elapsed(struct timeval a) {
    struct timeval b;
    gettimeofday(&b, NULL);
    return (b.tv_sec - a.tv_sec) * 1000.0 + (b.tv_usec - a.tv_usec) / 1000.0;
}

static int hits;
static void handler(int sig) { hits += sig; }

int main(void) {
    printf("key %d get unset %p", pthread_key_create(&key, destroy), pthread_getspecific(key));
    pthread_t t[4];
    long sum = 0;
    for (long i = 0; i < 4; i++)
        pthread_create(&t[i], NULL, worker, (void *)(i + 1));
    for (int i = 0; i < 4; i++) {
        void *r;
        pthread_join(t[i], &r);
        sum += (long)r;
    }
    printf(" join sum %ld once %d destroyed %d ready %d\n", sum, once_count, destroyed, ready);
    printf("setspecific %d get %p delete %d set after %d\n", pthread_setspecific(key, (void *)5), pthread_getspecific(key), pthread_key_delete(key), pthread_setspecific(key, (void *)6));
    printf("join again %d equal %d\n", pthread_join(t[0], NULL) != 0, pthread_equal(pthread_self(), pthread_self()) != 0);

    pthread_attr_t a;
    size_t size = 0;
    int state = 9, policy = 9;
    struct sched_param sp = {0};
    pthread_attr_init(&a);
    pthread_attr_getstacksize(&a, &size);
    pthread_attr_getdetachstate(&a, &state);
    printf("attr default stack %lu detach %d", (unsigned long)size, state == PTHREAD_CREATE_JOINABLE);
    printf(" too small %d odd %d ok %d", pthread_attr_setstacksize(&a, 1024), pthread_attr_setstacksize(&a, 65537), pthread_attr_setstacksize(&a, 262144));
    pthread_attr_getstacksize(&a, &size);
    printf(" now %lu", (unsigned long)size);
    pthread_attr_getschedparam(&a, &sp);
    printf(" priority %d", sp.sched_priority);
    sp.sched_priority = 40;
    printf(" setsched %d\n", pthread_attr_setschedparam(&a, &sp));
    pthread_create(&t[0], &a, stack_info, NULL);
    pthread_join(t[0], NULL);
    pthread_create(&t[0], NULL, stack_info, NULL);
    pthread_join(t[0], NULL);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_getdetachstate(&a, &state);
    printf("detached %d destroy %d\n", state == PTHREAD_CREATE_DETACHED, pthread_attr_destroy(&a));
    printf("main stack size %lu main %d\n", (unsigned long)pthread_get_stacksize_np(pthread_self()), pthread_main_np());
    printf("getschedparam %d policy %d priority %d", pthread_getschedparam(pthread_self(), &policy, &sp), policy, sp.sched_priority);
    printf(" range %d %d %d %d", sched_get_priority_min(SCHED_OTHER), sched_get_priority_max(SCHED_OTHER), sched_get_priority_min(SCHED_FIFO), sched_get_priority_max(SCHED_RR));
    sp.sched_priority = 20;
    printf(" set %d", pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp));
    pthread_getschedparam(pthread_self(), &policy, &sp);
    printf(" now %d %d\n", policy, sp.sched_priority);
    __uint64_t id = 0, other = 0;
    printf("threadid %d same %d", pthread_threadid_np(NULL, &id), pthread_threadid_np(pthread_self(), &other) == 0 && id == other && id);
    void *r = NULL;
    pthread_create(&t[0], NULL, exits, NULL);
    pthread_join(t[0], &r);
    printf(" exit %ld\n", (long)r);
    pthread_create(&t[0], NULL, cancelled, NULL);
    usleep(20000);
    int gone = pthread_cancel(t[0]);
    pthread_join(t[0], &r);
    printf("cancel %d joined %d\n", gone, r == PTHREAD_CANCELED);

    pthread_mutexattr_t ma;
    pthread_mutex_t rec, chk;
    pthread_mutexattr_init(&ma);
    printf("mutexattr %d bad %d", pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE), pthread_mutexattr_settype(&ma, 99));
    pthread_mutex_init(&rec, &ma);
    printf(" recursive %d %d %d unlocks %d %d extra %d\n", pthread_mutex_lock(&rec), pthread_mutex_lock(&rec), pthread_mutex_trylock(&rec), pthread_mutex_unlock(&rec), pthread_mutex_unlock(&rec), pthread_mutex_unlock(&rec));
    pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
    pthread_mutex_init(&chk, &ma);
    printf("errorcheck %d again %d unlock %d again %d", pthread_mutex_lock(&chk), pthread_mutex_lock(&chk), pthread_mutex_unlock(&chk), pthread_mutex_unlock(&chk));
    pthread_mutex_lock(&chk);
    printf(" destroy locked %d", pthread_mutex_destroy(&chk));
    pthread_mutex_unlock(&chk);
    printf(" destroy %d lock destroyed %d\n", pthread_mutex_destroy(&chk), pthread_mutex_lock(&chk));
    pthread_mutex_lock(&m);
    printf("normal trylock held %d", pthread_mutex_trylock(&m));
    struct timeval start;
    gettimeofday(&start, NULL);
    struct timespec until = in_ms(30), rel = {0, 30000000}, past = {1, 0};
    int e = pthread_cond_timedwait(&cv, &m, &until);
    double ms = elapsed(start);
    printf(" timedwait %d waited %d", e, ms >= 25 && ms < 500);
    gettimeofday(&start, NULL);
    e = pthread_cond_timedwait_relative_np(&cv, &m, &rel);
    ms = elapsed(start);
    printf(" relative %d waited %d past %d still locked %d\n", e, ms >= 25 && ms < 500, pthread_cond_timedwait(&cv, &m, &past), pthread_mutex_trylock(&m));
    pthread_mutex_unlock(&m);
    pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER;
    printf("rwlock rd %d rd %d trywr %d unlock %d %d wr %d tryrd %d unlock %d\n", pthread_rwlock_rdlock(&rw), pthread_rwlock_tryrdlock(&rw), pthread_rwlock_trywrlock(&rw), pthread_rwlock_unlock(&rw), pthread_rwlock_unlock(&rw), pthread_rwlock_wrlock(&rw), pthread_rwlock_tryrdlock(&rw), pthread_rwlock_unlock(&rw));

    int32_t v = 5;
    int64_t w = 1LL << 32;
    printf("add %d barrier %d inc %d dec %d", OSAtomicAdd32(3, &v), OSAtomicAdd32Barrier(-10, &v), OSAtomicIncrement32(&v), OSAtomicDecrement32Barrier(&v));
    printf(" add64 %lld", OSAtomicAdd64(-1, &w));
    printf(" cas %d %d v %d", OSAtomicCompareAndSwap32(-2, 9, &v), OSAtomicCompareAndSwap32Barrier(1, 2, &v), v);
    printf(" cas64 %d %d w %lld", OSAtomicCompareAndSwap64((1LL << 32) - 1, 7, &w), OSAtomicCompareAndSwap64Barrier(1, 2, &w), w);
    uint32_t bits = 0xf0;
    printf(" or %x and %x xor %x orig %x", OSAtomicOr32Barrier(0xf, &bits), OSAtomicAnd32(0x3c, &bits), OSAtomicXor32(0xff, &bits), OSAtomicOr32Orig(1, &bits));
    char bytes[4] = {0};
    printf(" testset %d %d clear %d %d bytes %02x\n", OSAtomicTestAndSet(0, bytes), OSAtomicTestAndSetBarrier(0, bytes), OSAtomicTestAndClearBarrier(0, bytes), OSAtomicTestAndClear(0, bytes), (unsigned char)bytes[0]);
    OSSpinLock spin = OS_SPINLOCK_INIT;
    printf("spin try %d again %d", OSSpinLockTry(&spin), OSSpinLockTry(&spin));
    OSSpinLockUnlock(&spin);
    OSSpinLockLock(&spin);
    printf(" value %d\n", spin != 0);
    OSSpinLockUnlock(&spin);
    OSQueueHead stack = OS_ATOMIC_QUEUE_INIT;
    struct node { struct node *next; int n; } nodes[3] = {{0, 1}, {0, 2}, {0, 3}};
    for (int i = 0; i < 3; i++)
        OSAtomicEnqueue(&stack, &nodes[i], 0);
    printf("dequeue");
    for (struct node *p; (p = OSAtomicDequeue(&stack, 0));)
        printf(" %d", p->n);
    printf("\n");

    sem_t *s = sem_open("/s32.threads.test", O_CREAT, 0600, 1);
    printf("sem_open %d wait %d try %d errno %d post %d", s != SEM_FAILED, sem_wait(s), (errno = 0, sem_trywait(s)), errno, sem_post(s));
    int value = -5;
    e = sem_getvalue(s, &value);
    printf(" getvalue %d errno %d close %d unlink %d", e, errno, sem_close(s), sem_unlink("/s32.threads.test"));
    sem_t local;
    e = sem_init(&local, 0, 1);
    printf(" init %d errno %d\n", e, errno);
    semaphore_t port;
    printf("mach semaphore create %d", semaphore_create(mach_task_self(), &port, SYNC_POLICY_FIFO, 1));
    mach_timespec_t wait = {0, 10000000};
    printf(" wait %d timed %d signal %d wait %d destroy %d\n", semaphore_wait(port), semaphore_timedwait(port, wait), semaphore_signal(port), semaphore_wait(port), semaphore_destroy(mach_task_self(), port));

    signal(SIGUSR1, handler);
    printf("raise %d hits %d", raise(SIGUSR1), hits == SIGUSR1);
    sigset_t set, old, pend;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &set, &old);
    pthread_kill(pthread_self(), SIGUSR1);
    sigpending(&pend);
    printf(" blocked hits %d pending %d", hits == SIGUSR1, sigismember(&pend, SIGUSR1));
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    printf(" unblocked %d previous %d\n", hits == 2 * SIGUSR1, signal(SIGUSR1, SIG_DFL) == handler);
    struct timespec nap = {0, 20000000}, left = {7, 7};
    gettimeofday(&start, NULL);
    printf("nanosleep %d", nanosleep(&nap, &left));
    ms = elapsed(start);
    printf(" slept %d bad %d\n", ms >= 19 && ms < 500, (nap.tv_nsec = -1, nanosleep(&nap, NULL)));
    return 0;
}
