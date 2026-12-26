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

/* a thread that shows frames with the context locked, as a display link does, while the main thread resizes the view */
static NSOpenGLContext *context;
static volatile int frames, done;

static void *drawer(void *unused)
{
    while (!done) {
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        CGLLockContext([context CGLContextObj]);
        [context makeCurrentContext];
        glClear(GL_COLOR_BUFFER_BIT);
        [context flushBuffer];
        CGLUnlockContext([context CGLContextObj]);
        [pool drain];
        ++frames;
    }
    [NSOpenGLContext clearCurrentContext];
    return unused;
}

static void *watch(void *unused)
{
    int last = -1, still = 0;
    while (still < 5) {
        sleep(1);
        still = frames == last ? still + 1 : 0;
        last = frames;
    }
    printf("the two threads wait for each other\n");
    fflush(stdout);
    _exit(1);
    return unused;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format;
    NSWindow *window;
    NSView *view;
    pthread_t thread, watcher;
    int k, before;
    [NSApplication sharedApplication];
    format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 200) styleMask:NSTitledWindowMask
                                           backing:NSBackingStoreBuffered defer:NO];
    view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 200)];
    [[window contentView] addSubview:view];
    context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    [context setView:view];
    pthread_create(&watcher, NULL, watch, NULL);
    pthread_create(&thread, NULL, drawer, NULL);
    while (frames < 5) usleep(1000);
    before = frames;
    for (k = 0; k < 400; ++k) {
        [view setFrame:NSMakeRect(0, 0, 200 + k % 100, 100 + k % 90)];
        [context update];
        usleep(500);
    }
    while (frames < before + 20) usleep(1000);
    done = 1;
    pthread_join(thread, NULL);
    printf("400 new sizes while another thread drew\n");
    [pool drain];
    return 0;
}
