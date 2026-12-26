// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

enum { FullScreenMask = 1 << 14, CollectionPrimary = 1 << 7 };

@interface NSWindow (Lion)
- (void)toggleFullScreen:(id)sender;
@end

static int events;

static int full(NSNotification *note) { return ([[note object] styleMask] & FullScreenMask) != 0; }

@interface Watcher : NSObject
@end

@implementation Watcher
- (void)windowWillEnterFullScreen:(NSNotification *)note
{
    NSWindow *window = [note object];
    [window setStyleMask:[window styleMask] | NSResizableWindowMask];
    printf("will enter: full screen %d, resizable %d\n", full(note), ([window styleMask] & NSResizableWindowMask) != 0);
    events++;
}
- (void)windowDidEnterFullScreen:(NSNotification *)note
{
    printf("did enter: full screen %d\n", full(note));
    events++;
}
- (void)windowWillExitFullScreen:(NSNotification *)note
{
    printf("will exit: full screen %d\n", full(note));
    events++;
}
- (void)windowDidExitFullScreen:(NSNotification *)note
{
    printf("did exit: full screen %d\n", full(note));
    events++;
}
@end

static void wait_for(int count)
{
    for (int k = 0; events < count && k < 200; k++)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 200) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    [window setCollectionBehavior:CollectionPrimary];
    Watcher *watcher = [[Watcher alloc] init];
    [window setDelegate:(id)watcher];
    [window toggleFullScreen:nil];
    wait_for(2);
    printf("in full screen %d\n", ([window styleMask] & FullScreenMask) != 0);
    [window toggleFullScreen:nil];
    wait_for(4);
    printf("after exit %d, resizable %d\n", ([window styleMask] & FullScreenMask) != 0,
           ([window styleMask] & NSResizableWindowMask) != 0);
    [window setDelegate:nil];
    [watcher release];
    [window release];
    [pool release];
    return 0;
}
