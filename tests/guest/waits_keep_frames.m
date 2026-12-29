// sdk: 10.6
/* Every way to wait for a thread that reads what it needs from the frame of the function that started it: none may let
   that function go on, and its frame be used again, before the thread is done with it. */
#import <Cocoa/Cocoa.h>
#include <Carbon/Carbon.h>
#include <dispatch/dispatch.h>
#include <libkern/OSAtomic.h>
#include <mach/mach.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <sys/time.h>

enum { ROUNDS = 12 };

struct worker {
    int (*run)(int);
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    volatile char on;
    sem_t *posix;
    semaphore_t mach;
    dispatch_semaphore_t gcd;
    MPSemaphoreID mp;
    MPQueueID queue;
    void (*tell)(struct worker *w);
};

struct start {
    struct worker *self;
    int argument;
    unsigned check;
};

static volatile int total, wrong;
static int add(int n) { OSAtomicAdd32(n, &total); return n; }

static void use(struct start *s, useconds_t late)
{
    if (late) usleep(late);
    struct worker *w = s->self;
    if (s->check != 0xfeedbead) {
        OSAtomicIncrement32(&wrong);
        return;
    }
    w->run(s->argument);
    if (w->tell) w->tell(w);
}

static void *entry(void *p) { use(p, 300); return NULL; }
static OSStatus task(void *p) { use(p, 300); return noErr; }
static void work(void *p) { use(p, 300); }
static void work_n(void *p, size_t n) { use(p, 300); }

static void tell_cond(struct worker *w)
{
    pthread_mutex_lock(&w->mutex);
    w->on = 1;
    pthread_cond_signal(&w->cond);
    pthread_mutex_unlock(&w->mutex);
}
static void tell_flag(struct worker *w) { w->on = 1; }
static void tell_posix(struct worker *w) { sem_post(w->posix); }
static void tell_mach(struct worker *w) { semaphore_signal(w->mach); }
static void tell_gcd(struct worker *w) { dispatch_semaphore_signal(w->gcd); }
static void tell_mp(struct worker *w) { MPSignalSemaphore(w->mp); }

@interface Doer : NSObject
@end
@implementation Doer
+ (void)use:(NSValue *)pointer { use([pointer pointerValue], 300); }
+ (void)live:(id)unused
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [[NSRunLoop currentRunLoop] addPort:[NSPort port] forMode:NSDefaultRunLoopMode];
    for (;;) [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate distantFuture]];
    [pool release];
}
@end

static struct worker *w;
static dispatch_queue_t serial;
static NSThread *live;

static void begin(struct start *s, void (*tell)(struct worker *))
{
    *s = (struct start){w, 1, 0xfeedbead};
    w->on = 0;
    w->tell = tell;
}

static void create(struct start *s, pthread_t *t)
{
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 0x100000);
    pthread_create(t, &attr, entry, s);
    pthread_attr_destroy(&attr);
}

#define WAY(name, tell, ...) \
    static void __attribute__((noinline)) name(void) { struct start s; __attribute__((unused)) pthread_t t; begin(&s, tell); __VA_ARGS__; }

