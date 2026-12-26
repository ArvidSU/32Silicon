// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface Delegate : NSObject
@end

@implementation Delegate
- (void)applicationDidBecomeActive:(NSNotification *)note { printf("became active\n"); }
- (void)applicationDidResignActive:(NSNotification *)note { printf("resigned\n"); }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    Delegate *delegate = [[Delegate alloc] init];
    [NSApp setDelegate:delegate];
    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    NSString *names[] = {NSApplicationDidBecomeActiveNotification, NSApplicationDidBecomeActiveNotification,
                         NSApplicationDidResignActiveNotification, NSApplicationDidBecomeActiveNotification};
    for (int k = 0; k < 4; ++k) {
        printf("post %d\n", k);
        [center postNotificationName:names[k] object:NSApp];
    }
    [NSApp setDelegate:nil];
    [delegate release];
    [pool release];
    return 0;
}
