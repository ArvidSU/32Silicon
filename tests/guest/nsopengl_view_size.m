#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <OpenGL/gl.h>
#include <stdio.h>

static void probe(const char *label, NSOpenGLContext *context)
{
    [context makeCurrentContext];
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char inside[4] = {0}, outside[4] = {0};
    glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, inside);
    glReadPixels(500, 380, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, outside);
    printf("%s: inside green %d, beyond 480x360 green %d\n", label, inside[1] == 255, outside[1] == 255);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 200) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFADepthSize, 16, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLView *view = [[NSOpenGLView alloc] initWithFrame:NSMakeRect(0, 0, 320, 200) pixelFormat:format];
    [window setContentView:view];
    NSOpenGLContext *context = [view openGLContext];
    [window orderFront:nil];
    [view display];
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
    printf("context %s, view attached %d\n", context ? "yes" : "no", [context view] == view);
    probe("320x200", context);
    [window setContentSize:NSMakeSize(640, 480)];
    probe("640x480", [view openGLContext]);
    [view release];
    [window release];
    [format release];
    [pool release];
    return 0;
}
