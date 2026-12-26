#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <string.h>

static char said[400];

static const char *last;
static int drawing;

static void say(const char *what)
{
    if (strlen(said) + strlen(what) + 2 < sizeof(said)) strcat(strcat(said, " "), what);
}

@interface Canvas : NSOpenGLView
@end
@implementation Canvas
- (void)call:(const char *)name
{
    NSOpenGLContext *context = [self openGLContext];
    if (last == name) return;
    say(last = name);
    if ([NSOpenGLContext currentContext] != context) say("(not current)");
    if ([context view] != self) say("(no view)");
}
- (void)prepareOpenGL
{
    [super prepareOpenGL];
    [self call:"prepare"];
}
- (void)reshape
{
    [super reshape];
    [self call:"reshape"];
}
- (void)drawRect:(NSRect)rect
{
    if (drawing) [self call:"draw"];
}
@end

static void spin(double seconds)
{
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([end timeIntervalSinceNow] > 0)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
}

static NSOpenGLPixelFormat *format;
static NSWindow *windows[2];
static Canvas *view;

static void begin(const char *name)
{
    for (int k = 0; k < 2; ++k) {
        windows[k] = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 200) styleMask:NSTitledWindowMask
                                                   backing:NSBackingStoreBuffered defer:NO];
        [windows[k] setReleasedWhenClosed:NO];
    }
    view = [[Canvas alloc] initWithFrame:NSMakeRect(0, 0, 320, 200) pixelFormat:format];
    printf("%s\n", name);
    said[0] = 0;
    last = NULL;
}

static void after(const char *what)
{
    printf("  %s:%s\n", what, said[0] ? said : " nothing");
    said[0] = 0;
    last = NULL;
}

static void finish(void)
{
    spin(0.2);
    after("run loop");
    [NSOpenGLContext clearCurrentContext];
    [view removeFromSuperview];
    [view release];
    for (int k = 0; k < 2; ++k) {
        [windows[k] orderOut:nil];
        [windows[k] release];
    }
}

static NSOpenGLContext *context(void)
{
    return [[[NSOpenGLContext alloc] initWithFormat:format shareContext:nil] autorelease];
}

static const char *current(NSOpenGLContext *own)
{
    NSOpenGLContext *now = [NSOpenGLContext currentContext];
    return !now ? "none" : now == own ? "its own" : "another";
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    [NSApplication sharedApplication];
    format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];

    drawing = 1;
    begin("shown");
    [[windows[0] contentView] addSubview:view];
    after("added");
    [windows[0] orderFront:nil];
    finish();

    begin("resized while shown");
    [[windows[0] contentView] addSubview:view];
    [windows[0] orderFront:nil];
    spin(0.2);
    after("run loop");
    [view display];
    after("displayed");
    [view setFrameSize:NSMakeSize(160, 100)];
    after("resized");
    spin(0.2);
    after("run loop");
    [view setFrameOrigin:NSMakePoint(20, 20)];
    after("moved");
    spin(0.2);
    after("run loop");
    [windows[0] orderOut:nil];
    [windows[0] orderFront:nil];
    after("hidden and shown");
    finish();

    drawing = 0;
    begin("displayed while hidden");
    [[windows[0] contentView] addSubview:view];
    [view display];
    after("displayed");
    [view display];
    after("displayed again");
    [view setFrameSize:NSMakeSize(160, 100)];
    after("resized");
    [view display];
    after("displayed after that");
    finish();

    begin("made current first");
    [[windows[0] contentView] addSubview:view];
    [[view openGLContext] makeCurrentContext];
    after("made current");
    [view display];
    after("displayed");
    finish();

    begin("given a context");
    NSOpenGLContext *first = context(), *second = context();
    [view setOpenGLContext:first];
    after("first context");
    printf("  current: %s\n", current(first));
    [first setView:view];
    after("its view set");
    [[windows[0] contentView] addSubview:view];
    [view display];
    after("displayed");
    [view setOpenGLContext:second];
    after("second context");
    [second setView:view];
    after("its view set");
    printf("  current: %s\n", current(second));
    [view display];
    after("displayed again");
    [second clearDrawable];
    [second setView:view];
    after("view set again");
    [view display];
    after("displayed again");
    finish();

    begin("moved to another window");
    [[windows[0] contentView] addSubview:view];
    [view display];
    after("displayed");
    [view retain];
    [view removeFromSuperview];
    after("removed");
    [[windows[1] contentView] addSubview:view];
    [view release];
    after("added again");
    [view display];
    after("displayed again");
    finish();

    begin("another context's view");
    NSOpenGLContext *other = context();
    [[windows[0] contentView] addSubview:view];
    [other makeCurrentContext];
    [other setView:view];
    after("view set");
    printf("  current: %s\n", current(other));
    finish();

    [format release];
    [pool drain];
    return 0;
}
