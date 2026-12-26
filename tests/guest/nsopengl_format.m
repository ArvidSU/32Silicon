#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

static void try_format(const char *label, NSOpenGLPixelFormatAttribute *attributes)
{
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLContext *context = format ? [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil] : nil;
    printf("%s: format %s, context %s\n", label, format ? "yes" : "no", context ? "yes" : "no");
    if (context) {
        CGLContextObj legacy = *(CGLContextObj *)((char *)context + 8);
        printf("  legacy cgl ivar %s, current %d\n", legacy ? "set" : "empty", (int)CGLSetCurrentContext(legacy));
        CGLSetCurrentContext(NULL);
    }
    [context release];
    [format release];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSOpenGLPixelFormatAttribute windowed[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFADepthSize, 16, 0};
    try_format("windowed", windowed);
    NSOpenGLPixelFormatAttribute fullscreen[] = {NSOpenGLPFAFullScreen, NSOpenGLPFAScreenMask, 1, NSOpenGLPFAColorSize, 32,
                                                 NSOpenGLPFADepthSize, 16, NSOpenGLPFADoubleBuffer, 0};
    try_format("fullscreen", fullscreen);
    NSOpenGLPixelFormatAttribute zero_value[] = {NSOpenGLPFAColorSize, 32, NSOpenGLPFAStencilSize, 0,
                                                 NSOpenGLPFADoubleBuffer, 0};
    try_format("zero value", zero_value);
    CGDirectDisplayID display = CGMainDisplayID();
    boolean_t exact = 0;
    CFDictionaryRef mode = CGDisplayBestModeForParameters(display, 32, 640, 480, &exact);
    CGDisplayCapture(display);
    CGDisplaySwitchToMode(display, mode);
    NSOpenGLPixelFormatAttribute captured[] = {NSOpenGLPFAFullScreen, NSOpenGLPFAColorSize, 32, NSOpenGLPFADepthSize, 16,
                                               NSOpenGLPFADoubleBuffer, NSOpenGLPFAScreenMask,
                                               CGDisplayIDToOpenGLDisplayMask(display), 0};
    try_format("captured display", captured);
    CGDisplayRelease(display);
    [pool release];
    return 0;
}
