// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface MyApp : NSApplication
@end

@implementation MyApp
- (void)sendEvent:(NSEvent *)event
{
    if ([event type] == NSApplicationDefined) printf("app event subtype %d\n", (int)[event subtype]);
    [super sendEvent:event];
}
@end

@interface MyView : NSView {
    int resized;
}
@end

@implementation MyView
- (BOOL)isFlipped
{
    return YES;
}

- (void)setFrameSize:(NSSize)size
{
    ++resized;
    printf("view size %.0f x %.0f\n", size.width, size.height);
    [super setFrameSize:size];
}

- (int)resized
{
    return resized;
}
@end

@interface MyWindow : NSWindow
@end

@implementation MyWindow
- (id)initWithContentRect:(NSRect)rect styleMask:(NSUInteger)style backing:(NSBackingStoreType)backing defer:(BOOL)defer
{
    printf("window init %.0f %.0f %.0f %.0f style %d\n", rect.origin.x, rect.origin.y, rect.size.width,
           rect.size.height, (int)style);
    return [super initWithContentRect:rect styleMask:style backing:backing defer:defer];
}

- (BOOL)canBecomeKeyWindow
{
    return YES;
}
@end

@interface Delegate : NSObject
@end

@implementation Delegate
- (void)applicationWillFinishLaunching:(NSNotification *)note
{
    printf("will finish %d\n", (int)([note object] == NSApp));
}

- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    printf("did finish %d %d\n", (int)[NSApp isKindOfClass:[MyApp class]], (int)([NSApp delegate] == (id)self));
    MyWindow *window = [[MyWindow alloc] initWithContentRect:NSMakeRect(10, 20, 300, 200)
                                                   styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered
                                                       defer:YES];
    [window setReleasedWhenClosed:NO];
    [window setTitle:@"Guest Window"];
    NSRect content = [window contentRectForFrameRect:[window frame]];
    printf("window %s content %.0f x %.0f key %d visible %d\n", [[window title] UTF8String], content.size.width,
           content.size.height, (int)[window canBecomeKeyWindow], (int)[window isVisible]);
    MyView *view = [[[MyView alloc] initWithFrame:NSMakeRect(0, 0, 50, 40)] autorelease];
    [window setContentView:view];
    NSRect bounds = [view bounds];
    printf("view %.0f x %.0f flipped %d resized %d\n", bounds.size.width, bounds.size.height, (int)[view isFlipped],
           [view resized] > 0);
    printf("geometry %d %d %s\n", (int)NSPointInRect(NSMakePoint(5, 5), bounds),
           (int)NSPointInRect(NSMakePoint(500, 5), bounds), [NSStringFromRect(NSMakeRect(1, 2, 3, 4)) UTF8String]);
    [window close];
    [window release];
    [NSApp stop:nil];
    NSEvent *event = [NSEvent otherEventWithType:NSApplicationDefined
                                        location:NSMakePoint(0, 0)
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:7
                                           data1:0
                                           data2:0];
    [NSApp postEvent:event atStart:YES];
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [MyApp sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    printf("shared %d %d\n", (int)(NSApp != nil), (int)(NSApp == [NSApplication sharedApplication]));
    Delegate *delegate = [[Delegate alloc] init];
    [NSApp setDelegate:(id)delegate];
    [NSApp run];
    printf("run returned\n");
    [delegate release];
    [pool release];
    return 0;
}
