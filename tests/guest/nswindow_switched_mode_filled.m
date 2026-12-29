// The pointer in a Cocoa window that fills the screen of the mode the program switched to: both have that mode's coordinates.
#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

extern CFDictionaryRef CGDisplayBestModeForParameters(CGDirectDisplayID display, size_t depth, size_t width, size_t height, boolean_t *exact);
extern CGError CGDisplaySwitchToMode(CGDirectDisplayID display, CFDictionaryRef mode);

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();
    CGCaptureAllDisplays();
    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 800, 600, NULL));
    NSWindow *window = [[NSWindow alloc] initWithContentRect:[[[NSScreen screens] objectAtIndex:0] frame]
                                                   styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    [window makeKeyAndOrderFront:nil];
    CGWarpMouseCursorPosition(CGPointMake(20, 50));
    NSPoint p = [NSEvent mouseLocation], base = [window convertScreenToBase:p], back = [window convertBaseToScreen:base];
    NSPoint outside = [window mouseLocationOutsideOfEventStream];
    printf("pointer %.0f,%.0f, in the window %.0f,%.0f or %.0f,%.0f, back %.0f,%.0f\n", p.x, p.y, base.x, base.y, outside.x, outside.y, back.x, back.y);
    NSRect r = [window convertRectFromScreen:NSMakeRect(p.x, p.y, 10, 5)], s = [window convertRectToScreen:r];
    printf("rectangle %.0f,%.0f %.0fx%.0f, back %.0f,%.0f %.0fx%.0f\n", r.origin.x, r.origin.y, r.size.width, r.size.height, s.origin.x,
           s.origin.y, s.size.width, s.size.height);
    CGReleaseAllDisplays();
    [window release];
    [pool release];
    return 0;
}