WAY(joined, NULL, { create(&s, &t); pthread_join(t, NULL); })
WAY(signalled, tell_cond, {
    pthread_mutex_lock(&w->mutex);
    create(&s, &t);
    while (!w->on) pthread_cond_wait(&w->cond, &w->mutex);
    pthread_mutex_unlock(&w->mutex);
    pthread_detach(t);
})
WAY(signalled_once, tell_cond, {
    pthread_mutex_lock(&w->mutex);
    create(&s, &t);
    pthread_cond_wait(&w->cond, &w->mutex);
    pthread_mutex_unlock(&w->mutex);
    pthread_detach(t);
})
WAY(signalled_in_time, tell_cond, {
    struct timeval now;
    gettimeofday(&now, NULL);
    struct timespec until = {now.tv_sec + 20, now.tv_usec * 1000};
    pthread_mutex_lock(&w->mutex);
    create(&s, &t);
    if (pthread_cond_timedwait(&w->cond, &w->mutex, &until)) printf("too late\n");
    pthread_mutex_unlock(&w->mutex);
    pthread_detach(t);
})
WAY(slept_for, tell_flag, { create(&s, &t); while (!w->on) usleep(1); pthread_detach(t); })
WAY(yielded_for, tell_flag, { create(&s, &t); while (!w->on) sched_yield(); pthread_detach(t); })
WAY(spun_for, tell_flag, { create(&s, &t); while (!w->on) OSMemoryBarrier(); pthread_detach(t); })
WAY(posix_semaphore, tell_posix, { create(&s, &t); sem_wait(w->posix); pthread_detach(t); })
WAY(mach_semaphore, tell_mach, { create(&s, &t); semaphore_wait(w->mach); pthread_detach(t); })
WAY(gcd_semaphore, tell_gcd, { create(&s, &t); dispatch_semaphore_wait(w->gcd, DISPATCH_TIME_FOREVER); pthread_detach(t); })
WAY(gcd_semaphore_in_time, tell_gcd, {
    create(&s, &t);
    dispatch_semaphore_wait(w->gcd, dispatch_time(DISPATCH_TIME_NOW, 20LL * NSEC_PER_SEC));
    pthread_detach(t);
})
WAY(mp_semaphore, tell_mp, { create(&s, &t); MPWaitOnSemaphore(w->mp, kDurationForever); pthread_detach(t); })
WAY(mp_task, NULL, {
    MPTaskID id;
    void *a, *b, *c;
    MPCreateTask(task, &s, 0x100000, w->queue, NULL, NULL, 0, &id);
    MPWaitOnQueue(w->queue, &a, &b, &c, kDurationForever);
})
WAY(suspended_first, NULL, {
    pthread_create_suspended_np(&t, NULL, entry, &s);
    usleep(100);
    thread_resume(pthread_mach_thread_np(t));
    pthread_join(t, NULL);
})
WAY(sync_function, NULL, dispatch_sync_f(serial, &s, work))
WAY(sync_block, NULL, { struct start *p = &s; dispatch_sync(serial, ^{ use(p, 300); }); })
WAY(applied, NULL, dispatch_apply_f(1, dispatch_get_global_queue(0, 0), &s, work_n))
WAY(grouped, NULL, {
    dispatch_group_t group = dispatch_group_create();
    dispatch_group_async_f(group, dispatch_get_global_queue(0, 0), &s, work);
    dispatch_group_wait(group, DISPATCH_TIME_FOREVER);
    dispatch_release(group);
})
WAY(performed, NULL, [Doer performSelector:@selector(use:) onThread:live withObject:[NSValue valueWithPointer:&s] waitUntilDone:YES])
WAY(operated, NULL, {
    NSOperationQueue *queue = [[NSOperationQueue alloc] init];
    struct start *p = &s;
    [queue addOperationWithBlock:^{ use(p, 300); }];
    [queue waitUntilAllOperationsAreFinished];
    [queue release];
})
WAY(ran_loop_for, tell_flag, { create(&s, &t); while (!w->on) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, TRUE); pthread_detach(t); })

static void (*const ways[])(void) = {
    joined, signalled, signalled_once, signalled_in_time, slept_for, yielded_for, spun_for, posix_semaphore, mach_semaphore,
    gcd_semaphore, gcd_semaphore_in_time, mp_semaphore, mp_task, suspended_first, sync_function, sync_block, applied, grouped,
    performed, operated, ran_loop_for,
};
static const char *const names[] = {
    "pthread_join", "a condition", "a condition, waited for once", "a condition with a limit", "usleep", "sched_yield", "a loop",
    "sem_wait", "semaphore_wait", "dispatch_semaphore_wait", "dispatch_semaphore_wait with a limit", "MPWaitOnSemaphore",
    "MPWaitOnQueue", "a thread that starts suspended", "dispatch_sync_f", "dispatch_sync", "dispatch_apply_f",
    "dispatch_group_wait", "performSelector:onThread:", "NSOperationQueue", "a run loop",
};

static void __attribute__((noinline)) use_frames(void)
{
    volatile unsigned over[200];
    for (int k = 0; k < 200; ++k) over[k] = 0x237787;
}

static void all(const char *where)
{
    for (unsigned k = 0; k < sizeof(ways) / sizeof(ways[0]); ++k) {
        total = wrong = 0;
        for (int n = 0; n < ROUNDS; ++n) {
            ways[k]();
            use_frames();
        }
        printf("%s, %s: %d right, %d wrong\n", where, names[k], total, wrong);
    }
}

static CFComparisonResult inside(const void *a, const void *b, void *context)
{
    if (!*(int *)context) all("in a callback");
    *(int *)context = 1;
    return kCFCompareLessThan;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    w = calloc(1, sizeof(*w));
    w->run = add;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&w->mutex, &attr);
    pthread_cond_init(&w->cond, NULL);
    char name[40];
    snprintf(name, sizeof(name), "/s32-waits-%d", getpid());
    w->posix = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
    sem_unlink(name);
    semaphore_create(mach_task_self(), &w->mach, SYNC_POLICY_FIFO, 0);
    w->gcd = dispatch_semaphore_create(0);
    MPCreateSemaphore(100, 0, &w->mp);
    MPCreateQueue(&w->queue);
    serial = dispatch_queue_create("serial", NULL);
    live = [[NSThread alloc] initWithTarget:[Doer class] selector:@selector(live:) object:nil];
    [live start];
    all("in main");
    int done = 0;
    CFMutableArrayRef two = CFArrayCreateMutable(NULL, 0, NULL);
    CFArrayAppendValue(two, "a");
    CFArrayAppendValue(two, "b");
    CFArraySortValues(two, CFRangeMake(0, 2), inside, &done);
    [pool release];
    return 0;
}
