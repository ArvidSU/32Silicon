// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

static NSWindow *window(NSRect frame, int level)
{
    NSWindow *w = [[NSWindow alloc] initWithContentRect:frame styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO];
    [w setLevel:level];
    [w orderFront:nil];
    return w;
}

static void tell(const char *when, NSWindow *full, NSWindow *small, NSWindow *normal)
{
    printf("%s: full %d, small %d, normal %d\n", when, (int)[full level], (int)[small level], (int)[normal level]);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    NSRect screen = [[NSScreen mainScreen] frame];
    NSWindow *full = window(screen, NSFloatingWindowLevel), *small = window(NSMakeRect(10, 10, 100, 100), NSFloatingWindowLevel);
    NSWindow *normal = window(screen, NSNormalWindowLevel);
    [NSApp setPresentationOptions:NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar];
    [center postNotificationName:NSApplicationDidResignActiveNotification object:NSApp];
    tell("switching allowed, another program in front", full, small, normal);
    [center postNotificationName:NSApplicationDidBecomeActiveNotification object:NSApp];
    [NSApp setPresentationOptions:NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar |
                                  NSApplicationPresentationDisableProcessSwitching];
    tell("switching off", full, small, normal);
    [center postNotificationName:NSApplicationDidResignActiveNotification object:NSApp];
    tell("another program in front", full, small, normal);
    [center postNotificationName:NSApplicationDidBecomeActiveNotification object:NSApp];
    tell("back in front", full, small, normal);
    [center postNotificationName:NSApplicationDidResignActiveNotification object:NSApp];
    [full setLevel:NSStatusWindowLevel];
    [center postNotificationName:NSApplicationDidBecomeActiveNotification object:NSApp];
    tell("level set meanwhile", full, small, normal);
    [NSApp setPresentationOptions:NSApplicationPresentationDefault];
    [full close];
    [small close];
    [normal close];
    [pool release];
    return 0;
}
