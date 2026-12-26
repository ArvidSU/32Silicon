#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <OpenGL/gl.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/time.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int stage;
static NSOpenGLContext *context;
static NSView *view;
static void (*job)(void);

static void reached(int n)
{
    pthread_mutex_lock(&lock);
    stage = n;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

static void *worker(void *unused)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    job();
    [NSOpenGLContext clearCurrentContext];
    [pool drain];
    reached(1);
    return unused;
}

static int run(const char *name, void (*work)(void))
{
    pthread_t thread;
    struct timeval now;
    int error = 0;
    stage = 0;
    job = work;
    gettimeofday(&now, NULL);
    struct timespec until = {now.tv_sec + 10, 0};
    pthread_create(&thread, NULL, worker, NULL);
    pthread_mutex_lock(&lock);
    while (!stage && !error) error = pthread_cond_timedwait(&changed, &lock, &until);
    pthread_mutex_unlock(&lock);
    printf("%s: %s\n", name, error ? "waits for the main thread" : "done while the main thread waits");
    fflush(stdout);
    if (error) _exit(1);
    pthread_join(thread, NULL);
    return 0;
}

static void draw(float red)
{
    GLint box[4] = {0};
    unsigned char pixel[4] = {0};
    [context makeCurrentContext];
    glGetIntegerv(GL_VIEWPORT, box);
    glClearColor(red, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf("  viewport %dx%d red %d view %s error %x\n", box[2], box[3], pixel[0], [context view] == view ? "ours" : "other", glGetError());
    [context flushBuffer];
}

static void attach(void)
{
    [context setView:view];
    draw(1);
}

static void refresh(void)
{
    [context update];
    draw(0);
}

static void detach(void)
{
    [context clearDrawable];
    printf("  view %s\n", [context view] ? "still there" : "gone");
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 200) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 200)];
    [[window contentView] addSubview:view];
    context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    run("attach", attach);
    run("update", refresh);
    run("detach", detach);
    run("attach again", attach);
    [context clearDrawable];
    printf("detached by the main thread before it looked: view %s\n", [context view] ? "still there" : "gone");
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
    run("attach a third time", attach);
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
    run("update after the run loop", refresh);
    run("detach after the run loop", detach);
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
    [context release];
    [view removeFromSuperview];
    [view release];
    [window release];
    [format release];
    [pool drain];
    return 0;
}
