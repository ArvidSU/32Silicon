// sdk: 10.6
/* A thread changes a window while it holds a lock the main thread waits for. What its delegate does then leaves the frames of the
   main thread alone. */
#import <Cocoa/Cocoa.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int stage, resized;
static NSWindow *window;

@interface Watcher : NSObject
@end
@implementation Watcher
- (void)windowDidResize:(NSNotification *)note
{
    volatile char room[3000];
    memset((void *)room, 0x5a, sizeof(room));
    resized += room[17] == 0x5a;
}
@end

@interface Worker : NSObject
@end
@implementation Worker
+ (void)work:(id)unused
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    pthread_mutex_lock(&lock);
    stage = 1;
    usleep(100000);
    for (int k = 0; k < 3; ++k) [window setContentSize:NSMakeSize(400 + k, 300)];
    pthread_mutex_unlock(&lock);
    [pool release];
}
@end

static int __attribute__((noinline)) wait_for_it(unsigned seed)
{
    volatile unsigned kept[64];
    for (unsigned k = 0; k < 64; ++k) kept[k] = seed + k;
    pthread_mutex_lock(&lock);
    pthread_mutex_unlock(&lock);
    int same = 0;
    for (unsigned k = 0; k < 64; ++k) same += kept[k] == seed + k;
    return same;
}

static CFComparisonResult inside(const void *a, const void *b, void *context)
{
    if (!*(int *)context) *(int *)context = wait_for_it(77);
    return a < b ? kCFCompareLessThan : kCFCompareGreaterThan;
}

static void start(void)
{
    stage = 0;
    [NSThread detachNewThreadSelector:@selector(work:) toTarget:[Worker class] withObject:nil];
    while (!stage) usleep(1000);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 240) styleMask:NSTitledWindowMask
                                         backing:NSBackingStoreBuffered defer:NO];
    [window setDelegate:(id)[[Watcher alloc] init]];
    start();
    printf("%d of 64 values are as they were\n", wait_for_it(5));
    printf("%d resizes seen, now %.0f\n", resized, [[window contentView] frame].size.width);
    int same = 0;
    CFMutableArrayRef two = CFArrayCreateMutable(NULL, 0, NULL);
    CFArrayAppendValue(two, "a");
    CFArrayAppendValue(two, "b");
    start();
    CFArraySortValues(two, CFRangeMake(0, 2), inside, &same);
    printf("%d of 64 inside a callback\n", same);
    printf("%d resizes seen, now %.0f\n", resized, [[window contentView] frame].size.width);
    [pool release];
    return 0;
}
