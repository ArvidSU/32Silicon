// sdk: 10.6
#import <AppKit/AppKit.h>
#include <OpenGL/gl.h>
#include <stdio.h>

static void rect(const char *what, NSRect r)
{
    printf("%s %.0f,%.0f %.0fx%.0f\n", what, r.origin.x, r.origin.y, r.size.width, r.size.height);
}

static void tell(NSWindow *window, NSView *view)
{
    rect("frame", [window frame]);
    rect("content frame", [[window contentView] frame]);
    rect("content bounds", [[window contentView] bounds]);
    rect("view frame", [view frame]);
    rect("view in the window", [view convertRect:[view bounds] toView:nil]);
    NSPoint p = [view convertPoint:NSMakePoint(400, 300) fromView:nil], q = [view convertPoint:NSMakePoint(10, 20) toView:nil];
    printf("points %.0f,%.0f %.0f,%.0f\n", p.x, p.y, q.x, q.y);
    NSSize s = [view convertSize:NSMakeSize(80, 60) toView:nil];
    p = [window convertBaseToScreen:NSMakePoint(5, 6)];
    q = [window convertScreenToBase:NSMakePoint(5, 6)];
    printf("size %.0fx%.0f, screen %.0f,%.0f, base %.0f,%.0f\n", s.width, s.height, p.x, p.y, q.x, q.y);
}

@interface Screen : NSWindow
@end

@implementation Screen
- (void)setFrame:(NSRect)frame display:(BOOL)display { [super setFrame:frame display:display]; }
- (NSRect)frame { return [super frame]; }
- (BOOL)canBecomeKeyWindow { return YES; }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();
    CFDictionaryRef desktop = CGDisplayCurrentMode(display);
    CGDisplayCapture(display);
    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 800, 600, NULL));
    NSScreen *main = [[NSScreen screens] objectAtIndex:0];
    rect("screen", [main frame]);
    NSSize size = [[[main deviceDescription] objectForKey:NSDeviceSize] sizeValue];
    printf("device %.0fx%.0f\n", size.width, size.height);

    NSWindow *window = [[Screen alloc] initWithContentRect:[main frame] styleMask:NSBorderlessWindowMask
                                                   backing:NSBackingStoreBuffered defer:NO];
    NSView *content = [[NSView alloc] initWithFrame:[main frame]];
    [window setContentView:content];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLView *view = [[NSOpenGLView alloc] initWithFrame:[content bounds] pixelFormat:format];
    [view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [content addSubview:view];
    [window setLevel:CGShieldingWindowLevel()];
    [window makeKeyAndOrderFront:nil];
    [[view openGLContext] makeCurrentContext];
    GLint port[4];
    glGetIntegerv(GL_VIEWPORT, port);
    printf("viewport %dx%d\n", port[2], port[3]);
    tell(window, view);

    [window setFrame:NSMakeRect(100, 50, 400, 300) display:NO];
    rect("smaller", [window frame]);
    rect("view", [view frame]);
    [window setFrameOrigin:NSMakePoint(0, 0)];
    [window setFrame:NSMakeRect(0, 0, 800, 600) display:NO animate:NO];
    rect("full again", [window frame]);
    rect("view", [view frame]);

    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 1024, 768, NULL));
    rect("screen", [main frame]);
    [window setFrame:[main frame] display:YES];
    rect("frame", [window frame]);
    rect("view", [view frame]);

    CGDisplaySwitchToMode(display, desktop);
    CGDisplayRelease(display);
    rect("back", [window frame]);
    rect("content bounds", [content bounds]);
    rect("view", [view frame]);
    printf("screen is the desktop's %d\n", [main frame].size.width == CGDisplayPixelsWide(display));
    [view release];
    [content release];
    [window close];
    [pool release];
    return 0;
}
