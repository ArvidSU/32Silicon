// sdk: 10.6
// A window's content view taken out of the window's frame view and put back below the title bar's buttons, as Firefox does with
// every window it opens.
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static int drawn;

@interface Painter : NSView
@end
@implementation Painter
- (void)drawRect:(NSRect)r
{
    ++drawn;
}
@end

@interface MovingWindow : NSWindow
@end
@implementation MovingWindow
- (void)setContentView:(NSView *)view
{
    [super setContentView:view];
    NSView *frame = [view superview];
    [view removeFromSuperview];
    [frame addSubview:view positioned:NSWindowBelow relativeTo:nil];
}
@end

static NSUInteger style = NSTitledWindowMask | NSClosableWindowMask;

static NSWindow *window(Class c)
{
    return [[c alloc] initWithContentRect:NSMakeRect(100, 100, 200, 100)
                                styleMask:style
                                  backing:NSBackingStoreBuffered
                                    defer:NO];
}

static void show(const char *what, NSWindow *w, NSView *v)
{
    NSView *now = [w contentView];
    printf("  %s: content view %s, in a view %s, in the window %s, %g x %g\n", what, now == v ? "the same" : now ? "another" : "none",
           [v superview] ? "yes" : "no", [v window] == w ? "yes" : "no", [v frame].size.width, [v frame].size.height);
}

static void put_back(int how)
{
    static const char *const ways[] = {"below everything", "on top", "left out", "below its own window's content"};
    NSWindow *w = window([NSWindow class]);
    NSView *v = [[w contentView] retain], *frame = [v superview];
    printf("%s\n", ways[how]);
    show("new", w, v);
    [v removeFromSuperview];
    show("taken out", w, v);
    if (how == 0) [frame addSubview:v positioned:NSWindowBelow relativeTo:nil];
    if (how == 1) [frame addSubview:v];
    if (how == 3) {
        NSView *box = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 80, 60)] autorelease];
        [frame addSubview:box];
        [box addSubview:v];
    }
    show("put back", w, v);
    [w setFrame:[w frameRectForContentRect:NSMakeRect(100, 100, 300, 200)] display:NO];
    show("larger window", w, v);
    [w setContentSize:NSMakeSize(120, 90)];
    show("smaller content", w, v);
    NSView *next = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)] autorelease];
    [w setContentView:next];
    show("replaced", w, v);
    show("the next one", w, next);
    [w setContentView:nil];
    printf("  no content: %s\n", [w contentView] ? "a view" : "none");
    [v release];
    [w release];
}

static void other_window(void)
{
    printf("moved to another window\n");
    NSWindow *a = window([NSWindow class]), *b = window([NSWindow class]);
    NSView *v = [[a contentView] retain];
    [[b contentView] addSubview:v];
    show("first window", a, v);
    show("second window", b, v);
    [v removeFromSuperview];
    show("first window", a, v);
    [b setContentView:v];
    show("first window", a, v);
    show("second window", b, v);
    [v release];
    [a release];
    [b release];
}

static void subclass(void)
{
    printf("a window that moves it itself\n");
    NSWindow *w = window([MovingWindow class]);
    NSView *v = [w contentView];
    printf("  content view: %s\n", v ? "yes" : "none");
    Painter *p = [[[Painter alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)] autorelease];
    [v addSubview:p];
    printf("  view added in the window: %s\n", [p window] == w ? "yes" : "no");
    NSBitmapImageRep *picture = [v bitmapImageRepForCachingDisplayInRect:[v bounds]];
    [v cacheDisplayInRect:[v bounds] toBitmapImageRep:picture];
    printf("  drawn: %s\n", drawn ? "yes" : "no");
    [w setFrame:[w frameRectForContentRect:NSMakeRect(100, 100, 300, 200)] display:YES];
    printf("  %g x %g\n", [v frame].size.width, [v frame].size.height);
    [w release];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    for (int k = 0; k < 4; ++k) put_back(k);
    style = NSBorderlessWindowMask;
    printf("without a title bar\n");
    for (int k = 0; k < 4; ++k) put_back(k);
    style = NSTitledWindowMask | NSClosableWindowMask;
    other_window();
    subclass();
    [pool drain];
    return 0;
}
