// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

static int ended, dismissed;

@interface Asker : NSObject
@end

@implementation Asker
- (void)sheetDidEnd:(NSWindow *)sheet returnCode:(NSInteger)code contextInfo:(void *)context
{
    printf("ended: sheet %d, code %ld, context %lx\n", sheet != nil, (long)code, (unsigned long)context);
    ended++;
}

- (void)sheetDidDismiss:(NSWindow *)sheet returnCode:(NSInteger)code contextInfo:(void *)context
{
    printf("dismissed: code %ld, context %lx, visible %d\n", (long)code, (unsigned long)context, [sheet isVisible]);
    dismissed++;
}
@end

static void wait_for(int *counter, int count)
{
    for (int k = 0; *counter < count && k < 200; k++)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 300, 200) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    Asker *asker = [[Asker alloc] init];
    SEL end = @selector(sheetDidEnd:returnCode:contextInfo:);
    SEL dismiss = @selector(sheetDidDismiss:returnCode:contextInfo:);

    NSBeginAlertSheet(@"Do you really want to quit?", @"Quit", nil, @"Cancel", window, asker, end, dismiss,
                      (void *)0x1234, @"%d unsaved %@", 3, @"files");
    printf("sheet returned first %d\n", ended == 0);
    wait_for(&dismissed, 1);

    NSBeginCriticalAlertSheet(@"Critical", nil, nil, nil, window, asker, end, NULL, (void *)0x5678, @"");
    wait_for(&ended, 2);

    NSBeginInformationalAlertSheet(@"No window", @"OK", @"Other", nil, nil, asker, end, dismiss, NULL, @"%s", "text");
    wait_for(&dismissed, 2);

    NSBeginAlertSheet(@"No delegate", @"OK", nil, nil, window, nil, NULL, NULL, NULL, @"");
    for (int k = 0; k < 10; k++)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];

    printf("relative panel %ld\n", (long)NSRunAlertPanelRelativeToWindow(@"Relative", @"%d", @"OK", @"No", nil, window, 7));
    printf("ended %d dismissed %d\n", ended, dismissed);
    [asker release];
    [window release];
    [pool release];
    return 0;
}
