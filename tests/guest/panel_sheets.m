#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

static int ended;

@interface SheetWatcher : NSObject
@end

@implementation SheetWatcher
- (void)openPanelDidEnd:(NSOpenPanel *)panel returnCode:(int)code contextInfo:(void *)context
{
    NSArray *names = [panel filenames];
    printf("open ended: code %d, context %lx, %s\n", code, (unsigned long)context,
           code ? [[names objectAtIndex:0] UTF8String] : "no file");
    ended++;
}

- (void)savePanelDidEnd:(NSSavePanel *)panel returnCode:(int)code contextInfo:(void *)context
{
    printf("save ended: code %d, context %lx\n", code, (unsigned long)context);
    ended++;
}
@end

static void wait_for(int count)
{
    for (int k = 0; ended < count && k < 200; k++)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    setenv("S32_PANEL_ANSWERS", "/private/tmp/answered.mov", 1);
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 300, 200) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    SheetWatcher *watcher = [[SheetWatcher alloc] init];

    [[NSOpenPanel openPanel] beginSheetForDirectory:nil file:nil types:nil modalForWindow:window modalDelegate:watcher
                                     didEndSelector:@selector(openPanelDidEnd:returnCode:contextInfo:)
                                        contextInfo:(void *)0x1234];
    printf("open sheet returned first %d\n", ended == 0);
    wait_for(1);

    [[NSSavePanel savePanel] beginSheetForDirectory:nil file:@"Untitled" modalForWindow:window modalDelegate:watcher
                                     didEndSelector:@selector(savePanelDidEnd:returnCode:contextInfo:)
                                        contextInfo:(void *)0x5678];
    wait_for(2);

    [[NSOpenPanel openPanel] beginForDirectory:nil file:nil types:nil modelessDelegate:watcher
                                didEndSelector:@selector(openPanelDidEnd:returnCode:contextInfo:) contextInfo:NULL];
    wait_for(3);
    printf("ended %d\n", ended);
    [pool release];
    return 0;
}
