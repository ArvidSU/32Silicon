// sdk: 10.6
// Becoming key and main, miniaturizing and hiding.
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <string.h>

@interface Watcher : NSObject {
@public
    char seen[2048];
    NSWindow *second;
}
- (void)note:(NSNotification *)n;
@end
@implementation Watcher
- (void)note:(NSNotification *)n
{
    const char *name = [[n name] UTF8String];
    name += !strncmp(name, "NSWindow", 8) ? 8 : 2;
    strcat(seen, " ");
    strncat(seen, name, strlen(name) - strlen("Notification"));
    if ([n object] == second) strcat(seen, "(2)");
}
@end

static Watcher *watcher;

static void step(const char *label, NSWindow *a, NSWindow *b)
{
    NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:1];
    NSEvent *e;
    while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:limit inMode:NSDefaultRunLoopMode dequeue:YES])) [NSApp sendEvent:e];
    printf("%s:%s | active %d hidden %d first key %d main %d visible %d mini %d second key %d main %d visible %d\n", label,
           watcher->seen[0] ? watcher->seen : " nothing", [NSApp isActive], [NSApp isHidden], [a isKeyWindow], [a isMainWindow], [a isVisible],
           [a isMiniaturized], [b isKeyWindow], [b isMainWindow], [b isVisible]);
    watcher->seen[0] = 0;
}

static NSWindow *make(CGFloat x)
{
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(x, 100, 300, 200)
                                              styleMask:NSTitledWindowMask | NSMiniaturizableWindowMask | NSClosableWindowMask
                                                backing:NSBackingStoreBuffered defer:NO];
    [w setReleasedWhenClosed:NO];
    return w;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];
    watcher = [[Watcher alloc] init];
    NSWindow *a = make(100), *b = make(450);
    watcher->second = b;
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    NSArray *names = [NSArray arrayWithObjects:NSWindowDidBecomeKeyNotification, NSWindowDidBecomeMainNotification, NSWindowDidResignKeyNotification,
                                               NSWindowDidResignMainNotification, NSWindowDidMiniaturizeNotification,
                                               NSWindowDidDeminiaturizeNotification, NSWindowWillMiniaturizeNotification,
                                               NSApplicationWillHideNotification, NSApplicationDidHideNotification,
                                               NSApplicationWillUnhideNotification, NSApplicationDidUnhideNotification, nil];
    for (NSString *name in names) [center addObserver:watcher selector:@selector(note:) name:name object:nil];
    for (int k = 0; k < 20 && (k == 0 || ![NSApp isActive]); ++k) {
        [NSApp activateIgnoringOtherApps:YES];
        NSEvent *e;
        while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate dateWithTimeIntervalSinceNow:0.25]
                                          inMode:NSDefaultRunLoopMode dequeue:YES]))
            [NSApp sendEvent:e];
    }
    step("activate", a, b);
    [a makeKeyAndOrderFront:nil];
    step("first in front", a, b);
    [b makeKeyAndOrderFront:nil];
    step("second in front", a, b);
    [a makeMainWindow];
    step("first main", a, b);
    [a makeKeyWindow];
    step("first key", a, b);
    [a miniaturize:nil];
    step("miniaturize", a, b);
    [a deminiaturize:nil];
    step("deminiaturize", a, b);
    [NSApp hide:nil];
    step("hide", a, b);
    [NSApp unhide:nil];
    step("unhide", a, b);
    [pool release];
    return 0;
}
