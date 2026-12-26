// sdk: 10.6
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

static pthread_mutex_t *shared;
static pthread_rwlock_t *shared_rw;
static pthread_key_t key, dead;
static int stage;

static void *try_lock(void *arg) {
    int e = pthread_mutex_trylock(shared);
    if (!e) pthread_mutex_unlock(shared);
    return (void *)(long)e;
}
static void *try_unlock(void *arg) { return (void *)(long)pthread_mutex_unlock(shared); }
static void *try_read(void *arg) { return (void *)(long)pthread_rwlock_tryrdlock(shared_rw); }
static void *try_write(void *arg) { return (void *)(long)pthread_rwlock_trywrlock(shared_rw); }

static long in_thread(void *(*f)(void *)) {
    pthread_t t;
    void *r;
    pthread_create(&t, NULL, f, NULL);
    pthread_join(t, &r);
    return (long)r;
}

static void *keeps_value(void *arg) {
    pthread_setspecific(dead, (void *)7);
    __sync_synchronize();
    stage = 1;
    while (stage != 2) pthread_yield_np();
    return pthread_getspecific(dead);
}

static void states(const char *what, pthread_mutex_t *m) {
    shared = m;
    int a = pthread_mutex_trylock(m), b = pthread_mutex_trylock(m);
    int other = (int)in_thread(try_lock);
    int c = pthread_mutex_unlock(m), d = b ? -1 : pthread_mutex_unlock(m), e = pthread_mutex_unlock(m);
    int f = pthread_mutex_destroy(m), g = pthread_mutex_destroy(m), h = pthread_mutex_unlock(m), i = pthread_mutex_trylock(m);
    printf("%s: try %d again %d other thread %d unlock %d %d extra %d destroy %d twice %d then unlock %d try %d\n", what, a, b, other, c, d, e, f, g, h, i);
}

