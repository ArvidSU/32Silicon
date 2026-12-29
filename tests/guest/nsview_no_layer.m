// sdk: 10.6
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>

/* Unity 5's window view has a layer for Metal only and answers nil under OpenGL. It is asked once the window's frame has a layer, as in full screen. */

static CALayer *metal;
static int drawn;

@interface PlayerView : NSView
@end

@implementation PlayerView
- (CALayer *)makeBackingLayer
{
    return metal;
}
- (void)drawRect:(NSRect)rect
{
    ++drawn;
    [[NSColor redColor] set];
    NSRectFill(rect);
}
@end

static void show(const char *what, BOOL wants)
{
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(50, 50, 200, 100) styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:NO];
    PlayerView *view = [[PlayerView alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)];
    NSView *child = [[NSView alloc] initWithFrame:NSMakeRect(10, 10, 20, 20)];
    drawn = 0;
    [view addSubview:child];
    [window setContentView:view];
    [wants ? view : [view superview] setWantsLayer:YES];
    [window orderFront:nil];
    [window display];
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    if (wants) printf("%s: shown %d, its layer %d\n", what, [window isVisible], [view layer] == metal);
    else printf("%s: shown %d, drawn %d\n", what, [window isVisible], drawn > 0);
    [child release];
    [view release];
    [window close];
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    show("no layer", NO);
    metal = [[CALayer layer] retain];
    show("a layer", YES);
    [pool drain];
    return 0;
}
