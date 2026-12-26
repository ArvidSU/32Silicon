// sdk: 10.6
// Text Input Sources and Keyboard Layout Services called from a secondary thread answer
// as they do on the main thread, both while the main thread runs its run loop and while
// it waits in pthread_join. Current macOS asserts some TIS calls onto the main queue,
// which killed Grid 2's and DiRT 3's game threads.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/time.h>

#define QUERIES 7

static CFStringRef id_of(TISInputSourceRef s)
{
    if (!s) return CFSTR("(none)");
    CFStringRef id = TISGetInputSourceProperty(s, kTISPropertyInputSourceID);
    id = id ? CFStringCreateCopy(NULL, id) : CFSTR("(no id)");
    CFRelease(s);
    return id;
}

static void query(CFStringRef *out)
{
    out[0] = id_of(TISCopyCurrentKeyboardInputSource());
    out[1] = id_of(TISCopyCurrentKeyboardLayoutInputSource());
    out[2] = id_of(TISCopyCurrentASCIICapableKeyboardInputSource());
    out[3] = id_of(TISCopyCurrentASCIICapableKeyboardLayoutInputSource());
    CFArrayRef list = TISCreateASCIICapableInputSourceList();
    out[4] = CFStringCreateWithFormat(NULL, NULL, CFSTR("%ld"), list ? (long)CFArrayGetCount(list) : -1L);
    if (list) CFRelease(list);
    KeyboardLayoutRef layout = NULL;
    CFStringRef name = NULL;
    KLGetCurrentKeyboardLayout(&layout);
    if (layout) KLGetKeyboardLayoutProperty(layout, kKLName, (const void **)&name);
    out[5] = name ? CFStringCreateCopy(NULL, name) : CFSTR("(none)");
    CFIndex count = 0;
    KLGetKeyboardLayoutCount(&count);
    out[6] = CFStringCreateWithFormat(NULL, NULL, CFSTR("%ld"), (long)count);
}

static CFStringRef on_main[QUERIES], on_worker[QUERIES];
static double worker_seconds;
static int stop_loop;

static double now(void)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return t.tv_sec + t.tv_usec / 1e6;
}

static void *worker(void *arg)
{
    double start = now();
    query(on_worker);
    worker_seconds = now() - start;
    if (stop_loop) {
        CFRunLoopStop(CFRunLoopGetMain());
        CFRunLoopWakeUp(CFRunLoopGetMain());
    }
    return NULL;
}

static void timer_fired(CFRunLoopTimerRef timer, void *info) {}

static void compare(const char *label)
{
    int same = 1;
    for (int k = 0; k < QUERIES; ++k) {
        if (!CFEqual(on_main[k], on_worker[k])) {
            same = 0;
            char a[128] = "", b[128] = "";
            CFStringGetCString(on_main[k], a, sizeof a, kCFStringEncodingUTF8);
            CFStringGetCString(on_worker[k], b, sizeof b, kCFStringEncodingUTF8);
            printf("  query %d: main %s, worker %s\n", k, a, b);
        }
    }
    printf("%s: worker matches main %d\n", label, same);
}

int main(void)
{
    query(on_main);
    printf("layout found %d\n", !CFEqual(on_main[1], CFSTR("(none)")));

    pthread_t t;
    stop_loop = 1;
    CFRunLoopTimerRef keep_alive = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 1000, 0, 0, 0,
                                                        timer_fired, NULL);
    CFRunLoopAddTimer(CFRunLoopGetMain(), keep_alive, kCFRunLoopCommonModes);
    pthread_create(&t, NULL, worker, NULL);
    CFRunLoopRun();
    pthread_join(t, NULL);
    compare("main in its run loop");
    printf("answered within half a second %d\n", worker_seconds < 0.5);

    stop_loop = 0;
    pthread_create(&t, NULL, worker, NULL);
    pthread_join(t, NULL);
    compare("main in pthread_join");
    CFRunLoopTimerInvalidate(keep_alive);
    CFRelease(keep_alive);
    return 0;
}
