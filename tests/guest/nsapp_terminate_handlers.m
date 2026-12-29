// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <stdlib.h>

/* What a program left for its end also happens when its user quits it */
int __cxa_atexit(void (*function)(void *), void *argument, void *library);
extern void *__dso_handle;

static void first(void) { printf("first\n"); }
static void second(void) { printf("second\n"); }
static void third(void *text) { printf("third %s\n", (const char *)text); }
__attribute__((destructor)) static void last(void) { printf("last, %d windows\n", (int)[[NSApp windows] count]); }

@interface Delegate : NSObject <NSApplicationDelegate>
@end

@implementation Delegate
- (void)applicationDidFinishLaunching:(NSNotification *)note { [NSApp performSelector:@selector(terminate:) withObject:nil afterDelay:0.01]; }
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app
{
    static int asked;
    printf("asked %d\n", ++asked);
    if (asked > 1) return NSTerminateNow;
    [app performSelector:@selector(terminate:) withObject:nil afterDelay:0.01];
    return NSTerminateCancel;
}
- (void)applicationWillTerminate:(NSNotification *)note { printf("will terminate\n"); atexit(second); }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    atexit(first);
    __cxa_atexit(third, "with a text", &__dso_handle);
    [NSApplication sharedApplication];
    [NSApp setDelegate:[[Delegate alloc] init]];
    [NSApp run];
    printf("never here\n");
    [pool release];
    return 1;
}
