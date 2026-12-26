// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <string.h>

/* Programs place patterns with the transform they find while a view draws (Firefox does), and put it back later */
extern void CGContextSetCTM(CGContextRef context, CGAffineTransform transform);

@interface Painter : NSView {
@public
    BOOL flipped;
    int drawn;
}
@end

static void show(const char *what, CGAffineTransform t)
{
    printf(" %s %g %g %g %g %g %g\n", what, t.a + 0.0, t.b + 0.0, t.c + 0.0, t.d + 0.0, t.tx + 0.0, t.ty + 0.0);
}

@implementation Painter
- (BOOL)isFlipped { return flipped; }
- (void)drawRect:(NSRect)r
{
    CGContextRef cg = [[NSGraphicsContext currentContext] graphicsPort];
    CGAffineTransform at_start = CGContextGetCTM(cg), now;
    if (drawn++) return;
    printf("%s view\n", flipped ? "flipped" : "plain");
    show("transform", at_start);
    CGContextSaveGState(cg);
    CGContextTranslateCTM(cg, 10, 20);
    CGContextScaleCTM(cg, 2, 3);
    show("moved and scaled", CGContextGetCTM(cg));
    CGContextSetCTM(cg, at_start);
    now = CGContextGetCTM(cg);
    printf(" put back %s\n", CGAffineTransformEqualToTransform(now, at_start) ? "the same" : "different");
    CGContextRestoreGState(cg);
    CGContextRef bitmap = CGBitmapContextCreate(NULL, 8, 8, 8, 32, CGColorSpaceCreateDeviceRGB(), kCGImageAlphaPremultipliedFirst);
    show("bitmap", CGContextGetCTM(bitmap));
    CGContextTranslateCTM(bitmap, 0, 8);
    CGContextScaleCTM(bitmap, 1, -1);
    show("turned bitmap", CGContextGetCTM(bitmap));
    CGContextRelease(bitmap);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int k;
    [NSApplication sharedApplication];
    for (k = 0; k < 2; ++k) {
        NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 200, 150) styleMask:NSBorderlessWindowMask
                                                         backing:NSBackingStoreBuffered defer:NO];
        Painter *view = [[Painter alloc] initWithFrame:NSMakeRect(0, 0, 200, 150)];
        view->flipped = k;
        [window setContentView:view];
        [window orderFront:nil];
        [view display];
        int waited;
        for (waited = 0; !view->drawn && waited < 50; ++waited)
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
        printf("drawn %s\n", view->drawn ? "yes" : "no");
    }
    [pool drain];
    return 0;
}
