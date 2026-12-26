// sdk: 10.6
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <libkern/OSAtomic.h>
#include <notify.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/wait.h>
#include <unistd.h>

extern void dispatch_barrier_async(dispatch_queue_t, dispatch_block_t), dispatch_barrier_sync(dispatch_queue_t, dispatch_block_t);
extern void dispatch_barrier_async_f(dispatch_queue_t, void *, dispatch_function_t), dispatch_barrier_sync_f(dispatch_queue_t, void *, dispatch_function_t);
extern dispatch_queue_attr_t _dispatch_queue_attr_concurrent;
extern unsigned notify_suspend(int), notify_resume(int);

static char trail[256];
static OSSpinLock lock;
static void mark(const char *text)
{
    OSSpinLockLock(&lock);
    strlcat(trail, text, sizeof(trail));
    OSSpinLockUnlock(&lock);
}
static void marks(void *text) { mark(text); }
static const char *taken(void)
{
    static char copy[256];
    OSSpinLockLock(&lock);
    strcpy(copy, trail);
    trail[0] = 0;
    OSSpinLockUnlock(&lock);
    return copy;
}

static void queues(void)
{
    dispatch_queue_t q = dispatch_queue_create("serial", NULL), target = dispatch_queue_create("target", NULL), both = dispatch_queue_create("both", (dispatch_queue_attr_t)&_dispatch_queue_attr_concurrent);
    dispatch_retain(q);
    dispatch_sync_f(q, "sync ", marks);
    dispatch_async(both, ^{ usleep(20000); mark("a"); });
    dispatch_async(both, ^{ usleep(20000); mark("a"); });
    dispatch_barrier_async(both, ^{ mark(" barrier "); });
    dispatch_async(both, ^{ mark("b"); });
    dispatch_barrier_async_f(both, " function ", marks);
    dispatch_async(both, ^{ mark("c"); });
    dispatch_barrier_sync(both, ^{ mark(" sync"); });
    dispatch_barrier_sync_f(both, " last", marks);
    printf("barriers: %s\n", taken());
    dispatch_set_target_queue(q, target);
    dispatch_async(q, ^{ usleep(10000); mark("1"); });
    dispatch_sync(q, ^{ mark("2"); });
    dispatch_sync(target, ^{ mark("3"); });
    printf("through a target: %s\n", taken());
    dispatch_group_t g = dispatch_group_create();
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_group_async_f(g, both, "x", marks);
    dispatch_group_async(g, both, ^{ usleep(10000); mark("x"); });
    dispatch_group_enter(g);
    dispatch_group_notify(g, q, ^{ mark(" notified"); });
    dispatch_group_notify_f(g, q, " again", marks);
    dispatch_async(both, ^{ usleep(20000); mark("x"); dispatch_group_leave(g); });
    dispatch_group_wait(g, DISPATCH_TIME_FOREVER);
    dispatch_async(q, ^{ dispatch_semaphore_signal(done); });
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    dispatch_sync(q, ^{});
    usleep(10000);
    printf("group: %s\n", taken());
    dispatch_suspend(q);
    dispatch_async(q, ^{ mark("late"); });
    usleep(5000);
    printf("suspended: '%s'", taken());
    dispatch_resume(q);
    dispatch_sync(q, ^{});
    printf(" resumed: '%s'\n", taken());
    dispatch_release(q), dispatch_release(q), dispatch_release(target), dispatch_release(both), dispatch_release(g);
}

static dispatch_semaphore_t stopped;
static void cancelled(void *context) { mark(context); dispatch_semaphore_signal(stopped); }

