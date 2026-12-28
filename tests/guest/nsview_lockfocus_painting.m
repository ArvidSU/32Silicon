#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

/* Programs paint a view between lockFocus and unlockFocus, outside drawRect:. The painting stays in the window until something is drawn there again. */

static NSWindow *window;

static void settle(void) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]]; }

/* What the window shows, read through its content view; x and y are in the window. */
static void seen(const char *what, float x, float y)
{
    settle();
    NSView *all = [window contentView];
    [all lockFocus];
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(x, y, 4, 4)];
    [all unlockFocus];
    NSColor *c = [[rep colorAtX:1 y:1] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    printf("%s: %s%s%s\n", what, [c redComponent] > .6 ? "red " : "", [c greenComponent] > .6 ? "green " : "",
           [c blueComponent] > .6 ? "blue" : "");
    [rep release];
}

static void fill(float r, float g, float b, NSRect where)
{
    CGContextRef c = (CGContextRef)[[NSGraphicsContext currentContext] graphicsPort];
    CGContextSetRGBFillColor(c, r, g, b, 1);
    CGContextFillRect(c, CGRectMake(where.origin.x, where.origin.y, where.size.width, where.size.height));
}

@interface Blue : NSView
@end
@implementation Blue
- (void)drawRect:(NSRect)r { fill(0, 0, 1, [self bounds]); }
- (NSArray *)subviews { return [super subviews]; }
@end

@interface Flipped : NSView
@end
@implementation Flipped
- (BOOL)isFlipped { return YES; }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 300, 200) styleMask:NSTitledWindowMask
                                           backing:NSBackingStoreBuffered defer:NO];
    [window setReleasedWhenClosed:NO];
    NSView *content = [[[Blue alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)] autorelease];
    [window setContentView:content];
    NSView *plain = [[[NSView alloc] initWithFrame:NSMakeRect(20, 20, 100, 100)] autorelease];
    NSView *flipped = [[[Flipped alloc] initWithFrame:NSMakeRect(150, 20, 100, 100)] autorelease];
    [content addSubview:plain];
    [content addSubview:flipped];
    [window makeKeyAndOrderFront:nil];
    [window display];
    seen("before painting", 30, 30);

    [plain lockFocus];
    printf("focus on the view %d, context %d, to the screen %d\n", [NSView focusView] == plain, [NSGraphicsContext currentContext] != nil,
           [[NSGraphicsContext currentContext] isDrawingToScreen]);
    fill(1, 0, 0, NSMakeRect(0, 0, 200, 50));
    [plain unlockFocus];
    printf("focus after %d\n", [NSView focusView] != nil);
    seen("painted, not flushed", 30, 30);
    seen("above the painting", 30, 90);
    seen("clipped to the view", 135, 30);

    [flipped lockFocus];
    fill(0, 1, 0, NSMakeRect(0, 0, 100, 30));
    [[NSGraphicsContext currentContext] flushGraphics];
    [flipped unlockFocus];
    seen("top of a flipped view", 160, 110);
    seen("bottom of a flipped view", 160, 30);

    if ([plain lockFocusIfCanDraw]) {
        fill(0, 1, 0, NSMakeRect(0, 0, 100, 50));
        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(10, 10, 4, 4)];
        NSColor *c = [[rep colorAtX:1 y:1] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
        printf("read back while painting: %s\n", [c greenComponent] > .6 && [c redComponent] < .4 ? "green" : "other");
        [rep release];
        [plain unlockFocus];
    }
    seen("painted again", 30, 30);

    [plain lockFocus];
    [flipped lockFocus];
    fill(1, 0, 0, NSMakeRect(0, 70, 100, 30));
    [flipped unlockFocus];
    fill(1, 0, 0, NSMakeRect(0, 60, 100, 40));
    [plain unlockFocus];
    seen("inner view", 160, 30);
    seen("outer view after it", 30, 90);

    [content setNeedsDisplayInRect:NSMakeRect(20, 20, 100, 45)];
    [window displayIfNeeded];
    seen("drawn again", 30, 30);
    seen("not drawn again", 30, 90);
    printf("subviews %d\n", (int)[[content subviews] count]);
    [flipped removeFromSuperview];
    seen("view taken away", 160, 30);
    [window orderOut:nil];
    [pool release];
    return 0;
}
