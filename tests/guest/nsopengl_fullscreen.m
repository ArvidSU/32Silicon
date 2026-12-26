// sdk: 10.6
#import <AppKit/AppKit.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>

static int has_drawable(NSOpenGLContext *context)
{
    GLint value = -1;
    CGLGetParameter([context CGLContextObj], kCGLCPHasDrawable, &value);
    return value;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();
    CFDictionaryRef desktop = CGDisplayCurrentMode(display);
    boolean_t exact = 0;
    CFDictionaryRef mode = CGDisplayBestModeForParameters(display, 32, 1280, 1024, &exact);
    CGCaptureAllDisplays();
    CGDisplaySwitchToMode(display, mode);
    printf("mode %dx%d\n", (int)CGDisplayPixelsWide(display), (int)CGDisplayPixelsHigh(display));

    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFAFullScreen, NSOpenGLPFAScreenMask,
                                                 CGDisplayIDToOpenGLDisplayMask(display), NSOpenGLPFAColorSize, 32,
                                                 NSOpenGLPFADoubleBuffer, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLContext *full = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    [format release];
    printf("full screen context: drawable %d\n", has_drawable(full));
    CGLError error = CGLSetFullScreen([full CGLContextObj]);
    printf("set full screen: error %d, drawable %d\n", (int)error, has_drawable(full));
    [full makeCurrentContext];
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    [full flushBuffer];
    [NSOpenGLContext clearCurrentContext];
    [full clearDrawable];
    printf("clear drawable: drawable %d\n", has_drawable(full));
    error = CGLSetFullScreen([full CGLContextObj]);
    printf("full screen again: error %d, drawable %d\n", (int)error, has_drawable(full));
    CGLClearDrawable([full CGLContextObj]);
    printf("cgl clear drawable: drawable %d\n", has_drawable(full));
    [full release];
    printf("full screen of no context: error %d\n", (int)CGLSetFullScreen(NULL));
    CGDisplaySwitchToMode(display, desktop);
    CGReleaseAllDisplays();

    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 640, 480) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 640, 480)];
    [[window contentView] addSubview:view];
    [window orderFront:nil];
    NSOpenGLPixelFormatAttribute windowed[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 32, 0};
    format = [[NSOpenGLPixelFormat alloc] initWithAttributes:windowed];
    NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    [format release];
    [context setView:view];
    [context makeCurrentContext];
    printf("window view: drawable %d\n", has_drawable(context));
    [NSOpenGLContext clearCurrentContext];
    [context clearDrawable];
    printf("window cleared: drawable %d\n", has_drawable(context));
    [context release];
    [view release];
    [window close];
    [pool release];
    return 0;
}
