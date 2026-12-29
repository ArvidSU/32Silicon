// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

static void tell(const char *when, NSView *view)
{
    NSSize size = [view bounds].size, screen = [[NSScreen mainScreen] frame].size;
    CGDirectDisplayID display = CGMainDisplayID();
    int desktop = CGDisplayPixelsWide(display) > 1000;
    printf("%s: full screen %d, view %.0fx%.0f", when, [view isInFullScreenMode], size.width, size.height);
    if (desktop) printf(", desktop\n");
    else printf(", display %dx%d, screen %.0fx%.0f\n", (int)CGDisplayPixelsWide(display), (int)CGDisplayPixelsHigh(display),
                screen.width, screen.height);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 640, 400) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(20, 10, 320, 240)];
    [[window contentView] addSubview:view];
    tell("windowed", view);
    CFDictionaryRef mode = CGDisplayBestModeForParameters(CGMainDisplayID(), 32, 800, 600, NULL);
    NSMutableDictionary *options = [NSMutableDictionary dictionary];
    [options setObject:(id)mode forKey:NSFullScreenModeSetting];
    [options setObject:[NSNumber numberWithBool:NO] forKey:NSFullScreenModeAllScreens];
    printf("entered %d\n", [view enterFullScreenMode:[NSScreen mainScreen] withOptions:options]);
    tell("full screen", view);
    [view enterFullScreenMode:[NSScreen mainScreen] withOptions:options];
    printf("options kept %d\n", [options objectForKey:NSFullScreenModeSetting] == (id)mode);
    [view exitFullScreenModeWithOptions:nil];
    tell("back", view);
    NSRect frame = [view frame];
    printf("at %.0f,%.0f\n", frame.origin.x, frame.origin.y);
    [view release];
    [window close];
    [pool release];
    return 0;
}
