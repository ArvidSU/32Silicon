// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

static int overrides;

@interface GameView : NSView
@end

@implementation GameView
- (BOOL)enterFullScreenMode:(NSScreen *)screen withOptions:(NSDictionary *)options
{
    ++overrides;
    return [super enterFullScreenMode:screen withOptions:options];
}
@end

static NSDictionary *options(void)
{
    return [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithBool:NO], NSFullScreenModeAllScreens,
                                                      [NSNumber numberWithUnsignedInteger:NSApplicationPresentationAutoHideDock],
                                                      @"NSFullScreenModeApplicationPresentationOptions", nil];
}

static void report(const char *when, NSWindow *window, NSView *content)
{
    printf("%s: content view kept %d, window says full screen %d, view says %d\n", when, [window contentView] == content,
           [[window contentView] isInFullScreenMode], [content isInFullScreenMode]);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 240)
                                                   styleMask:NSTitledWindowMask | NSClosableWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    NSView *content = [window contentView];
    NSView *child = [[GameView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
    [content addSubview:child];
    report("windowed", window, content);
    for (int round = 1; round <= 2; ++round) {
        BOOL entered = [[window contentView] enterFullScreenMode:[window screen] ? [window screen] : [NSScreen mainScreen]
                                                     withOptions:options()];
        printf("round %d: entered %d\n", round, entered);
        report("full screen", window, content);
        [[window contentView] exitFullScreenModeWithOptions:[NSDictionary dictionary]];
        report("back", window, content);
    }
    NSWindow *stage = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 640, 480) styleMask:NSBorderlessWindowMask
                                                    backing:NSBackingStoreBuffered defer:NO];
    printf("moved: entered %d\n", [[window contentView] enterFullScreenMode:[NSScreen mainScreen] withOptions:options()]);
    [stage setContentView:content];
    printf("moved: view in another window %d\n", [content window] == stage);
    report("moved", window, content);
    [[window contentView] exitFullScreenModeWithOptions:[NSDictionary dictionary]];
    printf("moved back: view in its window %d\n", [content window] == window);
    report("moved back", window, content);
    [stage release];
    BOOL entered = [child enterFullScreenMode:[NSScreen mainScreen] withOptions:options()];
    printf("subview: entered %d, override called %d, full screen %d, content view kept %d, window says %d\n", entered,
           overrides, [child isInFullScreenMode], [window contentView] == content, [[window contentView] isInFullScreenMode]);
    [child exitFullScreenModeWithOptions:nil];
    printf("subview back: full screen %d\n", [child isInFullScreenMode]);
    [child release];
    [window release];
    [pool release];
    return 0;
}
