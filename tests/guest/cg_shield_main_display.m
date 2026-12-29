// Capturing the displays blacks out the main one, also while the window with the keyboard focus is on another.
#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <objc/runtime.h>
#include <stdio.h>

extern uint32_t CGShieldingWindowID(CGDirectDisplayID display);

@interface OtherScreen : NSScreen
@end
@implementation OtherScreen
- (NSRect)frame { return NSMakeRect(-1234, 0, 1234, 777); }
@end

static id other;

static id other_screen(id self, SEL _cmd) { return other; }

static void settle(void) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]]; }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSRect main = [[[NSScreen screens] objectAtIndex:0] frame];
    other = class_createInstance([OtherScreen class], 0);
    class_replaceMethod(object_getClass([NSScreen class]), @selector(mainScreen), (IMP)other_screen, "@@:");
    printf("focus on the other screen %d\n", NSEqualRects([[NSScreen mainScreen] frame], NSMakeRect(-1234, 0, 1234, 777)));

    CGCaptureAllDisplays();
    settle();
    NSWindow *shield = [NSApp windowWithWindowNumber:CGShieldingWindowID(CGMainDisplayID())];
    printf("shield %d, on the main display %d\n", shield != nil, shield && NSEqualRects([shield frame], main));
    CGReleaseAllDisplays();
    settle();
    [pool release];
    return 0;
}
