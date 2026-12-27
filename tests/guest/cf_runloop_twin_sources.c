#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static int counts[2];

static void timers(void *info) { ++counts[0]; }
static void posted(void *info) { ++counts[1]; }
static Boolean same(const void *a, const void *b) { return a == b; }

static CFRunLoopSourceRef add(void *info, Boolean (*equal)(const void *, const void *), void (*perform)(void *))
{
    CFRunLoopSourceContext context = {0};
    context.info = info;
    context.equal = equal;
    context.perform = perform;
    CFRunLoopSourceRef s = CFRunLoopSourceCreate(NULL, 0, &context);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), s, kCFRunLoopCommonModes);
    return s;
}

static void run(const char *what, Boolean (*equal)(const void *, const void *))
{
    int shared = 0;
    counts[0] = counts[1] = 0;
    CFRunLoopSourceRef a = add(&shared, equal, timers), b = add(&shared, equal, posted), c = add(&shared, equal, timers);
    printf("%s: a and b %s, a and c %s\n", what, CFEqual(a, b) ? "equal" : "different",
           CFEqual(a, c) ? "equal" : "different");
    CFRunLoopSourceSignal(a);
    CFRunLoopSourceSignal(b);
    while (CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true) == kCFRunLoopRunHandledSource) {}
    printf("  performed %d and %d\n", counts[0], counts[1]);
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), a, kCFRunLoopCommonModes);
    printf("  b %s\n", CFRunLoopContainsSource(CFRunLoopGetCurrent(), b, kCFRunLoopDefaultMode) ? "stays" : "is gone");
    CFRunLoopSourceInvalidate(a);
    CFRunLoopSourceInvalidate(b);
    CFRunLoopSourceInvalidate(c);
    CFRelease(a);
    CFRelease(b);
    CFRelease(c);
}

int main(void)
{
    run("with an equal callback", same);
    run("without one", NULL);
    return 0;
}
