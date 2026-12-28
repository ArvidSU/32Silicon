#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "qt_decls.h"

/* Programs draw with QuickDraw into the port of [window windowRef]. */

extern CGrafPtr GetWindowPort(void *window);
extern void QDFlushPortBuffer(CGrafPtr port, RgnHandle region);
extern void GetPort(CGrafPtr *port);
extern void SetPort(CGrafPtr port);
extern OSErr LockPortBits(CGrafPtr port);
extern OSErr UnlockPortBits(CGrafPtr port);
extern PixMapHandle GetPortPixMap(CGrafPtr port);
extern short GetPixDepth(PixMapHandle map);
extern OSStatus QDBeginCGContext(CGrafPtr port, CGContextRef *context);
extern OSStatus QDEndCGContext(CGrafPtr port, CGContextRef *context);
extern void *aglChoosePixelFormat(const void *devices, int count, const int *attributes);
extern void *aglCreateContext(void *format, void *share);
extern unsigned char aglSetWindowRef(void *context, void *window);
extern unsigned char aglDestroyContext(void *context);

static NSWindow *window;

static void settle(void) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]]; }

/* What the window shows; x across and y down from the top left of its content. */
static void seen(const char *what, float x, float y)
{
    settle();
    NSView *all = [window contentView];
    [all lockFocus];
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
        initWithFocusedViewRect:NSMakeRect(x, [all bounds].size.height - y - 4, 4, 4)];
    [all unlockFocus];
    NSColor *c = [[rep colorAtX:1 y:1] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    printf("%s: %s%s%s\n", what, [c redComponent] > .6 ? "red " : "", [c greenComponent] > .6 ? "green " : "",
           [c blueComponent] > .6 ? "blue" : "");
    [rep release];
}

@interface Blue : NSView
@end
@implementation Blue
- (void)drawRect:(NSRect)r
{
    [[NSColor colorWithDeviceRed:0 green:0 blue:1 alpha:1] set];
    NSRectFill([self bounds]);
}
@end

static void paint(int red, int green, int top, int left, int bottom, int right)
{
    RGBColor color = {red ? 0xffff : 0, green ? 0xffff : 0, 0};
    Rect r = {top, left, bottom, right};
    RGBForeColor(&color);
    PaintRect(&r);
}

/* A picture, red on its left half and green on its right, copied to the port */
static void copy(CGrafPtr port, int top, int left)
{
    Rect all = {0, 0, 20, 40}, to = {top, left, top + 20, left + 40};
    GWorldPtr world = NULL;
    CGrafPtr old;
    GDHandle device;
    QTNewGWorld(&world, k32BGRAPixelFormat, &all, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(world));
    GetGWorld(&old, &device);
    SetGWorld(world, NULL);
    paint(1, 0, 0, 0, 20, 20);
    paint(0, 1, 0, 20, 20, 40);
    SetGWorld(port, NULL);
    CopyBits(*(BitMap **)GetGWorldPixMap(world), GetPortBitMapForCopyBits(port), &all, &to, srcCopy, NULL);
    SetGWorld(old, device);
    DisposeGWorld(world);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 200, 120)
        styleMask:NSTitledWindowMask | NSResizableWindowMask backing:NSBackingStoreBuffered defer:NO];
    [window setReleasedWhenClosed:NO];
    Blue *blue = [[Blue alloc] initWithFrame:NSMakeRect(0, 0, 200, 120)];
    [window setContentView:blue];
    [window makeKeyAndOrderFront:nil];
    [window display];
    seen("the view", 10, 10);

    CGrafPtr port = GetWindowPort([window windowRef]);
    Rect b;
    GetPortBounds(port, &b);
    printf("port from %d %d, as wide as the window %d\n", b.top, b.left, b.right == 200);

    copy(port, 0, 0);
    QDFlushPortBuffer(port, NULL);
    seen("copied, left", 5, 5);
    seen("copied, right", 30, 5);
    seen("copied, below", 5, 30);
    copy(port, 40, 100);
    seen("not flushed, left", 105, 45);
    seen("not flushed, right", 130, 45);
    seen("the first stays", 5, 5);

    CGrafPtr old;
    GetPort(&old);
    SetPort(port);
    paint(0, 1, 70, 0, 90, 50);
    RGBColor black = {0, 0, 0};
    RGBForeColor(&black); /* CopyBits tints with it */
    SetPort(old);
    seen("painted", 20, 75);

    printf("lock %d", LockPortBits(port));
    PixMapHandle map = GetPortPixMap(port);
    printf(" pixels %d depth %d\n", map && GetPixBaseAddr(map) != NULL, map ? GetPixDepth(map) : 0);
    for (int y = 100; map && y < 110; ++y) {
        unsigned *row = (unsigned *)(GetPixBaseAddr(map) + y * GetPixRowBytes(map));
        for (int x = 60; x < 80; ++x) row[x] = 0x00ff0000; /* red, the spare byte 0 */
    }
    UnlockPortBits(port);
    QDFlushPortBuffer(port, NULL);
    seen("written", 65, 103);

    CGContextRef c = NULL;
    printf("context %d\n", (int)QDBeginCGContext(port, &c));
    if (c) {
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextFillRect(c, CGRectMake(150, 0, 20, 300));
        QDEndCGContext(port, &c);
    }
    seen("context", 155, 100);

    [blue setNeedsDisplay:YES];
    seen("the view drew again", 5, 5);

    [window setContentSize:NSMakeSize(260, 160)];
    settle();
    copy(port, 0, 0);
    copy(port, 130, 210);
    QDFlushPortBuffer(port, NULL);
    seen("larger, first", 5, 5);
    seen("larger, last", 215, 135);
    GetPortBounds(port, &b);
    printf("port as wide as the window %d\n", b.right == 260);

    /* OpenGL's surface lies over the window's own buffer. */
    [blue setNeedsDisplay:YES];
    settle();
    int attributes[] = {4, 5, 0}; /* RGBA, double buffered */
    void *format = aglChoosePixelFormat(NULL, 0, attributes), *gl = format ? aglCreateContext(format, NULL) : NULL;
    printf("OpenGL %d\n", gl && aglSetWindowRef(gl, [window windowRef]));
    copy(port, 0, 0);
    QDFlushPortBuffer(port, NULL);
    seen("under OpenGL", 5, 5);
    if (gl) aglDestroyContext(gl);

    copy(port, 0, 0);
    [window orderOut:nil];
    [window release];
    [blue release];
    [pool release];
    pool = [[NSAutoreleasePool alloc] init];
    settle();
    printf("done\n");
    [pool release];
    return 0;
}
