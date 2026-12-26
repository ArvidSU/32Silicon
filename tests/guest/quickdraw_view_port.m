// sdk: 10.6
#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#include <stdio.h>

static void rect(const char *what, const Rect *r) { printf(" %s %d %d %d %d", what, r->top, r->left, r->bottom, r->right); }

static void port(const char *when, NSQuickDrawView *v)
{
    CGrafPtr p = (CGrafPtr)[v qdPort];
    printf("%s: port %s", when, p ? "yes" : "no");
    if (p) {
        PixMapHandle m = GetPortPixMap(p);
        LockPortBits(p);
        Rect b, r;
        GetPixBounds(m, &b);
        GetPortBounds(p, &r);
        NSWindow *w = [v window];
        NSRect f = [w frame], in = [v convertRect:[v bounds] toView:nil];
        int above = (int)(f.size.height - NSMaxY(in)), left = (int)NSMinX(in);
        printf(" pixels %s depth %d format %.4s%x", GetPixBaseAddr(m) ? "yes" : "no", GetPixDepth(m),
               (**m).pixelFormat > 0x20000000 ? (char *)&(**m).pixelFormat : "", (unsigned)(**m).pixelFormat);
        rect("bounds from view", &r);
        printf(" memory starts %d above %d left", -b.top == above, -b.left == left);
        printf(" covers window %d %d row %d\n", b.right - b.left == (int)f.size.width, b.bottom - b.top == (int)f.size.height,
               (int)GetPixRowBytes(m) >= 4 * (b.right - b.left));
        UnlockPortBits(p);
    } else {
        printf("\n");
    }
}

static unsigned *at(NSQuickDrawView *v, int x, int y)
{
    CGrafPtr p = (CGrafPtr)[v qdPort];
    PixMapHandle m = GetPortPixMap(p);
    Rect b;
    GetPixBounds(m, &b);
    return (unsigned *)(GetPixBaseAddr(m) + (y - b.top) * GetPixRowBytes(m)) + (x - b.left);
}

static void seen(const char *what, NSQuickDrawView *v, int x, int y)
{
    [v lockFocus];
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(x, y, 4, 4)];
    [v unlockFocus];
    NSColor *c = [[rep colorAtX:1 y:1] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    printf("%s at %d %d: %s%s%s\n", what, x, y, [c redComponent] > .6 ? "red " : "", [c greenComponent] > .6 ? "green " : "",
           [c blueComponent] > .6 ? "blue" : "");
    [rep release];
}

static void fill(NSQuickDrawView *v, int x, int y, unsigned pixel)
{
    LockPortBits((CGrafPtr)[v qdPort]);
    for (int i = 0; i < 100; ++i) *at(v, x + i % 10, y + i / 10) = pixel;
    UnlockPortBits((CGrafPtr)[v qdPort]);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 200, 120)
        styleMask:NSTitledWindowMask | NSClosableWindowMask backing:NSBackingStoreBuffered defer:NO];
    [w setReleasedWhenClosed:NO];
    NSQuickDrawView *v = [[NSQuickDrawView alloc] initWithFrame:NSMakeRect(0, 0, 200, 120)];
    port("alone", v);
    [[w contentView] addSubview:v];
    port("in a window", v);
    [w makeKeyAndOrderFront:nil];
    port("shown", v);
    [v lockFocus];
    port("locked", v);
    [v unlockFocus];
    port("unlocked", v);
    if ([v qdPort]) {
        fill(v, 10, 20, 0xffff0000);
        fill(v, 30, 20, 0xff00ff00);
        fill(v, 50, 100, 0xff0000ff);
        RgnHandle dirty = NewRgn();
        SetRectRgn(dirty, 0, 0, 200, 120);
        QDFlushPortBuffer((CGrafPtr)[v qdPort], dirty);
        DisposeRgn(dirty);
        seen("flushed", v, 13, 23);
        seen("flushed", v, 33, 23);
        seen("flushed", v, 53, 103);
        fill(v, 30, 20, 0xffff0000);
        seen("written later", v, 33, 23);
        RGBColor green = {0, 0xffff, 0};
        SetPort((GrafPtr)[v qdPort]);
        RGBForeColor(&green);
        Rect r = {60, 60, 80, 90};
        PaintRect(&r);
        LockPortBits((CGrafPtr)[v qdPort]);
        printf("painted, in memory %08x and beside it %d\n", *at(v, 70, 70) & 0xffffff, (*at(v, 70, 85) & 0xffffff) == 0x00ff00);
        UnlockPortBits((CGrafPtr)[v qdPort]);
        CGContextRef cg = NULL;
        if (QDBeginCGContext((CGrafPtr)[v qdPort], &cg) == noErr) {
            CGContextSetRGBFillColor(cg, 1, 0, 0, 1);
            CGContextFillRect(cg, CGRectMake(100, 5, 20, 10));
            CGContextFlush(cg);
            QDEndCGContext((CGrafPtr)[v qdPort], &cg);
            LockPortBits((CGrafPtr)[v qdPort]);
            printf("filled from the lower left corner %d %d\n", (*at(v, 105, 110) & 0xffffff) != (*at(v, 105, 90) & 0xffffff), (*at(v, 105, 10) & 0xffffff) == (*at(v, 105, 90) & 0xffffff));
            UnlockPortBits((CGrafPtr)[v qdPort]);
        }
        SetPort((GrafPtr)[v qdPort]);
        Point p = {0, 0};
        LocalToGlobal(&p);
        NSPoint q = [w convertBaseToScreen:[v convertPoint:NSMakePoint(0, 0) toView:nil]];
        printf("global origin across %d down %d\n", p.h == (int)q.x, p.v == (int)([[NSScreen mainScreen] frame].size.height - q.y));
    }
    [v setFrame:NSMakeRect(30, 10, 100, 60)];
    [v lockFocus];
    port("moved", v);
    [v unlockFocus];
    [w orderOut:nil];
    port("hidden", v);
    [pool release];
    return 0;
}
