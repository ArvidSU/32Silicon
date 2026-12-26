// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

static NSButton *button_named(NSView *view, NSString *title)
{
    if ([view isKindOfClass:[NSButton class]] && [[(NSButton *)view title] isEqualToString:title]) return (NSButton *)view;
    for (NSView *child in [view subviews]) {
        NSButton *found = button_named(child, title);
        if (found) return found;
    }
    return nil;
}

static BOOL shows(NSView *view, NSString *text)
{
    if ([view isKindOfClass:[NSTextField class]] && [[(NSTextField *)view stringValue] isEqualToString:text]) return YES;
    for (NSView *child in [view subviews])
        if (shows(child, text)) return YES;
    return NO;
}

@interface Clicker : NSObject
{
    NSWindow *panel;
    NSString *title;
}
@end

@implementation Clicker
- (id)initWithPanel:(NSWindow *)window title:(NSString *)name
{
    if ((self = [super init])) {
        panel = window;
        title = name;
    }
    return self;
}
- (void)click:(NSTimer *)timer
{
    [button_named([panel contentView], title) performClick:nil];
    [NSApp postEvent:[NSEvent otherEventWithType:NSApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0
                                    windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
}
@end

static long run_and_click(NSWindow *panel, NSString *title)
{
    Clicker *clicker = [[[Clicker alloc] initWithPanel:panel title:title] autorelease];
    NSTimer *timer = [NSTimer timerWithTimeInterval:0.05 target:clicker selector:@selector(click:) userInfo:nil repeats:NO];
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSModalPanelRunLoopMode];
    long code = [NSApp runModalForWindow:panel];
    [timer invalidate];
    return code;
}

static void describe(const char *name, NSWindow *panel, NSString *title, NSString *message)
{
    printf("%s: window %d, panel %d, visible %d, title '%s', level %ld, closable %d, floats %d\n", name,
           [panel isKindOfClass:[NSWindow class]], [panel isKindOfClass:[NSPanel class]], [panel isVisible],
           [[panel title] UTF8String], (long)[panel level], ([panel styleMask] & NSClosableWindowMask) != 0,
           [(NSPanel *)panel isFloatingPanel]);
    printf("  shows title %d, message %d\n", shows([panel contentView], title), shows([panel contentView], message));
}

static void button(NSWindow *panel, NSString *title)
{
    NSButton *b = button_named([panel contentView], title);
    if (!b) {
        printf("  no button '%s'\n", [title UTF8String]);
        return;
    }
    NSString *key = [b keyEquivalent];
    printf("  button '%s': tag %ld, hidden %d, key %d, default %d\n", [title UTF8String], (long)[b tag], [b isHidden],
           [key length] ? [key characterAtIndex:0] : 0, [panel defaultButtonCell] == [b cell]);
}

static void texts(NSView *view)
{
    if ([view isKindOfClass:[NSTextField class]] && [[(NSTextField *)view stringValue] length])
        printf("  text '%s'\n", [[(NSTextField *)view stringValue] UTF8String]);
    for (NSView *child in [view subviews]) texts(child);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    NSWindow *panel = NSGetAlertPanel(@"Save changes?", @"%d of %@ changed", @"Save", @"Cancel", @"Don't Save", 3, @"seven");
    describe("alert", panel, @"Save changes?", @"3 of seven changed");
    button(panel, @"Save");
    button(panel, @"Cancel");
    button(panel, @"Don't Save");
    printf("run: %ld\n", run_and_click(panel, @"Save"));
    printf("  visible after %d\n", [panel isVisible]);
    [panel orderOut:nil];
    printf("  ordered out %d\n", ![panel isVisible]);

    NSString *titles[] = {@"Save", @"Cancel", @"Don't Save"};
    NSModalSession session;
    for (int k = 0; k < 3; k++) {
        session = [NSApp beginModalSessionForWindow:panel];
        long first = [NSApp runModalSession:session];
        printf("session %d: first %d, modal %d, visible %d\n", k, first == NSRunContinuesResponse, [NSApp modalWindow] == panel,
               [panel isVisible]);
        [button_named([panel contentView], titles[k]) performClick:nil];
        printf("  after click %ld\n", (long)[NSApp runModalSession:session]);
        [NSApp endModalSession:session];
        [panel orderOut:nil];
    }
    NSReleaseAlertPanel(panel);

    NSWindow *critical = NSGetCriticalAlertPanel(@"Disk full", @"100%% used", nil, nil, nil);
    describe("critical", critical, @"Disk full", @"100% used");
    button(critical, @"OK");
    button(critical, @"Cancel");
    session = [NSApp beginModalSessionForWindow:critical];
    [NSApp runModalSession:session];
    printf("critical session: visible %d\n", [critical isVisible]);
    [NSApp stopModalWithCode:17];
    printf("critical session: %ld\n", (long)[NSApp runModalSession:session]);
    [NSApp endModalSession:session];
    NSReleaseAlertPanel(critical);

    NSWindow *about = NSGetInformationalAlertPanel(nil, @"", @"Fine", nil, @"Third");
    printf("informational: window %d\n", [about isKindOfClass:[NSWindow class]]);
    texts([about contentView]);
    button(about, @"Fine");
    button(about, @"Third");
    printf("run: %ld\n", run_and_click(about, @"Fine"));
    [about close];
    NSReleaseAlertPanel(about);
    NSReleaseAlertPanel(nil);

    NSWindow *one = NSGetAlertPanel(@"One", @"", @"OK", nil, nil), *two = NSGetAlertPanel(@"Two", @"", @"OK", nil, nil);
    printf("two panels at once %d\n", one != two && one && two);
    NSReleaseAlertPanel(one);
    NSReleaseAlertPanel(two);
    [pool drain];
    printf("done\n");
    return 0;
}
