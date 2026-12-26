// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setPresentationOptions:NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar |
                                  NSApplicationPresentationDisableProcessSwitching |
                                  NSApplicationPresentationDisableForceQuit];
    printf("set: 0x%lx\n", (unsigned long)[NSApp presentationOptions]);
    [NSApp setPresentationOptions:NSApplicationPresentationDefault];
    printf("reset: 0x%lx\n", (unsigned long)[NSApp presentationOptions]);
    [pool release];
    return 0;
}
