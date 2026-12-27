// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <pthread.h>
#include <stdio.h>

/* The eON games show and change their window from a thread of their own while the main thread waits for events */
static NSWindow *window;

@interface Watcher : NSObject
@end

@implementation Watcher
- (void)windowDidMove:(NSNotification *)note { printf("moved\n"); }
- (void)finish:(id)unused
{
    [NSApp stop:nil];
    [NSApp postEvent:[NSEvent otherEventWithType:NSApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0
                                         context:nil subtype:0 data1:0 data2:0] atStart:NO];
}
@end

static Watcher *watcher;

static void show(const char *what)
{
    NSRect r = [window frame];
    printf("%s: \"%s\" %g %g %g %g level %d visible %d\n", what, [[window title] UTF8String], r.origin.x, r.origin.y, r.size.width, r.size.height,
           (int)[window level], [window isVisible]);
}

static void *work(void *unused)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [window setTitle:@"From a thread"];
    show("title");
    [window setFrame:NSMakeRect(120, 130, 200, 150) display:YES];
    show("frame");
    [window setFrameOrigin:NSMakePoint(140, 160)];
    show("origin");
    [window setContentSize:NSMakeSize(80, 60)];
    show("size");
    [window setLevel:NSFloatingWindowLevel];
    show("level");
    [window orderFrontRegardless];
    show("front");
    [window orderOut:nil];
    show("out");
    [window makeKeyAndOrderFront:nil];
    show("key");
    [window performSelector:@selector(orderOut:) withObject:nil];
    show("performed");
    [window close];
    show("closed");
    [watcher performSelectorOnMainThread:@selector(finish:) withObject:nil waitUntilDone:NO];
    [pool drain];
    return unused;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    watcher = [[Watcher alloc] init];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 64, 48) styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO];
    [window setReleasedWhenClosed:NO];
    [window setDelegate:(id)watcher];
    pthread_t thread;
    pthread_create(&thread, NULL, work, NULL);
    [NSApp run];
    pthread_join(thread, NULL);
    printf("done\n");
    [pool drain];
    return 0;
}
