// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

static BOOL can_draw;

/* FLTK leaves the focus and takes it again for each drawing, also inside drawRect: */
@interface Refocusing : NSView {
@public
    int way;
    CGContextRef kept;
}
@end

@implementation Refocusing
- (void)drawRect:(NSRect)rect
{
    [[NSColor redColor] set];
    NSRectFill([self bounds]);
    if (way == 1) {
        [[NSView focusView] unlockFocus];
        [self lockFocus];
    } else if (way == 2) {
        [self lockFocus];
    } else if (way == 3) {
        if (kept) CGContextRestoreGState(kept);
        [[NSView focusView] unlockFocus];
        [self lockFocus];
        kept = [[NSGraphicsContext currentContext] graphicsPort];
        CGContextSaveGState(kept);
        CGContextTranslateCTM(kept, 0, [self bounds].size.height);
        CGContextScaleCTM(kept, 1, -1);
        CGContextClipToRect(kept, CGRectMake(0, 0, 50, 20));
    } else if (way == 4) {
        CGContextTranslateCTM([[NSGraphicsContext currentContext] graphicsPort], 30, 0);
        can_draw = [self lockFocusIfCanDraw];
    }
    [[NSColor blueColor] set];
    NSRectFill(NSMakeRect(0, 0, 50, 50));
    if (way == 2 || way == 4) [self unlockFocus];
}
@end

static char at(NSBitmapImageRep *rep, int x, int y)
{
    NSColor *c = [[rep colorAtX:x y:y] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if ([c redComponent] > 0.6 && [c blueComponent] < 0.4) return 'r';
    if ([c blueComponent] > 0.6 && [c redComponent] < 0.4) return 'b';
    return '?';
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    setbuf(stdout, NULL);
    [NSApplication sharedApplication];
    static const char *const names[] = {"plain", "leaves and returns", "takes it twice", "returns turned over", "takes it twice, moved"};
    for (int way = 0; way < 5; ++way) {
        NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 100, 100) styleMask:NSBorderlessWindowMask
                                                         backing:NSBackingStoreBuffered defer:NO];
        Refocusing *view = [[Refocusing alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        NSView *below = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)] autorelease];
        [window setContentView:view];
        [view addSubview:below];
        view->way = way;
        [window orderFront:nil];
        for (int k = 0; k < 2; ++k) {
            [view display];
            [view lockFocus];
            NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithFocusedViewRect:[view bounds]];
            [view unlockFocus];
            printf("%s: top left %c %c, low left %c, right %c\n", names[way], at(rep, 25, 10), at(rep, 25, 40), at(rep, 25, 75), at(rep, 75, 75));
            [rep release];
        }
        if (way == 4) printf("could draw %d\n", can_draw);
        [view release];
        [window close];
    }
    [pool release];
    return 0;
}
