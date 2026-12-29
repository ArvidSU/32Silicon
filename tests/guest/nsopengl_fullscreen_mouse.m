// sdk: 10.6
// A full screen OpenGL context has no window: its mouse events come without one, at a point of the display mode the
// program has switched to.
#import <AppKit/AppKit.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>
#include "real_mouse.h"

static void follow(const char *label)
{
    static const RealMouse steps[] = {{kCGEventMouseMoved, 100, 150}, {kCGEventLeftMouseDown, 100, 150},
                                      {kCGEventLeftMouseDragged, 700, 590}, {kCGEventLeftMouseUp, 700, 590},
                                      {kCGEventOtherMouseDown, 300, 200}, {kCGEventOtherMouseUp, 300, 200}};
    printf("%s\n", label);
    real_mouse(6, steps);
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:5];
    for (int seen = 0; seen < 6;) {
        NSEvent *e = [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:end inMode:NSDefaultRunLoopMode dequeue:YES];
        if (!e) break;
        int type = [e type];
        if (type == NSLeftMouseDown || type == NSLeftMouseUp || type == NSMouseMoved || type == NSLeftMouseDragged || type == NSOtherMouseDown ||
            type == NSOtherMouseUp) {
            NSPoint p = [e locationInWindow], q = [NSEvent mouseLocation];
            printf("type %d window %d at %.0f %.0f", type, [e window] != nil, p.x, p.y);
            if (type == NSLeftMouseUp) printf(", the mouse at %.0f %.0f", q.x, q.y);
            printf("\n");
            ++seen;
        }
        [NSApp sendEvent:e];
    }
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp finishLaunching];
    CGDirectDisplayID display = CGMainDisplayID();
    CGDisplayCapture(display);
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFAFullScreen, NSOpenGLPFAScreenMask, CGDisplayIDToOpenGLDisplayMask(display),
                                                 NSOpenGLPFAColorSize, 32, NSOpenGLPFADoubleBuffer, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    static const int sizes[][2] = {{800, 600}, {1024, 768}};
    for (int k = 0; k < 2; ++k) {
        CFDictionaryRef mode = CGDisplayBestModeForParameters(display, 32, sizes[k][0], sizes[k][1], NULL);
        CGDisplaySwitchToMode(display, mode);
        printf("mode %dx%d\n", (int)CGDisplayPixelsWide(display), (int)CGDisplayPixelsHigh(display));
        NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
        [context setFullScreen];
        [context makeCurrentContext];
        glClear(GL_COLOR_BUFFER_BIT);
        [context flushBuffer];
        follow("full screen");
        [NSOpenGLContext clearCurrentContext];
        [context clearDrawable];
        [context release];
    }
    CGReleaseAllDisplays();
    [pool release];
    return 0;
}