static void sources(void)
{
    dispatch_queue_t q = dispatch_queue_create("sources", NULL);
    stopped = dispatch_semaphore_create(0);
    dispatch_semaphore_t seen = dispatch_semaphore_create(0);
    dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0, q);
    __block unsigned long total = 0, fired = 0;
    dispatch_source_set_event_handler(s, ^{ total += dispatch_source_get_data(s); ++fired; if (total == 6) dispatch_semaphore_signal(seen); });
    dispatch_source_merge_data(s, 1), dispatch_source_merge_data(s, 2), dispatch_source_merge_data(s, 3);
    dispatch_resume(s);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf("add %lu in %lu", total, fired);
    dispatch_set_context(s, " stopped");
    dispatch_source_set_cancel_handler_f(s, cancelled);
    dispatch_source_cancel(s);
    dispatch_semaphore_wait(stopped, DISPATCH_TIME_FOREVER);
    printf("%s %d\n", taken(), dispatch_source_testcancel(s) != 0);
    s = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_OR, 0, 0, q);
    dispatch_source_set_event_handler(s, ^{ total = dispatch_source_get_data(s); dispatch_semaphore_signal(seen); });
    dispatch_source_merge_data(s, 1), dispatch_source_merge_data(s, 4), dispatch_source_merge_data(s, 5);
    dispatch_resume(s);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf("or %lu\n", total);
    int fds[2];
    pipe(fds);
    const int from = fds[0];
    fcntl(fds[1], F_SETFL, O_NONBLOCK);
    dispatch_source_t r = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fds[0], 0, q);
    dispatch_source_set_event_handler(r, ^{ char text[32]; total = dispatch_source_get_data(r); read(from, text, sizeof(text)); dispatch_semaphore_signal(seen); });
    dispatch_resume(r);
    write(fds[1], "seven b", 7);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf("read %lu handle %d", total, dispatch_source_get_handle(r) == (uintptr_t)fds[0]);
    dispatch_source_t w = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE, (uintptr_t)fds[1], 0, q);
    __block int once = 0;
    dispatch_source_set_event_handler(w, ^{ if (once++) return; total = dispatch_source_get_data(w); dispatch_source_cancel(w); dispatch_semaphore_signal(seen); });
    dispatch_resume(w);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf(" write room %d\n", total > 100);
    signal(SIGUSR1, SIG_IGN);
    dispatch_source_t sig = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGUSR1, 0, q);
    dispatch_source_set_event_handler(sig, ^{ total = dispatch_source_get_data(sig); dispatch_semaphore_signal(seen); });
    dispatch_resume(sig);
    dispatch_sync(q, ^{});
    usleep(10000);
    kill(getpid(), SIGUSR1);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf("signal %lu\n", total);
    char path[] = "/tmp/s32watchXXXXXX";
    int fd = mkstemp(path);
    dispatch_source_t v = dispatch_source_create(DISPATCH_SOURCE_TYPE_VNODE, (uintptr_t)fd, DISPATCH_VNODE_WRITE | DISPATCH_VNODE_DELETE, q);
    dispatch_source_set_event_handler(v, ^{ total = dispatch_source_get_data(v); dispatch_semaphore_signal(seen); });
    dispatch_resume(v);
    dispatch_sync(q, ^{});
    usleep(10000);
    write(fd, "x", 1);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf("file %lx mask %lx", total, dispatch_source_get_mask(v));
    unlink(path);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf(" %lx\n", total);
    pid_t child = fork();
    if (!child) { usleep(20000); _exit(3); }
    dispatch_source_t p = dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC, (uintptr_t)child, DISPATCH_PROC_EXIT, q);
    dispatch_source_set_event_handler(p, ^{ total = dispatch_source_get_data(p); dispatch_semaphore_signal(seen); });
    dispatch_resume(p);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    int status = 0;
    waitpid(child, &status, 0);
    printf("process %d exit %d\n", (total & DISPATCH_PROC_EXIT) != 0, WEXITSTATUS(status));
    dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
    __block int ticks = 0;
    dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, 5000000ull), 5000000ull, 0);
    dispatch_source_set_event_handler(t, ^{ if (++ticks == 3) { dispatch_source_cancel(t); dispatch_semaphore_signal(seen); } });
    dispatch_resume(t);
    dispatch_semaphore_wait(seen, DISPATCH_TIME_FOREVER);
    printf("timer %d\n", ticks);
}

static volatile int signalled;
static void on_signal(int number) { ++signalled; }

static void notices(void)
{
    char name[64];
    snprintf(name, sizeof(name), "org.example.s32.%d", getpid());
    int token = -1, by_file = -1, by_signal = -1, fd = -1, changed = -1;
    printf("register %u", notify_register_check(name, &token));
    unsigned r = notify_check(token, &changed);
    printf(" first check %u %d", r, changed);
    notify_check(token, &changed);
    printf(" next %d", changed);
    notify_post(name);
    notify_check(token, &changed);
    printf(" posted %d", changed);
    uint64_t state = 7;
    r = notify_get_state(token, &state);
    printf(" state %u %llu", r, state);
    r = notify_set_state(token, 0x123456789aULL);
    notify_get_state(token, &state);
    printf(" set %u %llx\n", r, state);
    r = notify_register_file_descriptor(name, &fd, 0, &by_file);
    signal(SIGUSR2, on_signal);
    r += notify_register_signal(name, SIGUSR2, &by_signal);
    notify_post(name);
    int got = 0;
    read(fd, &got, 4);
    for (int k = 0; k < 200 && !signalled; ++k) usleep(1000);
    printf("by file %u %d by signal %d", r, (int)ntohl(got) == by_file, signalled);
    r = notify_suspend(by_signal);
    notify_post(name);
    usleep(20000);
    printf(" suspended %u %d", r, signalled);
    r = notify_resume(by_signal);
    for (int k = 0; k < 200 && signalled < 2; ++k) usleep(1000);
    printf(" resumed %u %d", r, signalled);
    printf(" cancel %u %u %u again %u\n", notify_cancel(token), notify_cancel(by_file), notify_cancel(by_signal), notify_cancel(token));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    queues();
    sources();
    notices();
    return 0;
}
