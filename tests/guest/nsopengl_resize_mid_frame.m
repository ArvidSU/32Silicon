#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

/* the main thread resizes the view while another thread is between its first drawing and showing the frame */
static NSOpenGLContext *context;
static volatile int step;

static void await(int wanted)
{
    while (step < wanted) usleep(500);
}

static void show(const char *what, int x, int y)
{
    unsigned char p[4] = {0};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s at %d,%d: %d %d %d\n", what, x, y, p[0], p[1], p[2]);
}

static void *drawer(void *unused)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int k;
    [context makeCurrentContext];
    for (k = 0; k < 3; ++k) {
        glClearColor(1, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        show("begun", 10, 10);
        step = 2 * k + 1;
        await(2 * k + 2);
        show("after the main thread's resize", 10, 10);
        show("after the main thread's resize", 150, 90);
        [context flushBuffer];
        [context update];
        glViewport(0, 0, 300 + 100 * k, 200 + 100 * k);
        glClearColor(0, 1, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        show("next frame", 10, 10);
        show("next frame", 290 + 100 * k, 190 + 100 * k);
        [context flushBuffer];
    }
    [NSOpenGLContext clearCurrentContext];
    [pool drain];
    step = 100;
    return unused;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format;
    NSWindow *window;
    NSView *view;
    pthread_t thread;
    int k;
    [NSApplication sharedApplication];
    format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 600, 500) styleMask:NSTitledWindowMask
                                           backing:NSBackingStoreBuffered defer:NO];
    view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)];
    [[window contentView] addSubview:view];
    context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    [context setView:view];
    pthread_create(&thread, NULL, drawer, NULL);
    for (k = 0; k < 3; ++k) {
        await(2 * k + 1);
        [view setFrame:NSMakeRect(0, 0, 300 + 100 * k, 200 + 100 * k)];
        step = 2 * k + 2;
    }
    pthread_join(thread, NULL);
    [pool drain];
    return 0;
}
