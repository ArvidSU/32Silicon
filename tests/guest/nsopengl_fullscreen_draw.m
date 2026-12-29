// sdk: 10.6
// Drawing into a context after setFullScreen, and into the program's memory after setOffScreen:, as Cocoa programs did
// before full screen windows.
#import <AppKit/AppKit.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>

static void state(const char *label, NSOpenGLContext *context)
{
    GLint drawable = -1, viewport[4] = {-1, -1, -1, -1};
    CGLGetParameter([context CGLContextObj], kCGLCPHasDrawable, &drawable);
    glGetIntegerv(GL_VIEWPORT, viewport);
    printf("%s: drawable %d view %d viewport %d %d %d %d complete %d error %x\n", label, drawable, [context view] != nil, viewport[0], viewport[1],
           viewport[2], viewport[3], glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT, glGetError());
}

static void corners(const char *label, int width, int height)
{
    int at[][2] = {{0, 0}, {width - 1, 0}, {0, height - 1}, {width - 1, height - 1}};
    printf("%s:", label);
    for (int k = 0; k < 4; ++k) {
        unsigned char p[4] = {0};
        glReadPixels(at[k][0], at[k][1], 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        printf(" %02x%02x%02x", p[0], p[1], p[2]);
    }
    printf(" error %x\n", glGetError());
}

static void quad(void)
{
    glClearColor(0, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glColor3f(1, 0, 0);
    glBegin(GL_QUADS);
    glVertex2f(0, 0);
    glVertex2f(1, 0);
    glVertex2f(1, 1);
    glVertex2f(0, 1);
    glEnd();
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();
    CFDictionaryRef mode = CGDisplayBestModeForParameters(display, 32, 800, 600, NULL);
    CGDisplayCapture(display);
    CGDisplaySwitchToMode(display, mode);
    NSOpenGLPixelFormatAttribute full[] = {NSOpenGLPFAFullScreen, NSOpenGLPFAScreenMask, CGDisplayIDToOpenGLDisplayMask(display),
                                           NSOpenGLPFAColorSize, 32, NSOpenGLPFADoubleBuffer, 0};
    NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:[[NSOpenGLPixelFormat alloc] initWithAttributes:full] shareContext:nil];
    [context setFullScreen];
    [context makeCurrentContext];
    state("full screen", context);
    quad();
    corners("drawn", 800, 600);
    [context flushBuffer];
    [context clearDrawable];
    GLint drawable = -1;
    CGLGetParameter([context CGLContextObj], kCGLCPHasDrawable, &drawable);
    printf("cleared: drawable %d\n", drawable);
    [NSOpenGLContext clearCurrentContext];
    CGReleaseAllDisplays();

    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 240) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    [window orderFront:nil];
    [context setView:[window contentView]];
    [context makeCurrentContext];
    glViewport(0, 0, 320, 240);
    state("in a window again", context);
    quad();
    corners("drawn", 320, 240);
    [NSOpenGLContext clearCurrentContext];
    [context clearDrawable];

    static unsigned memory[64 * 32];
    NSOpenGLPixelFormatAttribute off[] = {NSOpenGLPFAOffScreen, NSOpenGLPFAColorSize, 32, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:off];
    printf("off screen format %d\n", format != nil);
    NSOpenGLContext *drawn = format ? [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil] : nil;
    if (drawn) {
        [drawn setOffScreen:memory width:64 height:32 rowbytes:256];
        [drawn makeCurrentContext];
        state("off screen", drawn);
        quad();
        glFinish();
        printf("memory: %08x %08x %08x %08x\n", memory[0], memory[63], memory[31 * 64], memory[31 * 64 + 63]);
    }
    [pool release];
    return 0;
}
