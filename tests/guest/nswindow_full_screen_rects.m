// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

/* 10.7: a window in full screen has no title bar beside its content */
enum { FULL_SCREEN = 1 << 14 };

static void show(const char *what, NSRect r)
{
    printf("%s %g,%g %gx%g\n", what, r.origin.x, r.origin.y, r.size.width, r.size.height);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSUInteger styles[] = {0, FULL_SCREEN, FULL_SCREEN | 1, FULL_SCREEN | 15, FULL_SCREEN | 15 | NSTexturedBackgroundWindowMask,
                           FULL_SCREEN | 15 | NSUnifiedTitleAndToolbarWindowMask};
    int k;
    for (k = 0; k < (int)(sizeof(styles) / sizeof(styles[0])); ++k) {
        printf("style %lx\n", (unsigned long)styles[k]);
        show(" content", [NSWindow contentRectForFrameRect:NSMakeRect(0, 0, 800, 600) styleMask:styles[k]]);
        show(" frame", [NSWindow frameRectForContentRect:NSMakeRect(0, 0, 800, 600) styleMask:styles[k]]);
    }
    [pool drain];
    return 0;
}
