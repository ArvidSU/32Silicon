#import <Foundation/Foundation.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

@interface NSObject (EventBenchAppKit)
+ (id)sharedApplication;
- (id)nextEventMatchingMask:(NSUInteger)mask untilDate:(NSDate *)date inMode:(NSString *)mode dequeue:(BOOL)dequeue;
- (void)sendEvent:(id)event;
- (BOOL)isRunning;
- (id)initWithContentRect:(NSRect)rect styleMask:(NSUInteger)style backing:(NSUInteger)backing defer:(BOOL)defer;
- (void)orderFront:(id)sender;
- (void)close;
@end

static id app;

typedef void *EventRef;
extern int32_t ReceiveNextEvent(uint32_t, const void *, double, uint8_t, EventRef *);
extern void ReleaseEvent(EventRef);

@interface NSObject (EventBench)
- (unsigned)eventBenchValue;
@end

@implementation NSObject (EventBench)
- (unsigned)eventBenchValue
{
    return 1;
}
@end

static void report(const char *name, clock_t start, unsigned calls)
{
    double ns = (double)(clock() - start) / CLOCKS_PER_SEC * 1e9 / calls;
    printf("%s: %.1f ns/call\n", name, ns);
}

static unsigned cocoa_poll(void)
{
    unsigned got = 0;
    NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
    id event;
    while ((event = [app nextEventMatchingMask:NSUIntegerMax untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode
                                       dequeue:YES])) {
        [app sendEvent:event];
        ++got;
    }
    [inner release];
    return got;
}

static unsigned carbon_poll(void)
{
    EventRef event = NULL;
    if (ReceiveNextEvent(0, NULL, 0, 1, &event) != 0) return 0;
    ReleaseEvent(event);
    return 1;
}

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    unsigned scale = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    unsigned n = 2000 * scale;
    unsigned long sum = 0;
    app = [NSClassFromString(@"NSApplication") sharedApplication];
    id window = [[NSClassFromString(@"NSWindow") alloc] initWithContentRect:NSMakeRect(0, 0, 320, 240) styleMask:1
                                                                    backing:2 defer:NO];
    [window orderFront:nil];

    for (unsigned i = 0; i < 200; ++i) {
        sum += cocoa_poll();
        sum += carbon_poll();
        usleep(500);
    }

    clock_t t = clock();
    for (unsigned i = 0; i < n; ++i) sum += cocoa_poll();
    report("cocoa event poll", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += carbon_poll();
    report("carbon event poll", t, n);

    t = clock();
    for (unsigned i = 0; i < n * 50; ++i) sum += [NSDate distantPast] != nil;
    report("host class message with categories", t, n * 50);

    t = clock();
    for (unsigned i = 0; i < n * 50; ++i) sum += [app isRunning];
    report("host message with categories", t, n * 50);

    t = clock();
    for (unsigned i = 0; i < n * 50; ++i) sum += [app eventBenchValue];
    report("host category message", t, n * 50);

    t = clock();
    for (unsigned i = 0; i < n * 50; ++i) {
        NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
        [inner release];
    }
    report("pool alloc, init and release", t, n * 50);

    t = clock();
    for (unsigned i = 0; i < n * 50; ++i) {
        NSAutoreleasePool *inner = [NSAutoreleasePool new];
        [inner drain];
    }
    report("pool new and drain", t, n * 50);

    t = clock();
    for (unsigned i = 0; i < n * 10; ++i) {
        NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
        sum += [[NSString stringWithFormat:@"%u", i] length];
        [inner drain];
    }
    report("pool with an autoreleased object", t, n * 10);

    [window close];
    printf("sum %lu\n", sum);
    [pool release];
    return 0;
}
