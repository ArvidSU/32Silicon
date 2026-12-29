// sdk: 10.6
/* A Carbon window's keys stay with its content when a program changes the style of the Cocoa window made from it. */
#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#include <stdio.h>

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    Rect r = {100, 100, 400, 600};
    WindowRef carbon;
    printf("made %d\n", (int)CreateNewWindow(kDocumentWindowClass, kWindowStandardHandlerAttribute, &r, &carbon));
    NSWindow *window = [[NSWindow alloc] initWithWindowRef:carbon];
    ShowWindow(carbon);
    [window makeKeyAndOrderFront:nil];
    printf("window has the keys itself: %d\n", [window firstResponder] == window);
    [window setStyleMask:NSBorderlessWindowMask];
    printf("borderless: %d\n", [window firstResponder] == window);
    [window setStyleMask:NSTitledWindowMask];
    printf("titled: %d\n", [window firstResponder] == window);
    [pool drain];
    return 0;
}
