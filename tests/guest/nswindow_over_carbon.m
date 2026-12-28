// sdk: 10.6
/* the Cocoa window that initWithWindowRef: makes for a Carbon window, and its way into full screen */
#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>

enum { FullScreenMask = 1 << 14, FullScreenPrimary = 1 << 7 };

@interface NSWindow (Lion)
- (void)toggleFullScreen:(id)sender;
@end

static int entered, left, options, moved, resized, bounds_changed;

@interface Watcher : NSObject
@end
@implementation Watcher
- (NSUInteger)window:(NSWindow *)window willUseFullScreenPresentationOptions:(NSUInteger)proposed
{
    ++options;
    return NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar | 1 << 10;
}
- (void)windowDidEnterFullScreen:(NSNotification *)note { ++entered; }
- (void)windowDidExitFullScreen:(NSNotification *)note { ++left; }
- (void)windowDidMove:(NSNotification *)note { ++moved; }
- (void)windowDidResize:(NSNotification *)note { ++resized; }
@end

static OSStatus on_bounds(EventHandlerCallRef next, EventRef event, void *user)
{
    ++bounds_changed;
    return eventNotHandledErr;
}

static void wait_for(int *what, double most)
{
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:most];
    while (!*what && [end timeIntervalSinceNow] > 0) [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
}

static void show(const char *what, NSWindow *window, WindowRef ref)
{
    Rect r;
    GetWindowBounds(ref, kWindowContentRgn, &r);
    NSRect f = [window frame];
    double top = [[[NSScreen screens] objectAtIndex:0] frame].size.height - NSMaxY(f);
    printf("%s: carbon %d,%d %dx%d cocoa %g,%g %gx%g\n", what, r.left, r.top, r.right - r.left, r.bottom - r.top, f.origin.x, top,
           f.size.width, f.size.height);
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    Rect r = {100, 120, 400, 520};
    WindowRef ref = NULL;
    printf("carbon window %d\n", (int)CreateNewWindow(kSimpleWindowClass, kWindowStandardHandlerAttribute | kWindowCompositingAttribute, &r, &ref));
    EventTypeSpec type = {kEventClassWindow, kEventWindowBoundsChanged};
    InstallWindowEventHandler(ref, NewEventHandlerUPP(on_bounds), 1, &type, NULL, NULL);
    ShowWindow(ref);
    NSWindow *window = [[NSWindow alloc] initWithWindowRef:ref];
    printf("cocoa window %d, for the same carbon window %d, borderless %d\n", window != nil, [window windowRef] == ref,
           [window styleMask] == NSBorderlessWindowMask);
    printf("delegate %d, behaviour %lu\n", [window delegate] != nil, (unsigned long)[window collectionBehavior]);
    show("start", window, ref);

    Watcher *watcher = [Watcher new];
    [window setDelegate:(id)watcher];
    printf("its delegate %d\n", [window delegate] == (id)watcher);
    bounds_changed = 0;
    MoveWindow(ref, 200, 150, false);
    SizeWindow(ref, 420, 310, true);
    wait_for(&resized, 1);
    printf("carbon hears of it %d, cocoa hears of the move %d and the size %d\n", bounds_changed > 0, moved > 0, resized > 0);
    show("moved", window, ref);

    [window setCollectionBehavior:[window collectionBehavior] | FullScreenPrimary];
    printf("behaviour %lu\n", (unsigned long)[window collectionBehavior]);
    [window toggleFullScreen:watcher];
    wait_for(&entered, 6);
    printf("entered %d, full screen %d\n", entered, ([window styleMask] & FullScreenMask) != 0);
    [window toggleFullScreen:watcher];
    wait_for(&left, 6);
    printf("left %d, full screen %d\n", left, ([window styleMask] & FullScreenMask) != 0);
    show("back", window, ref);
    [window setDelegate:nil];
    printf("no delegate %d\n", [window delegate] == nil);
    [window release];
    printf("still a window %d\n", IsValidWindowPtr(ref));
    DisposeWindow(ref);
    [pool drain];
    return 0;
}
