#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

/* CFRunLoopStop ends a wait for a Carbon event on the thread whose run loop it names, and only the innermost wait there. */

typedef void *EventRef;
extern int32_t ReceiveNextEvent(unsigned long, const void *, double, unsigned char, EventRef *);
extern int32_t RunCurrentEventLoop(double);

static int inner;

static int wait_for(double seconds)
{
    EventRef event;
    return ReceiveNextEvent(0, NULL, seconds, 1, &event);
}

static void *stopper(void *loop)
{
    usleep(100000);
    CFRunLoopStop(loop);
    return NULL;
}

static void *watchdog(void *unused)
{
    sleep(10);
    printf("still waiting\n");
    fflush(stdout);
    _exit(1);
}

static void start(void *(*function)(void *), void *argument)
{
    pthread_t thread;
    pthread_create(&thread, NULL, function, argument);
    pthread_detach(thread);
}

static void soon(CFRunLoopTimerCallBack function)
{
    CFRunLoopTimerRef timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 0.05, 0, 0, 0, function, NULL);
    CFRunLoopAddTimer(CFRunLoopGetCurrent(), timer, kCFRunLoopDefaultMode);
    CFRelease(timer);
}

static void stop_this(CFRunLoopTimerRef timer, void *unused) { CFRunLoopStop(CFRunLoopGetCurrent()); }

static void run_inside(CFRunLoopTimerRef timer, void *unused)
{
    start(stopper, CFRunLoopGetCurrent());
    inner = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 5, false);
}

static void wait_inside(CFRunLoopTimerRef timer, void *unused)
{
    start(stopper, CFRunLoopGetCurrent());
    inner = wait_for(5);
}

static void stop_and_wait_inside(CFRunLoopTimerRef timer, void *unused)
{
    CFRunLoopStop(CFRunLoopGetCurrent());
    inner = wait_for(0.1);
}

static void *waits(void *name)
{
    printf("%s\n", (const char *)name);
    for (int k = 0; k < 12; ++k) wait_for(0.02); /* what a start brings */

    start(stopper, CFRunLoopGetCurrent());
    printf("wait without end: %d\n", wait_for(-1));
    start(stopper, CFRunLoopGetCurrent());
    printf("event loop: %d\n", (int)RunCurrentEventLoop(-1));
    soon(stop_this);
    printf("stopped by its own timer: %d\n", wait_for(-1));
    CFRunLoopStop(CFRunLoopGetCurrent());
    printf("stopped before: %d\n", wait_for(0.1));
    soon(run_inside);
    printf("a run loop inside: %d", wait_for(0.6));
    printf(", itself %d\n", inner);
    soon(wait_inside);
    printf("a wait inside: %d", wait_for(0.6));
    printf(", itself %d\n", inner);
    soon(stop_and_wait_inside);
    printf("stopped before a wait inside: %d", wait_for(-1));
    printf(", itself %d\n", inner);
    return NULL;
}

int main(void)
{
    pthread_t thread;
    start(watchdog, NULL);
    waits("main thread");
    pthread_create(&thread, NULL, waits, "second thread");
    pthread_join(thread, NULL);
    return 0;
}
