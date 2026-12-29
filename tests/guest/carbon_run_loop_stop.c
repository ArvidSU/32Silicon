#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* CFRunLoopStop ends a wait for a Carbon event, as it ends CFRunLoopRun: a program can stop its main thread that way at the end. */

typedef void *EventRef;
extern int32_t ReceiveNextEvent(unsigned long, const void *, double, unsigned char, EventRef *);
extern int32_t RunCurrentEventLoop(double);

static int nested, stops;

static void *stopper(void *unused)
{
    usleep(100000);
    CFRunLoopStop(CFRunLoopGetMain());
    return NULL;
}

static void *watchdog(void *unused)
{
    sleep(8);
    printf("still waiting\n");
    fflush(stdout);
    _exit(1);
}

static void start(void *(*function)(void *))
{
    pthread_t thread;
    pthread_create(&thread, NULL, function, NULL);
    pthread_detach(thread);
}

static void run_inside(CFRunLoopTimerRef timer, void *unused)
{
    start(stopper);
    nested = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 5, false);
}

static void stop_inside(CFRunLoopTimerRef timer, void *unused)
{
    ++stops;
    CFRunLoopStop(CFRunLoopGetMain());
}

static void after(double delay, CFRunLoopTimerCallBack function)
{
    CFRunLoopTimerRef timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + delay, 0, 0, 0, function, NULL);
    CFRunLoopAddTimer(CFRunLoopGetMain(), timer, kCFRunLoopDefaultMode);
    CFRelease(timer);
}

int main(void)
{
    EventRef event;
    for (int k = 0; k < 12; ++k) ReceiveNextEvent(0, NULL, 0.05, 1, &event); /* what a start brings */
    start(watchdog);

    start(stopper);
    int32_t status = ReceiveNextEvent(0, NULL, -1, 1, &event);
    printf("wait without end: %d, event %d\n", (int)status, event != NULL);
    start(stopper);
    printf("wait of 5 seconds: %d\n", (int)ReceiveNextEvent(0, NULL, 5, 1, &event));
    start(stopper);
    printf("event loop: %d\n", (int)RunCurrentEventLoop(-1));
    after(0.05, stop_inside);
    printf("stopped by its own timer: %d, %d\n", (int)ReceiveNextEvent(0, NULL, -1, 1, &event), stops);
    CFRunLoopStop(CFRunLoopGetMain());
    printf("stopped before: %d\n", (int)ReceiveNextEvent(0, NULL, 0.1, 1, &event));
    after(0.05, run_inside);
    printf("a run loop inside: %d", (int)ReceiveNextEvent(0, NULL, 0.6, 1, &event));
    printf(", itself %d\n", nested);
    return 0;
}
