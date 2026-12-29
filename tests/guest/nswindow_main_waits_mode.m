// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <pthread.h>
#include <stdio.h>

/* nswindow_main_waits.m in a display mode the program switched to, where windows get more care */
static NSWindow *window;

static void *work(void *unused)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [window setLevel:NSFloatingWindowLevel];
    [window setFrameOrigin:NSMakePoint(140, 160)];
    [window setContentSize:NSMakeSize(80, 60)];
    [window setFrame:NSMakeRect(0, 0, 800, 600) display:YES];
    [window orderFront:nil];
    [window performSelector:@selector(orderFront:) withObject:nil];
    [window makeKeyAndOrderFront:nil];
    [pool drain];
    return unused;
}

static void tell(const char *when)
{
    NSRect r = [window frame], c = [[window contentView] frame], b = [[window contentView] bounds];
    printf("%s: level %d, frame %g,%g %gx%g, content %gx%g, bounds %gx%g\n", when, (int)[window level], r.origin.x, r.origin.y,
           r.size.width, r.size.height, c.size.width, c.size.height, b.size.width, b.size.height);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();
    CFDictionaryRef desktop = CGDisplayCurrentMode(display);
    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 800, 600, NULL));
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 64, 48) styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO];
    pthread_t thread;
    pthread_create(&thread, NULL, work, NULL);
    pthread_join(thread, NULL);
    printf("the thread is done\n");
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
    tell("in the mode");
    CGDisplaySwitchToMode(display, desktop);
    tell("on the desktop");
    [pool drain];
    return 0;
}
