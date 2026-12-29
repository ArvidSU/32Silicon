// The pointer in a Cocoa window's coordinates while the program has switched the display's mode, as a game's own full screen window asks for it.
#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>

extern CFDictionaryRef CGDisplayCurrentMode(CGDirectDisplayID display);
extern CFDictionaryRef CGDisplayBestModeForParameters(CGDirectDisplayID display, size_t depth, size_t width, size_t height, boolean_t *exact);
extern CGError CGDisplaySwitchToMode(CGDirectDisplayID display, CFDictionaryRef mode);

static NSWindow *window;

static void show(const char *what)
{
    NSPoint p = [NSEvent mouseLocation], base = [window convertScreenToBase:p], back = [window convertBaseToScreen:base];
    printf("%s: in the window %.0f,%.0f, there and back %s\n", what, base.x, base.y,
           fabs(back.x - p.x) < 0.01 && fabs(back.y - p.y) < 0.01 ? "same" : "moved");
    NSRect r = [window convertRectFromScreen:NSMakeRect(p.x, p.y, 10, 5)], s = [window convertRectToScreen:r];
    printf("  rectangle %.0f,%.0f %.0fx%.0f, there and back %.0f by %.0f\n", r.origin.x, r.origin.y, r.size.width, r.size.height,
           s.size.width, s.size.height);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();
    CFDictionaryRef desktop = CGDisplayCurrentMode(display);
    NSRect screen = [[[NSScreen screens] objectAtIndex:0] frame];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, NSMaxY(screen) - 600, 800, 600) styleMask:NSWindowStyleMaskBorderless
                                           backing:NSBackingStoreBuffered defer:NO];
    CGWarpMouseCursorPosition(CGPointMake(368, 120));
    show("desktop");

    // 800 by 600 is shown 2.4 times as large, from 320 points in: 20,50 lies where 368,120 did.
    CGCaptureAllDisplays();
    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 800, 600, NULL));
    CGWarpMouseCursorPosition(CGPointMake(20, 50));
    show("switched");

    CGDisplaySwitchToMode(display, desktop);
    CGReleaseAllDisplays();
    CGWarpMouseCursorPosition(CGPointMake(368, 120));
    show("desktop again");
    [window release];
    [pool release];
    return 0;
}
