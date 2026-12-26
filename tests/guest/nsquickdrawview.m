// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <AppKit/AppKit.h>
#include <Carbon/Carbon.h>
#include <stdio.h>

@interface Painter : NSQuickDrawView {
@public
    int draws;
    CGrafPtr current_during_draw;
}
@end

@implementation Painter
- (void)drawRect:(NSRect)dirty
{
    draws++;
    GDHandle device;
    GetGWorld(&current_during_draw, &device);
    SetGWorld((CGrafPtr)[self qdPort], NULL);
    RGBColor red = {0xFFFF, 0, 0};
    RGBForeColor(&red);
    Rect r = {10, 20, 30, 50};
    PaintRect(&r);
}
@end

static void sample(NSBitmapImageRep *rep, NSView *view, double x, double y, const char *label)
{
    double scale = (double)[rep pixelsWide] / NSWidth([view bounds]);
    NSUInteger p[5] = {0};
    [rep getPixel:p atX:(NSInteger)(x * scale) y:(NSInteger)(y * scale)];
    printf("%s %d\n", label, p[0] > 230 && p[1] < 60 && p[2] < 60);
}

static void bounds(const char *label, void *port)
{
    Rect b = {-1, -1, -1, -1};
    if (port) GetPortBounds((CGrafPtr)port, &b);
    printf("%s: port %d bounds %d %d %d %d\n", label, port != NULL, b.top, b.left, b.bottom, b.right);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    Painter *view = [[Painter alloc] initWithFrame:NSMakeRect(10, 20, 80, 60)];
    bounds("alone", [view qdPort]);
    printf("flipped %d opaque %d\n", [view isFlipped], [view isOpaque]);
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 200, 150) styleMask:NSBorderlessWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    [[window contentView] addSubview:view];
    bounds("in a window", [view qdPort]);
    [view lockFocus];
    void *port = [view qdPort];
    bounds("focused", port);
    CGrafPtr current = NULL;
    GDHandle device;
    GetGWorld(&current, &device);
    printf("current is qd port %d\n", current == (CGrafPtr)port);
    Point at = {0, 0};
    LocalToGlobal(&at);
    CGRect screen = CGDisplayBounds(CGMainDisplayID());
    NSPoint corner = [window convertBaseToScreen:[view convertPoint:NSZeroPoint toView:nil]];
    printf("origin in the window %d %d matches the view %d\n", (int)(at.v - (screen.size.height - 250)), at.h - 100,
           at.h == (int)corner.x && at.v == (int)(screen.size.height - corner.y));
    [view unlockFocus];
    printf("same port after drawing %d\n", [view qdPort] == port);
    NSBitmapImageRep *rep = [view bitmapImageRepForCachingDisplayInRect:[view bounds]];
    [view cacheDisplayInRect:[view bounds] toBitmapImageRep:rep];
    printf("drew %d current was qd port %d\n", view->draws > 0, view->current_during_draw == (CGrafPtr)port);
    sample(rep, view, 30, 15, "painted");
    sample(rep, view, 5, 5, "outside");
    sample(rep, view, 30, 45, "below");
    [view setFrameSize:NSMakeSize(100, 40)];
    [view lockFocus];
    bounds("resized", [view qdPort]);
    [view unlockFocus];
    [view removeFromSuperview];
    [view release];
    [window release];
    [pool release];
    return 0;
}
