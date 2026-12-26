#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface Watcher : NSObject
@end
@implementation Watcher
- (void)say:(const char *)what
{
    printf("%s, active %d\n", what, [NSApp isActive]);
    fflush(stdout);
}
- (void)applicationWillFinishLaunching:(NSNotification *)note { [self say:"will finish launching"]; }
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    [self say:"did finish launching"];
    [self performSelectorOnMainThread:@selector(performed) withObject:nil waitUntilDone:NO];
    [self performSelector:@selector(delayed) withObject:nil afterDelay:0];
    [NSTimer scheduledTimerWithTimeInterval:0 target:self selector:@selector(timer) userInfo:nil repeats:NO];
    [NSTimer scheduledTimerWithTimeInterval:1.5 target:self selector:@selector(end) userInfo:nil repeats:NO];
}
- (void)applicationWillBecomeActive:(NSNotification *)note { [self say:"will become active"]; }
- (void)applicationDidBecomeActive:(NSNotification *)note { [self say:"did become active"]; }
- (void)performed { [self say:"performed on the main thread"]; }
- (void)delayed { [self say:"performed after no delay"]; }
- (void)timer { [self say:"timer"]; }
- (void)end { exit(0); }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    printf("start\n");
    [NSApplication sharedApplication];
    [NSApp setDelegate:(id)[[Watcher alloc] init]];
    [NSApp run];
    [pool release];
    return 0;
}
