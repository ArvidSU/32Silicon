// sdk: 10.6
#include <Carbon/Carbon.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

enum { kOurs = 'S32t' };
static EventLoopRef thread_loop;
static EventQueueRef thread_queue;
static volatile int step;
static pthread_t helper;

static EventRef make(UInt32 kind)
{
    EventRef e = NULL;
    CreateEvent(NULL, kOurs, kind, GetCurrentEventTime(), kEventAttributeNone, &e);
    return e;
}

static void wait_for(int wanted)
{
    while (step < wanted) usleep(1000);
}

static OSStatus next(EventTimeout timeout, UInt32 *kind)
{
    EventTypeSpec ours[] = {{kOurs, 1}, {kOurs, 2}, {kOurs, 3}};
    EventRef e = NULL;
    OSStatus r = ReceiveNextEvent(3, ours, timeout, true, &e);
    *kind = r == noErr ? GetEventKind(e) : 0;
    if (r == noErr) ReleaseEvent(e);
    return r;
}

static void tick(EventLoopTimerRef timer, void *user)
{
    int *count = user;
    if (pthread_equal(pthread_self(), helper) && ++*count == 3) QuitEventLoop(GetCurrentEventLoop());
}

static void *second(void *unused)
{
    UInt32 kind;
    thread_loop = GetCurrentEventLoop();
    thread_queue = GetCurrentEventQueue();
    printf("second thread: main loop %d, main queue %d, same again %d %d\n", thread_loop == GetMainEventLoop(),
           thread_queue == GetMainEventQueue(), thread_loop == GetCurrentEventLoop(), thread_queue == GetCurrentEventQueue());
    printf("run loop %d\n", GetCFRunLoopFromEventLoop(thread_loop) == CFRunLoopGetCurrent());
    EventRef e = make(1);
    OSStatus first = PostEventToQueue(GetMainEventQueue(), e, kEventPriorityHigh);
    OSStatus again = PostEventToQueue(thread_queue, e, kEventPriorityHigh);
    printf("post to the main queue %d, again %d\n", (int)first, (int)again);
    printf("in main %d, in ours %d\n", IsEventInQueue(GetMainEventQueue(), e), IsEventInQueue(thread_queue, e));
    ReleaseEvent(e);
    OSStatus r = next(0.05, &kind);
    printf("nothing for the second thread %d %u\n", (int)r, (unsigned)kind);
    step = 1;
    r = next(kEventDurationForever, &kind);
    printf("woken by an event %d %u\n", (int)r, (unsigned)kind);
    int count = 0;
    EventLoopTimerRef timer;
    InstallEventLoopTimer(thread_loop, 0.01, 0.01, tick, &count, &timer);
    r = RunCurrentEventLoop(5);
    RemoveEventLoopTimer(timer);
    printf("timer on this thread %d times, %d\n", count, (int)r);
    r = RunCurrentEventLoop(0.02);
    printf("time over %d\n", (int)r);
    step = 2;
    r = RunCurrentEventLoop(kEventDurationForever);
    printf("ended by the main thread %d\n", (int)r);
    e = make(3);
    PostEventToQueue(thread_queue, e, kEventPriorityStandard);
    ReleaseEvent(e);
    printf("left over %u\n", (unsigned)GetNumEventsInQueue(thread_queue));
    FlushEventQueue(thread_queue);
    printf("flushed %u\n", (unsigned)GetNumEventsInQueue(thread_queue));
    step = 3;
    return NULL;
}

static void *poster(void *unused)
{
    for (int k = 0; k < 2000; ++k) {
        EventRef e = make(2);
        PostEventToQueue(GetMainEventQueue(), e, k % 3);
        ReleaseEvent(e);
        if (k % 50 == 0) DrawMenuBar();
    }
    return NULL;
}

int main(void)
{
    UInt32 kind;
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("main thread: main loop %d, main queue %d\n", GetCurrentEventLoop() == GetMainEventLoop(),
           GetCurrentEventQueue() == GetMainEventQueue());
    pthread_create(&helper, NULL, second, NULL);
    wait_for(1);
    OSStatus r = next(1, &kind);
    printf("main thread gets %d %u\n", (int)r, (unsigned)kind);
    usleep(50000);
    EventRef e = make(2);
    PostEventToQueue(thread_queue, e, kEventPriorityStandard);
    ReleaseEvent(e);
    wait_for(2);
    usleep(50000);
    QuitEventLoop(thread_loop);
    pthread_join(helper, NULL);
    r = next(0, &kind);
    printf("nothing left %d\n", (int)r);

    pthread_t posters[4];
    for (int k = 0; k < 4; ++k) pthread_create(posters + k, NULL, poster, NULL);
    int got = 0;
    while (next(1, &kind) == noErr) ++got;
    for (int k = 0; k < 4; ++k) pthread_join(posters[k], NULL);
    printf("from four threads %d\n", got);
    return 0;
}
