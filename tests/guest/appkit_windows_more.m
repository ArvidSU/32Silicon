// sdk: 10.6
// Which notifications a window posts, in which order, and the drawing functions without an object.
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <string.h>

@interface Watcher : NSObject {
@public
    char seen[2048];
}
- (void)note:(NSNotification *)n;
@end
@implementation Watcher
- (void)note:(NSNotification *)n
{
    const char *name = [[n name] UTF8String];
    if (!strncmp(name, "NSWindow", 8)) name += 8;
    if (strlen(seen) + strlen(name) + 2 < sizeof(seen)) {
        strcat(seen, " ");
        strncat(seen, name, strlen(name) - strlen("Notification"));
    }
}
@end

static Watcher *watcher;

static void settle(void)
{
    for (int k = 0; k < 10; ++k) {
        NSEvent *e;
        while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate dateWithTimeIntervalSinceNow:0.02] inMode:NSDefaultRunLoopMode dequeue:YES]))
            [NSApp sendEvent:e];
    }
}

static void step(const char *label)
{
    printf("%s:%s\n", label, watcher->seen[0] ? watcher->seen : " nothing");
    watcher->seen[0] = 0;
}

static void pixel(const char *label, NSBitmapImageRep *rep, int x, int y)
{
    unsigned char *p = [rep bitmapData] + y * [rep bytesPerRow] + x * 4;
    printf(" %s %02x%02x%02x%02x", label, p[0], p[1], p[2], p[3]);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    printf("application load %d again %d app %d\n", NSApplicationLoad(), NSApplicationLoad(), NSApp != nil);
    [NSApplication sharedApplication];
    watcher = [[Watcher alloc] init];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 300, 200)
                                              styleMask:NSTitledWindowMask | NSMiniaturizableWindowMask | NSResizableWindowMask
                                                backing:NSBackingStoreBuffered defer:NO];
    [w setReleasedWhenClosed:NO];
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    NSArray *names = [NSArray arrayWithObjects:NSWindowDidMoveNotification, NSWindowDidResizeNotification, NSWindowWillCloseNotification,
                                               NSWindowWillMoveNotification, nil];
    for (NSString *name in names) [center addObserver:watcher selector:@selector(note:) name:name object:w];
    [center addObserver:watcher selector:@selector(note:) name:NSViewFrameDidChangeNotification object:[w contentView]];

    [w setFrameOrigin:NSMakePoint(120, 130)];
    step("move");
    [w setFrameOrigin:NSMakePoint(120, 130)];
    step("move to the same place");
    [w setContentSize:NSMakeSize(320, 210)];
    step("resize");
    NSRect f = [w frame];
    [w setFrame:f display:NO];
    step("same frame");
    f.origin.x += 10;
    f.size.width += 10;
    [w setFrame:f display:NO];
    step("move and resize");
    f.origin.y -= 10;
    f.size.height += 10;
    [w setFrame:f display:NO];
    step("grow downwards");
    [w setFrameTopLeftPoint:NSMakePoint(50, 500)];
    step("top left");
    [w center];
    step("center");
    [w orderFront:nil];
    step("order front");
    [w orderOut:nil];
    step("order out");
    [[w contentView] setPostsFrameChangedNotifications:NO];
    [w setContentSize:NSMakeSize(200, 100)];
    step("resize without view notes");
    [w close];
    step("close");

    NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    [center addObserver:watcher selector:@selector(note:) name:NSViewFrameDidChangeNotification object:view];
    [view setFrame:NSMakeRect(0, 0, 10, 10)];
    step("view same frame");
    [view setFrameOrigin:NSMakePoint(1, 1)];
    step("view origin");
    [view setFrameSize:NSMakeSize(11, 11)];
    step("view size");
    [view setFrame:NSMakeRect(2, 2, 20, 20)];
    step("view frame");
    [view setFrameRotation:30];
    step("view rotation");
    printf("posts %d\n", [view postsFrameChangedNotifications]);

    NSDisableScreenUpdates();
    NSEnableScreenUpdates();
    printf("screen updates off and on\n");

    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:16 pixelsHigh:16 bitsPerSample:8 samplesPerPixel:4
                                                                      hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:64 bitsPerPixel:32];
    memset([rep bitmapData], 0, 64 * 16);
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
    [[NSColor colorWithDeviceRed:1 green:0 blue:0 alpha:1] set];
    NSRectFill(NSMakeRect(0, 0, 16, 16));
    printf("fill");
    pixel("all", rep, 8, 8);
    NSEraseRect(NSMakeRect(0, 0, 4, 4));
    [NSGraphicsContext currentContext];
    pixel("erased bottom left", rep, 1, 14);
    pixel("top left kept", rep, 1, 1);
    printf("\noperations");
    static const struct {
        const char *name;
        NSCompositingOperation op;
    } ops[] = {{"clear", NSCompositeClear}, {"copy", NSCompositeCopy}, {"over", NSCompositeSourceOver}, {"in", NSCompositeSourceIn},
               {"out", NSCompositeSourceOut}, {"atop", NSCompositeSourceAtop}, {"dest over", NSCompositeDestinationOver}, {"xor", NSCompositeXOR},
               {"darker", NSCompositePlusDarker}, {"lighter", NSCompositePlusLighter}};
    for (unsigned k = 0; k < sizeof(ops) / sizeof(ops[0]); ++k) {
        [[NSColor colorWithDeviceRed:0 green:0 blue:1 alpha:1] set];
        NSRectFill(NSMakeRect(0, 0, 16, 16));
        [[NSColor colorWithDeviceRed:0 green:1 blue:0 alpha:0.5] set];
        NSRectFillUsingOperation(NSMakeRect(8, 8, 8, 8), ops[k].op);
        [[NSGraphicsContext currentContext] flushGraphics];
        pixel(ops[k].name, rep, 12, 3);
    }
    printf("\n");
    [NSGraphicsContext restoreGraphicsState];
    [rep release];
    [w release];
    [pool release];
    return 0;
}
