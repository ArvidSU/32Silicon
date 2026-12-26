#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <OpenGL/gl.h>
#include <stdio.h>

static unsigned pixel_at(int x, int y)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 400, 300)
                                                   styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:NO];
    NSView *view = [[NSView alloc] initWithFrame:NSZeroRect];
    [[window contentView] addSubview:view];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    CGLContextObj cgl = [context CGLContextObj];
    GLint size[2] = {1000, 700};
    CGLSetParameter(cgl, kCGLCPSurfaceBackingSize, size);
    CGLEnable(cgl, kCGLCESurfaceBackingSize);
    [window orderFront:nil];
    [context setView:view];
    [context makeCurrentContext];
    [context update];
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    printf("inside 640x480 %08x\n", pixel_at(10, 10));
    printf("beyond 640x480 %08x\n", pixel_at(900, 650));
    GLint got[2] = {0, 0};
    CGLGetParameter(cgl, kCGLCPSurfaceBackingSize, got);
    printf("backing %d x %d\n", got[0], got[1]);
    [NSOpenGLContext clearCurrentContext];
    [pool release];
    return 0;
}
