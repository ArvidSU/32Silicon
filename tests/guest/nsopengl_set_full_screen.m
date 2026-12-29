// sdk: 10.6
#import <AppKit/AppKit.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>

static void tell(const char *when, NSOpenGLContext *context)
{
    GLint has = -1, port[4] = {-1, -1, -1, -1};
    CGLGetParameter([context CGLContextObj], kCGLCPHasDrawable, &has);
    if ([NSOpenGLContext currentContext] == context) glGetIntegerv(GL_VIEWPORT, port);
    printf("%s: drawable %d, view %d, viewport %dx%d\n", when, has, [context view] != nil, port[2], port[3]);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();

    NSOpenGLPixelFormatAttribute windowed[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, NSOpenGLPFADepthSize, 16, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:windowed];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 640, 400) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    NSOpenGLView *view = [[NSOpenGLView alloc] initWithFrame:NSMakeRect(0, 0, 640, 400) pixelFormat:format];
    [format release];
    [window setContentView:view];

    CGCaptureAllDisplays();
    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 800, 600, NULL));
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFAFullScreen, NSOpenGLPFAScreenMask,
                                                 CGDisplayIDToOpenGLDisplayMask(display), NSOpenGLPFAColorSize, 24,
                                                 NSOpenGLPFADepthSize, 16, NSOpenGLPFADoubleBuffer, NSOpenGLPFAAccelerated, 0};
    format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLContext *full = [[NSOpenGLContext alloc] initWithFormat:format shareContext:[view openGLContext]];
    [format release];
    tell("new", full);
    [full setFullScreen];
    tell("full screen", full);
    [full makeCurrentContext];
    tell("current", full);
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char pixel[4] = {0};
    glReadPixels(799, 599, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf("corner %d %d %d, error %d\n", pixel[0], pixel[1], pixel[2], (int)glGetError());
    [full flushBuffer];
    [NSOpenGLContext clearCurrentContext];
    [full clearDrawable];
    tell("cleared", full);
    [full setFullScreen];
    tell("full screen again", full);
    CGDisplayRelease(display);
    [full setView:view];
    tell("in a view", full);
    [full clearDrawable];
    [full release];

    NSOpenGLContext *own = [view openGLContext];
    [own setView:view];
    CGDisplayCapture(display);
    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 1024, 768, NULL));
    [own setFullScreen];
    [[view openGLContext] makeCurrentContext];
    tell("the view's context", own);
    [window orderFront:nil];
    [view display];
    tell("the view displayed", own);
    CGDisplayRelease(display);
    [own clearDrawable];
    [own setView:view];
    [own makeCurrentContext];
    tell("back in the view", own);
    [view release];
    [window close];
    [pool release];
    return 0;
}
