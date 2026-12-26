// sdk: 10.6
// The Window Manager calls a game makes on [window windowRef].
#import <AppKit/AppKit.h>
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void bounds(const char *label, NSWindow *w)
{
    WindowRef ref = [w windowRef];
    Rect r, port, local, widths;
    static const struct {
        const char *name;
        WindowRegionCode code;
    } regions[] = {{"content", kWindowContentRgn}, {"structure", kWindowStructureRgn}, {"global port", kWindowGlobalPortRgn}};
    int bar = (int)([w frame].size.height - [[w contentView] frame].size.height);
    printf("%s:", label);
    for (int k = 0; k < 3; ++k) {
        memset(&r, 0, sizeof(r));
        OSStatus e = GetWindowBounds(ref, regions[k].code, &r);
        printf(" %s %d %d,%d %dx%d", regions[k].name, (int)e, r.left, r.top + (k == 1 ? bar : 0), r.right - r.left, r.bottom - r.top - (k == 1 ? bar : 0));
    }
    memset(&port, 0, sizeof(port));
    memset(&local, 0, sizeof(local));
    memset(&widths, 0, sizeof(widths));
    GetPortBounds(GetWindowPort(ref), &port);
    GetWindowPortBounds(ref, &local);
    OSStatus e = GetWindowStructureWidths(ref, &widths);
    printf(" port %d,%d %dx%d window port %d,%d %dx%d widths %d %d %d %d %d\n", port.left, port.top, port.right - port.left, port.bottom - port.top - bar,
           local.left, local.top, local.right - local.left, local.bottom - local.top - bar, (int)e, widths.top - bar, widths.left, widths.bottom, widths.right);
}

static void to_global(const char *label, NSWindow *w)
{
    Rect s;
    Point p = {0, 0};
    CGrafPtr old = NULL;
    GetPort(&old);
    SetPortWindowPort([w windowRef]);
    LocalToGlobal(&p);
    SetPort(old);
    GetWindowBounds([w windowRef], kWindowStructureRgn, &s);
    int bar = (int)([w frame].size.height - [[w contentView] frame].size.height);
    printf("%s: port's 0,0 is %d,%d from the content's corner\n", label, p.h - s.left, p.v - s.top - bar);
}

static void frame(const char *label, NSWindow *w)
{
    NSRect f = [w frame];
    printf("%s: frame %.0f from the left, content top %.0f below the screen's, %.0fx%.0f\n", label, f.origin.x,
           [[[NSScreen screens] objectAtIndex:0] frame].size.height - NSMaxY(f) + f.size.height - [[w contentView] frame].size.height, f.size.width,
           [[w contentView] frame].size.height);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGFloat height = [[[NSScreen screens] objectAtIndex:0] frame].size.height;
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, height - 400, 320, 200)
                                              styleMask:NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask
                                                backing:NSBackingStoreBuffered defer:NO];
    [w setReleasedWhenClosed:NO];
    [w setTitle:@"a title"];
    WindowRef ref = [w windowRef];
    bounds("new", w);
    to_global("new", w);
    WindowClass class = 0;
    WindowAttributes attributes = 0;
    OSStatus e = GetWindowClass(ref, &class);
    printf("class %d %u", (int)e, (unsigned)class);
    e = GetWindowAttributes(ref, &attributes);
    printf(" attributes %d close %d collapse %d resize %d\n", (int)e, (attributes & kWindowCloseBoxAttribute) != 0,
           (attributes & kWindowCollapseBoxAttribute) != 0, (attributes & kWindowResizableAttribute) != 0);
    printf("valid %d visible %d window number %d\n", IsValidWindowPtr(ref), IsWindowVisible(ref), HIWindowGetCGWindowID(ref) == (CGWindowID)[w windowNumber]);
    CFStringRef title = NULL;
    e = CopyWindowTitleAsCFString(ref, &title);
    printf("title %d %s\n", (int)e, title ? [(NSString *)title UTF8String] : "none");
    e = SetWindowTitleWithCFString(ref, CFSTR("another"));
    printf("set title %d now %s\n", (int)e, [[w title] UTF8String]);

    [w orderFront:nil];
    printf("shown: visible %d\n", IsWindowVisible(ref));
    MoveWindow(ref, 150, 250, false);
    frame("MoveWindow", w);
    bounds("moved", w);
    SizeWindow(ref, 300, 180, true);
    frame("SizeWindow", w);
    Rect r = {300, 200, 500, 520};
    printf("SetWindowBounds %d\n", (int)SetWindowBounds(ref, kWindowContentRgn, &r));
    frame("content", w);
    printf("SetWindowBounds %d\n", (int)SetWindowBounds(ref, kWindowStructureRgn, &r));
    frame("structure", w);
    MoveWindowStructure(ref, 120, 130);
    frame("MoveWindowStructure", w);
    HideWindow(ref);
    printf("HideWindow: visible %d\n", IsWindowVisible(ref));
    ShowWindow(ref);
    printf("ShowWindow: visible %d %d\n", IsWindowVisible(ref), [w isVisible]);
    printf("level group %d\n", GetWindowGroup(ref) != NULL);
    float alpha = 0;
    e = SetWindowAlpha(ref, 0.5f);
    printf("alpha %d", (int)e);
    e = GetWindowAlpha(ref, &alpha);
    printf(" %d %.2f\n", (int)e, alpha);
    printf("event target %d\n", GetWindowEventTarget(ref) != NULL);
    [w close];
    [pool release];
    return 0;
}
