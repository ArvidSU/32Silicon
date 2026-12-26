// sdk: 10.6
#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>

typedef void *AGLPixelFormat;
typedef void *AGLContext;

extern void *GetWindowPort(void *window);
extern void *GetWindowFromPort(void *port);
extern AGLPixelFormat aglChoosePixelFormat(const void *devices, GLint count, const GLint *attributes);
extern AGLContext aglCreateContext(AGLPixelFormat format, AGLContext share);
extern GLboolean aglDestroyContext(AGLContext context);
extern GLboolean aglSetCurrentContext(AGLContext context);
extern GLboolean aglSetDrawable(AGLContext context, void *port);
extern void *aglGetDrawable(AGLContext context);
extern GLboolean aglUpdateContext(AGLContext context);
extern void aglSwapBuffers(AGLContext context);
extern GLenum aglGetError(void);

enum { AGL_RGBA = 4, AGL_DOUBLEBUFFER = 5, AGL_DEPTH_SIZE = 12 };

static NSWindow *make_window(CGFloat width, CGFloat height)
{
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, width, height)
                                                   styleMask:NSTitledWindowMask | NSClosableWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    [window setReleasedWhenClosed:NO];
    return window;
}

static void show_viewport(const char *label)
{
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    printf("%s viewport %d %d %d %d\n", label, viewport[0], viewport[1], viewport[2], viewport[3]);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *first = make_window(320, 200), *second = make_window(160, 100);
    void *ref = [first windowRef];
    printf("window ref %d same %d other differs %d\n", ref != NULL, [first windowRef] == ref, [second windowRef] != ref);
    void *port = GetWindowPort(ref);
    printf("port %d window from port %d\n", port != NULL, GetWindowFromPort(port) == ref);
    printf("unknown port %d\n", GetWindowFromPort(ref) == NULL);

    GLint attributes[] = {AGL_RGBA, AGL_DOUBLEBUFFER, AGL_DEPTH_SIZE, 16, 0};
    AGLPixelFormat format = aglChoosePixelFormat(NULL, 0, attributes);
    AGLContext context = aglCreateContext(format, NULL);
    printf("drawable %d error %d same %d\n", aglSetDrawable(context, port), aglGetError(), aglGetDrawable(context) == port);
    aglSetCurrentContext(context);
    show_viewport("first");
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char pixel[4] = {0};
    glReadPixels(319, 199, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf("corner %02x%02x%02x%02x\n", pixel[0], pixel[1], pixel[2], pixel[3]);
    aglSwapBuffers(context);

    [first setContentSize:NSMakeSize(400, 300)];
    AGLContext resized = aglCreateContext(format, context);
    printf("resized drawable %d update %d\n", aglSetDrawable(resized, port), aglUpdateContext(resized));
    aglSetCurrentContext(resized);
    show_viewport("resized");

    printf("detach %d\n", aglSetDrawable(resized, NULL));
    aglSetCurrentContext(NULL);
    aglDestroyContext(resized);
    aglDestroyContext(context);
    [first release];
    [second release];
    [pool release];
    return 0;
}
