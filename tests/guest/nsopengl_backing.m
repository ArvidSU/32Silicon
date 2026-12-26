// A program of 10.6 gets one pixel a point in its OpenGL views, and convertRectToBacking: agrees unless the program
// asks for the screen's own resolution.
#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAAccelerated, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(-3000, -3000, 200, 200) styleMask:0
                                                     backing:NSBackingStoreBuffered defer:NO];
    [window setAlphaValue:0];
    NSOpenGLView *view = [[NSOpenGLView alloc] initWithFrame:NSMakeRect(0, 0, 200, 200) pixelFormat:format];
    [[window contentView] addSubview:view];
    NSOpenGLView *best = [[NSOpenGLView alloc] initWithFrame:NSMakeRect(0, 0, 200, 200) pixelFormat:format];
    [best setWantsBestResolutionOpenGLSurface:YES];
    [[window contentView] addSubview:best];
    [window orderBack:nil];
    [view setNeedsDisplay:YES];
    [best setNeedsDisplay:YES];
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
    NSRect backing = [view convertRectToBacking:[view bounds]];
    printf("backing %g x %g\n", backing.size.width, backing.size.height);
    printf("best resolution is the window's: %d\n",
           [best convertRectToBacking:[best bounds]].size.width == 200 * [window backingScaleFactor]);
    [window orderOut:nil];
    [best release];
    [view release];
    [format release];
    [pool drain];
    return 0;
}
