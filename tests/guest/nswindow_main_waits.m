// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <pthread.h>
#include <stdio.h>

/* Left 4 Dead 2 changes its window from the render thread while the main thread waits for that thread */
static NSWindow *window;

static void *work(void *unused)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [window setHidesOnDeactivate:YES];
    [window setLevel:NSFloatingWindowLevel];
    [window setTitle:[NSString stringWithFormat:@"title %d", 1]];
    [window setFrameOrigin:NSMakePoint(140, 160)];
    [window performSelector:@selector(orderOut:) withObject:nil];
    [pool drain];
    return unused;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 64, 48) styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO];
    pthread_t thread;
    pthread_create(&thread, NULL, work, NULL);
    pthread_join(thread, NULL);
    printf("the thread is done\n");
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
    NSRect r = [window frame];
    printf("hides %d level %d \"%s\" at %g %g\n", [window hidesOnDeactivate], (int)[window level], [[window title] UTF8String], r.origin.x, r.origin.y);
    [pool drain];
    return 0;
}
