// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static void seen(const char *what, NSView *v, float x, float y)
{
    [v lockFocus];
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(x, y, 4, 4)];
    [v unlockFocus];
    NSColor *c = [[rep colorAtX:1 y:1] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    printf("%s at %g %g: %s%s%s\n", what, x, y, [c redComponent] > .6 ? "red " : "", [c greenComponent] > .6 ? "green " : "",
           [c blueComponent] > .6 ? "blue" : "");
    [rep release];
}

@interface Blue : NSView
@end

@implementation Blue
- (void)drawRect:(NSRect)r { [[NSColor colorWithDeviceRed:0 green:0 blue:1 alpha:1] set]; NSRectFill(r); }
@end

static void image(CGContextRef c, CGRect where)
{
    static unsigned pixels[16];
    for (int i = 0; i < 16; ++i) pixels[i] = i < 8 ? 0x00ff0000 : 0x0000ff00;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef bitmap = CGBitmapContextCreate(pixels, 4, 4, 8, 16, space, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Host);
    CGImageRef i = CGBitmapContextCreateImage(bitmap);
    CGContextSetInterpolationQuality(c, kCGInterpolationNone);
    CGContextDrawImage(c, where, i);
    CGImageRelease(i);
    CGContextRelease(bitmap);
    CGColorSpaceRelease(space);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 200, 120)
        styleMask:NSTitledWindowMask | NSClosableWindowMask backing:NSBackingStoreBuffered defer:NO];
    [w setReleasedWhenClosed:NO];
    Blue *v = [[Blue alloc] initWithFrame:NSMakeRect(0, 0, 200, 120)];
    [w setContentView:v];
    [w makeKeyAndOrderFront:nil];
    [w display];
    seen("drawn by the view", v, 20, 20);
    NSGraphicsContext *g = [NSGraphicsContext graphicsContextWithWindow:w];
    printf("context %d flipped %d to the screen %d attributes %d\n", g != nil, [g isFlipped], [g isDrawingToScreen], [g attributes] != nil);
    [NSGraphicsContext setCurrentContext:g];
    CGContextRef c = (CGContextRef)[g graphicsPort];
    CGAffineTransform m = CGContextGetCTM(c);
    printf("matrix %g %g %g %g %g %g\n", m.a, m.b, m.c, m.d, m.tx, m.ty);
    CGRect clip = CGContextGetClipBoundingBox(c);
    NSRect f = [w frame];
    printf("clip %g %g, whole window %d %d\n", clip.origin.x, clip.origin.y, clip.size.width == f.size.width, clip.size.height == f.size.height);
    image(c, CGRectMake(10, 10, 100, 80));
    CGContextFlush(c);
    seen("picture, upper half", v, 20, 70);
    seen("picture, lower half", v, 20, 20);
    seen("beside it", v, 150, 20);
    [[NSColor colorWithDeviceRed:1 green:1 blue:0 alpha:1] set];
    NSRectFill(NSMakeRect(120, 10, 60, 60));
    [g flushGraphics];
    seen("filled", v, 150, 20);
    [v setNeedsDisplayInRect:NSMakeRect(0, 0, 60, 120)];
    [w displayIfNeeded];
    seen("drawn again", v, 20, 20);
    seen("not drawn again", v, 80, 20);
    seen("not drawn again", v, 150, 20);
    CGContextRef one = (CGContextRef)[w graphicsContext] ? (CGContextRef)[[w graphicsContext] graphicsPort] : NULL;
    printf("window's own context %d\n", one != NULL);
    if (one) {
        CGContextSetRGBFillColor(one, 1, 0, 0, 1);
        CGContextFillRect(one, CGRectMake(150, 90, 20, 20));
        CGContextFlush(one);
        seen("through the window's own", v, 155, 95);
    }
    [w orderOut:nil];
    [pool release];
    return 0;
}