int main(void) {
    pthread_mutex_t plain = PTHREAD_MUTEX_INITIALIZER, check;
    pthread_mutex_t zeroed, copy, made;
    states("static", &plain);
    memset(&zeroed, 0, sizeof(zeroed));
    states("zeroed", &zeroed);
    pthread_mutexattr_t attr;
    for (int type = 0; type < 4; type++) {
        char name[32];
        pthread_mutexattr_init(&attr);
        int e = pthread_mutexattr_settype(&attr, type), got = -1;
        pthread_mutexattr_gettype(&attr, &got);
        e = e * 100 + pthread_mutex_init(&made, &attr);
        sprintf(name, "type %d settype %d now %d", type, e, got);
        states(name, &made);
    }
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&made, &attr);
    pthread_mutex_lock(&made);
    pthread_mutex_unlock(&made);
    memcpy(&copy, &made, sizeof(copy));
    int first = pthread_mutex_trylock(&copy), second = pthread_mutex_trylock(&copy), original = pthread_mutex_trylock(&made);
    printf("copied recursive: %d %d original %d\n", first, second, original);
    pthread_mutex_t fresh = PTHREAD_MUTEX_INITIALIZER;
    memcpy(&made, &fresh, sizeof(made));
    first = pthread_mutex_trylock(&made);
    second = pthread_mutex_trylock(&made);
    printf("static initializer over a locked recursive one: %d %d\n", first, second);
    first = pthread_mutex_init(&made, NULL);
    second = pthread_mutex_trylock(&made);
    printf("init over a locked one: %d %d\n", first, second);
    int value = -1, e;
    e = pthread_mutexattr_destroy(&attr);
    printf("mutexattr destroy %d", e);
    e = pthread_mutexattr_settype(&attr, 0);
    printf(" then settype %d", e);
    e = pthread_mutexattr_gettype(&attr, &value);
    printf(" gettype %d %d", e, value);
    e = pthread_mutex_init(&copy, &attr);
    printf(" init with it %d\n", e);
    pthread_mutexattr_init(&attr);
    e = pthread_mutexattr_getpshared(&attr, &value);
    printf("pshared %d %d", e, value == PTHREAD_PROCESS_PRIVATE);
    e = pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    printf(" set shared %d", e);
    e = pthread_mutexattr_setpshared(&attr, 77);
    printf(" bad %d", e);
    e = pthread_mutexattr_getprotocol(&attr, &value);
    printf(" protocol %d %d", e, value);
    e = pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT);
    printf(" set %d", e);
    e = pthread_mutexattr_setprotocol(&attr, 9);
    printf(" bad %d", e);
    e = pthread_mutexattr_getprotocol(&attr, &value);
    printf(" now %d", value);
    e = pthread_mutexattr_getprioceiling(&attr, &value);
    printf(" ceiling %d %d", e, value);
    e = pthread_mutexattr_setprioceiling(&attr, 9999);
    printf(" bad %d\n", e);

    pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&m);
    shared = &m;
    e = (int)in_thread(try_unlock);
    printf("unlocked by another thread %d then try %d\n", e, pthread_mutex_trylock(&m));
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
    pthread_mutex_init(&check, &attr);
    pthread_mutex_lock(&check);
    shared = &check;
    e = (int)in_thread(try_unlock);
    printf("errorcheck unlocked by another thread %d then try %d\n", e, pthread_mutex_trylock(&check));

    struct timespec soon = {0, 1000000};
    pthread_cond_t c = PTHREAD_COND_INITIALIZER, zc;
    memset(&zc, 0, sizeof(zc));
    e = pthread_cond_signal(&zc);
    printf("zeroed cond signal %d", e);
    e = pthread_cond_broadcast(&zc);
    printf(" broadcast %d", e);
    e = pthread_cond_timedwait_relative_np(&zc, &check, &soon);
    printf(" wait %d", e);
    e = pthread_cond_destroy(&zc);
    printf(" destroy %d\n", e);
    e = pthread_cond_destroy(&c);
    printf("static cond destroy %d", e);
    e = pthread_cond_signal(&c);
    printf(" then signal %d", e);
    e = pthread_cond_init(&c, NULL);
    printf(" init %d", e);
    e = pthread_cond_init(&c, NULL);
    printf(" again %d", e);
    e = pthread_cond_timedwait_relative_np(&c, &check, &soon);
    printf(" wait %d", e);
    pthread_mutex_unlock(&check);
    e = pthread_cond_timedwait_relative_np(&c, &check, &soon);
    printf(" wait unlocked errorcheck %d", e);
    pthread_mutex_t loose = PTHREAD_MUTEX_INITIALIZER;
    e = pthread_cond_timedwait_relative_np(&c, &loose, &soon);
    printf(" plain %d", e);
    e = pthread_mutex_trylock(&loose);
    printf(" then try %d\n", e);
    struct timespec bad = {0, -1};
    e = pthread_cond_timedwait_relative_np(&c, &loose, &bad);
    printf("negative relative %d", e);
    struct timespec huge = {0, 2000000000};
    pthread_cond_t clean = PTHREAD_COND_INITIALIZER;
    e = pthread_cond_timedwait(&clean, &loose, &huge);
    printf(" long gone with too many nanoseconds %d\n", e);

    pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER, zrw;
    memset(&zrw, 0, sizeof(zrw));
    e = pthread_rwlock_tryrdlock(&zrw);
    printf("zeroed rwlock rd %d", e);
    e = pthread_rwlock_unlock(&zrw);
    printf(" unlock %d", e);
    e = pthread_rwlock_destroy(&zrw);
    printf(" destroy %d\n", e);
    shared_rw = &rw;
    e = pthread_rwlock_unlock(&rw);
    printf("rwlock unlock unlocked %d", e);
    e = pthread_rwlock_rdlock(&rw);
    printf(" rd %d", e);
    printf(" other rd %ld", in_thread(try_read));
    printf(" other wr %ld", in_thread(try_write));
    e = pthread_rwlock_destroy(&rw);
    printf(" destroy held %d\n", e);
    pthread_rwlock_t w = PTHREAD_RWLOCK_INITIALIZER;
    shared_rw = &w;
    e = pthread_rwlock_wrlock(&w);
    printf("write lock %d", e);
    e = pthread_rwlock_trywrlock(&w);
    printf(" again %d", e);
    printf(" other rd %ld", in_thread(try_read));
    e = pthread_rwlock_unlock(&w);
    printf(" unlock %d", e);
    e = pthread_rwlock_destroy(&w);
    printf(" destroy %d", e);
    e = pthread_rwlock_tryrdlock(&w);
    printf(" then rd %d", e);
    e = pthread_rwlock_destroy(&w);
    printf(" destroy %d\n", e);

    e = pthread_key_create(&key, NULL);
    pthread_key_create(&dead, NULL);
    printf("key in range %d", key > 0 && key < 1024);
    pthread_t t;
    void *r;
    pthread_create(&t, NULL, keeps_value, NULL);
    while (stage != 1) pthread_yield_np();
    e = pthread_key_delete(dead);
    printf(" delete %d", e);
    e = pthread_key_delete(dead);
    printf(" twice %d", e);
    stage = 2;
    pthread_join(t, &r);
    printf(" value in other thread %p", r);
    e = pthread_setspecific(100000, &e);
    printf(" set far %d", e);
    e = pthread_key_delete(100000);
    printf(" delete far %d\n", e);

    pthread_attr_t a;
    size_t size;
    void *address;
    struct sched_param sp = {0};
    memset(&a, 0, sizeof(a));
    e = pthread_attr_getstacksize(&a, &size);
    printf("zeroed attr stacksize %d", e);
    e = pthread_attr_setstacksize(&a, 65536);
    printf(" set %d", e);
    e = pthread_create(&t, &a, try_read, NULL);
    printf(" create %d", e);
    e = pthread_attr_destroy(&a);
    printf(" destroy %d\n", e);
    pthread_attr_init(&a);
    e = pthread_attr_getguardsize(&a, &size);
    printf("guard %d %lu", e, (unsigned long)size);
    e = pthread_attr_setguardsize(&a, 1000);
    printf(" odd %d", e);
    e = pthread_attr_setguardsize(&a, 8192);
    pthread_attr_getguardsize(&a, &size);
    printf(" set %d %lu", e, (unsigned long)size);
    e = pthread_attr_setstacksize(&a, 8192);
    printf(" 8k stack %d", e);
    e = pthread_attr_setstacksize(&a, 4096);
    printf(" 4k %d", e);
    e = pthread_attr_setdetachstate(&a, 9);
    printf(" detach bad %d", e);
    e = pthread_attr_getinheritsched(&a, &value);
    printf(" inherit %d %d", e, value);
    e = pthread_attr_setinheritsched(&a, 9);
    printf(" bad %d", e);
    e = pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_getinheritsched(&a, &value);
    printf(" set %d %d", e, value);
    e = pthread_attr_getschedpolicy(&a, &value);
    printf(" policy %d %d", e, value);
    e = pthread_attr_setschedpolicy(&a, SCHED_RR);
    pthread_attr_getschedpolicy(&a, &value);
    printf(" set %d %d", e, value);
    e = pthread_attr_setschedpolicy(&a, 9);
    printf(" bad %d", e);
    sp.sched_priority = 40;
    e = pthread_attr_setschedparam(&a, &sp);
    sp.sched_priority = 0;
    pthread_attr_getschedparam(&a, &sp);
    printf(" param %d %d", e, sp.sched_priority);
    e = pthread_attr_getscope(&a, &value);
    printf(" scope %d %d", e, value);
    e = pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS);
    printf(" process %d", e);
    e = pthread_attr_getstackaddr(&a, &address);
    printf(" stackaddr %d %p\n", e, address);
    printf("concurrency %d", pthread_getconcurrency());
    e = pthread_setconcurrency(3);
    printf(" set %d %d", e, pthread_getconcurrency());
    char name[64] = "x";
    e = pthread_setname_np("lion");
    printf(" setname %d", e);
    e = pthread_getname_np(pthread_self(), name, sizeof(name));
    printf(" getname %d %s\n", e, name);
    e = pthread_getschedparam(pthread_self(), &value, &sp);
    printf("sched %d %d %d", e, value, sp.sched_priority);
    sp.sched_priority = 10;
    e = pthread_setschedparam(pthread_self(), 99, &sp);
    printf(" bad policy %d", e);
    sp.sched_priority = 100;
    e = pthread_setschedparam(pthread_self(), SCHED_RR, &sp);
    printf(" priority 100 %d", e);
    sp.sched_priority = 40;
    e = pthread_setschedparam(pthread_self(), SCHED_RR, &sp);
    sp.sched_priority = 0;
    pthread_getschedparam(pthread_self(), &value, &sp);
    printf(" round robin %d now %d %d\n", e, value, sp.sched_priority);
    return 0;
}
