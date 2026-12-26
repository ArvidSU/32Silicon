#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface Watcher : NSObject
@end
@implementation Watcher
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 200) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    NSView *view = [window contentView];
    Watcher *watcher = [[Watcher alloc] init];
    NSTrackingRectTag first = [view addTrackingRect:NSMakeRect(0, 0, 50, 50) owner:watcher userData:NULL assumeInside:NO];
    NSTrackingRectTag second = [view addTrackingRect:NSMakeRect(50, 50, 50, 50) owner:watcher userData:NULL assumeInside:NO];
    printf("tracking tags differ %d, nonzero %d\n", first != second, first != 0 && second != 0);
    @try {
        [view removeTrackingRect:first];
        [view removeTrackingRect:second];
        printf("tracking rects removed\n");
    } @catch (NSException *e) {
        printf("remove raised %s\n", [[e name] UTF8String]);
    }
    NSToolTipTag tip = [view addToolTipRect:NSMakeRect(0, 0, 10, 10) owner:watcher userData:NULL];
    printf("tool tip tag nonzero %d\n", tip != 0);
    @try {
        [view removeToolTip:tip];
        printf("tool tip removed\n");
    } @catch (NSException *e) {
        printf("tool tip raised %s\n", [[e name] UTF8String]);
    }
    [window release];
    [pool release];
    return 0;
}
