// sdk: 10.6
// A content view made as large as its window, title bar included, as Firefox does to put its tabs there: the view shows and
// takes the mouse, and the title bar's buttons stay above it.
#import <Cocoa/Cocoa.h>
#include <stdio.h>

@interface Painter : NSView
@end
@implementation Painter
- (void)drawRect:(NSRect)r
{
    [[NSColor colorWithDeviceRed:1 green:0 blue:0 alpha:1] set];
    NSRectFill(r);
}
@end

static const char *at(NSWindow *w, NSView *view, CGFloat x, CGFloat down)
{
    NSView *frame = [[w standardWindowButton:NSWindowCloseButton] superview];
    while ([frame superview]) frame = [frame superview];
    NSView *hit = [frame hitTest:NSMakePoint(x, [frame bounds].size.height - down)];
    return hit == view ? "the view" : hit == [w standardWindowButton:NSWindowCloseButton] ? "the close button" : "the window";
}

static int red(NSWindow *w, CGFloat x, CGFloat down)
{
    NSView *frame = [[w standardWindowButton:NSWindowCloseButton] superview];
    while ([frame superview]) frame = [frame superview];
    NSBitmapImageRep *map = [frame bitmapImageRepForCachingDisplayInRect:[frame bounds]];
    [frame cacheDisplayInRect:[frame bounds] toBitmapImageRep:map];
    CGFloat scale = [map pixelsWide] / [frame bounds].size.width;
    NSColor *c = [[map colorAtX:(NSInteger)(x * scale) y:(NSInteger)(down * scale)] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    return [c redComponent] > 0.8 && [c greenComponent] < 0.4 && [c blueComponent] < 0.4;
}

static void look(const char *what, NSWindow *w, NSView *view)
{
    NSRect close = [[w standardWindowButton:NSWindowCloseButton] bounds];
    close = [[w standardWindowButton:NSWindowCloseButton] convertRect:close toView:nil];
    printf("%s: the title bar shows %s, a click there goes to %s, on the button to %s, below to %s\n", what,
           red(w, 300, 11) ? "the view" : "itself", at(w, view, 300, 11),
           at(w, view, NSMidX(close), [w frame].size.height - NSMidY(close)), at(w, view, 300, 80));
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 600, 300)
                                              styleMask:NSTitledWindowMask | NSClosableWindowMask | NSResizableWindowMask
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [w setTitle:@"A title"];
    NSRect usual = [[w contentView] frame];
    NSView *view = [[[Painter alloc] initWithFrame:usual] autorelease];
    [w setContentView:view];
    NSView *frame = [view superview];
    look("as usual", w, view);
    [view retain];
    [view removeFromSuperview];
    [frame addSubview:view positioned:NSWindowBelow relativeTo:nil];
    [view release];
    look("moved below", w, view);
    [view setFrame:[frame bounds]];
    look("covering", w, view);
    [w setFrame:NSMakeRect(100, 100, 700, 400) display:NO];
    [view setFrame:[frame bounds]];
    look("larger window", w, view);
    [w setTitle:@"Another title"];
    look("renamed", w, view);
    [view setFrame:NSMakeRect(0, 0, 700, 400 - ([frame bounds].size.height - usual.size.height > 60 ? 22 : 22))];
    look("below the title bar again", w, view);
    [pool drain];
    return 0;
}
