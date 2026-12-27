// sdk: 10.6
// A second thread that asks for events, as a loading screen's does, finds none and waits as long as it said;
// the events stay with the main thread. Current macOS raises an exception instead, which ended Braid.
#import <Cocoa/Cocoa.h>
#include <Carbon/Carbon.h>
#include <sys/time.h>

static double now(void)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return t.tv_sec + t.tv_usec / 1e6;
}

@interface Loader : NSObject
@end

@implementation Loader
- (void)load:(NSConditionLock *)lock
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    int found = 0;
    for (int k = 0; k < 20; ++k)
        found += [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES] != nil;
    found += [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES] != nil;
    double start = now();
    found += [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate dateWithTimeIntervalSinceNow:0.2] inMode:NSDefaultRunLoopMode dequeue:YES] != nil;
    double took = now() - start;
    printf("second thread: found %d, waited %d\n", found, took > 0.15 && took < 2);
    printf("its own event loop: %d\n", (int)RunCurrentEventLoop(0.1));
    [pool drain];
    [lock lock];
    [lock unlockWithCondition:1];
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    for (int k = 0; k < 3; ++k)
        [NSApp postEvent:[NSEvent otherEventWithType:NSApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0
                                             context:nil subtype:7 data1:k data2:0] atStart:NO];
    NSConditionLock *lock = [[NSConditionLock alloc] initWithCondition:0];
    [NSThread detachNewThreadSelector:@selector(load:) toTarget:[Loader new] withObject:lock];
    [lock lockWhenCondition:1];
    [lock unlock];
    int mine = 0;
    for (NSEvent *e; (e = [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate dateWithTimeIntervalSinceNow:0.3] inMode:NSDefaultRunLoopMode dequeue:YES]);)
        mine += [e type] == NSApplicationDefined && [e subtype] == 7;
    printf("main thread: found %d\n", mine);
    [pool drain];
    return 0;
}
