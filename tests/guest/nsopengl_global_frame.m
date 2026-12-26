#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface Watcher : NSObject {
@public
    int frames, globals;
}
@end
@implementation Watcher
- (void)frame:(NSNotification *)note { ++frames; }
- (void)global:(NSNotification *)note { ++globals; }
@end

static Watcher *watcher;
static NSView *view;

static void step(const char *what)
{
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    printf("  %s: frame %d global %d size %gx%g\n", what, watcher->frames != 0, watcher->globals != 0, [view frame].size.width, [view frame].size.height);
    watcher->frames = watcher->globals = 0;
}

static void watch(NSView *new_view)
{
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center removeObserver:watcher];
    view = new_view;
    [view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [center addObserver:watcher selector:@selector(frame:) name:NSViewFrameDidChangeNotification object:view];
    [center addObserver:watcher selector:@selector(global:) name:NSViewGlobalFrameDidChangeNotification object:view];
}

static void moves(NSWindow *window, NSView *parent)
{
    step("nothing");
    [view setFrame:NSMakeRect(10, 10, 200, 100)];
    step("size and place");
    [view setFrameOrigin:NSMakePoint(20, 20)];
    step("place");
    [view setFrameOrigin:NSMakePoint(20, 20)];
    step("the same place");
    [window setContentSize:NSMakeSize(400, 300)];
    step("window size");
    [window setFrameOrigin:NSMakePoint(150, 150)];
    step("window place");
    [parent setFrameOrigin:NSMakePoint(5, 5)];
    step("parent place");
    [parent setFrameOrigin:NSMakePoint(0, 0)];
    step("parent place back");
    [window setContentSize:NSMakeSize(320, 200)];
    step("window size back");
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 200) styleMask:NSTitledWindowMask | NSResizableWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    NSView *parent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 200)];
    NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];

    [parent setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [[window contentView] addSubview:parent];
    watcher = [[Watcher alloc] init];

    printf("a plain view\n");
    watch([[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 200)] autorelease]);
    [parent addSubview:view];
    moves(window, parent);

    printf("with an OpenGL context\n");
    [view setFrame:NSMakeRect(0, 0, 320, 200)];
    [context setView:view];
    [context makeCurrentContext];
    [context flushBuffer];
    step("attached");
    moves(window, parent);
    [context clearDrawable];
    step("detached");
    [view setFrame:NSMakeRect(0, 0, 100, 100)];
    step("size without the context");
    [view removeFromSuperview];

    [pool drain];
    return 0;
}
