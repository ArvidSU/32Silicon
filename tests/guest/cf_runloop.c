#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

struct counter {
    int fired;
    int limit;
    int retained;
    int released;
};

static const void *counter_retain(const void *info)
{
    ((struct counter *)info)->retained++;
    return info;
}

static void counter_release(const void *info)
{
    ((struct counter *)info)->released++;
}

static void timer_fired(CFRunLoopTimerRef timer, void *info)
{
    struct counter *c = info;
    c->fired++;
    CFRunLoopTimerContext context;
    memset(&context, 0, sizeof(context));
    CFRunLoopTimerGetContext(timer, &context);
    if (c->fired == 1) printf("timer context info matches: %d repeats %d\n", context.info == info, CFRunLoopTimerDoesRepeat(timer));
    if (c->fired >= c->limit) CFRunLoopStop(CFRunLoopGetCurrent());
}

static int observed_entries, observed_exits;

static void observer_fired(CFRunLoopObserverRef observer, CFRunLoopActivity activity, void *info)
{
    if (activity == kCFRunLoopEntry) observed_entries++;
    if (activity == kCFRunLoopExit) observed_exits++;
}

static int performed, scheduled, cancelled;

static void source_schedule(void *info, CFRunLoopRef rl, CFStringRef mode)
{
    scheduled++;
}

static void source_cancel(void *info, CFRunLoopRef rl, CFStringRef mode)
{
    cancelled++;
}

static void source_perform(void *info)
{
    performed++;
    printf("source performed with info %s\n", (const char *)info);
    CFRunLoopStop(CFRunLoopGetCurrent());
}

static int notified;

static void notification(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef info)
{
    char buffer[64];
    CFStringGetCString(name, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf("notification %s observer %s object %d info %d\n", buffer, (const char *)observer, (int)(intptr_t)object,
           info ? (int)CFDictionaryGetCount(info) : -1);
    notified++;
}

static CFRunLoopSourceRef thread_source;
static CFRunLoopRef main_loop;

static void *signaller(void *arg)
{
    CFRunLoopSourceSignal(thread_source);
    CFRunLoopWakeUp(main_loop);
    return NULL;
}

int main(void)
{
    CFRunLoopRef rl = CFRunLoopGetCurrent();
    printf("current is main: %d type %d\n", rl == CFRunLoopGetMain(), CFGetTypeID(rl) == CFRunLoopGetTypeID());
    main_loop = rl;

    struct counter counter = {0, 3, 0, 0};
    CFRunLoopTimerContext context = {0, &counter, counter_retain, counter_release, NULL};
    CFRunLoopTimerRef timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 0.01, 0.01, 0, 0, timer_fired, &context);
    printf("timer created retained %d valid %d interval %.2f\n", counter.retained, CFRunLoopTimerIsValid(timer),
           CFRunLoopTimerGetInterval(timer));
    CFRunLoopAddTimer(rl, timer, kCFRunLoopDefaultMode);
    printf("contains timer: %d\n", CFRunLoopContainsTimer(rl, timer, kCFRunLoopDefaultMode));

    CFRunLoopObserverRef observer = CFRunLoopObserverCreate(NULL, kCFRunLoopEntry | kCFRunLoopExit, true, 0, observer_fired, NULL);
    CFRunLoopAddObserver(rl, observer, kCFRunLoopDefaultMode);

    CFRunLoopRun();
    printf("timer fired %d times\n", counter.fired);
    printf("observer saw entry %d exit %d\n", observed_entries > 0, observed_exits > 0);
    CFRunLoopTimerInvalidate(timer);
    printf("timer valid after invalidate: %d\n", CFRunLoopTimerIsValid(timer));
    CFRelease(timer);
    printf("timer context released: %d\n", counter.released);
    CFRunLoopRemoveObserver(rl, observer, kCFRunLoopDefaultMode);
    CFRelease(observer);

    SInt32 result = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
    printf("run with nothing to do: %d\n", result == kCFRunLoopRunTimedOut || result == kCFRunLoopRunFinished);

    CFRunLoopSourceContext source_context;
    memset(&source_context, 0, sizeof(source_context));
    source_context.info = "the source";
    source_context.schedule = source_schedule;
    source_context.cancel = source_cancel;
    source_context.perform = source_perform;
    thread_source = CFRunLoopSourceCreate(NULL, 0, &source_context);
    CFRunLoopAddSource(rl, thread_source, kCFRunLoopCommonModes);
    printf("scheduled %d contains source %d\n", scheduled, CFRunLoopContainsSource(rl, thread_source, kCFRunLoopDefaultMode));
    pthread_t thread;
    pthread_create(&thread, NULL, signaller, NULL);
    result = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 5.0, true);
    pthread_join(thread, NULL);
    printf("performed %d result handled %d\n", performed, result == kCFRunLoopRunHandledSource || result == kCFRunLoopRunStopped);
    CFRunLoopSourceContext back;
    memset(&back, 0, sizeof(back));
    CFRunLoopSourceGetContext(thread_source, &back);
    printf("source context info: %s\n", (const char *)back.info);
    CFRunLoopRemoveSource(rl, thread_source, kCFRunLoopCommonModes);
    printf("cancelled %d\n", cancelled);
    CFRunLoopSourceInvalidate(thread_source);
    CFRelease(thread_source);

    CFNotificationCenterRef center = CFNotificationCenterGetLocalCenter();
    CFNotificationCenterAddObserver(center, "watcher", notification, CFSTR("Ping"), NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(center, CFSTR("Ping"), (const void *)7, NULL, true);
    CFNotificationCenterPostNotification(center, CFSTR("Pong"), NULL, NULL, true);
    const void *keys[] = {CFSTR("k")};
    const void *values[] = {CFSTR("v")};
    CFDictionaryRef info = CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNotificationCenterPostNotification(center, CFSTR("Ping"), NULL, info, true);
    CFNotificationCenterRemoveObserver(center, "watcher", CFSTR("Ping"), NULL);
    CFNotificationCenterPostNotification(center, CFSTR("Ping"), NULL, NULL, true);
    printf("notifications delivered: %d\n", notified);
    CFRelease(info);
    return 0;
}
