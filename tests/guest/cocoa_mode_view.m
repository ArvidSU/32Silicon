// sdk: 10.6
#import <AppKit/AppKit.h>
#include <OpenGL/gl.h>
#include <stdio.h>
#include <string.h>

/* What a program's code hears of its window in a switched mode: only the sizes that the program gave it */
static char heard[32][32];
static int count;

static void hear(NSSize size)
{
    char text[32];
    snprintf(text, sizeof(text), "%.0fx%.0f", size.width, size.height);
    for (int k = 0; k < count; ++k)
        if (!strcmp(heard[k], text)) return;
    if (count < 32) strcpy(heard[count++], text);
}

static void tell(const char *when)
{
    printf("%s:", when);
    for (int k = 0; k < count; ++k) printf(" %s", heard[k]);
    printf("\n");
    count = 0;
}

@interface View : NSOpenGLView {
@public
    NSSize size;
}
@end

@implementation View
- (void)setFrameSize:(NSSize)s
{
    size = s;
    hear(s);
    [super setFrameSize:s];
    hear([self frame].size);
    hear([self bounds].size);
}
- (void)setBoundsSize:(NSSize)s
{
    hear(s);
    [super setBoundsSize:s];
}
- (void)resizeSubviewsWithOldSize:(NSSize)s
{
    hear([self bounds].size);
    [super resizeSubviewsWithOldSize:s];
}
- (void)reshape
{
    hear([self bounds].size);
    hear([self frame].size);
    [super reshape];
}
- (void)moved:(NSNotification *)note
{
    hear([[note object] frame].size);
}
@end

@interface Window : NSWindow
@end

@implementation Window
- (BOOL)canBecomeKeyWindow { return YES; }
- (NSRect)frame { return [super frame]; }
- (void)windowDidResize:(NSNotification *)note
{
    hear([self frame].size);
    hear([[self contentView] frame].size);
    hear([[self contentView] bounds].size);
}
- (void)windowDidMove:(NSNotification *)note { [self windowDidResize:note]; }
@end

static void draw(View *view)
{
    unsigned char in[4] = {0}, out[4] = {0};
    [[view openGLContext] makeCurrentContext];
    glViewport(0, 0, view->size.width, view->size.height);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glColor3f(0, 1, 0);
    glRectf(-1, -1, 0, 0);
    int x = [view frame].size.width / 2, y = [view frame].size.height / 2;
    glReadPixels(x - 10, y - 10, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, in);
    glReadPixels(x + 10, y + 10, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    printf("view %.0fx%.0f, a quarter of it is green: %d\n", view->size.width, view->size.height, in[1] == 255 && out[1] == 0);
}

static void base(NSView *view)
{
    NSSize r = [view convertRectToBase:[view bounds]].size, s = [view convertSizeToBase:NSMakeSize(80, 60)];
    NSPoint p = [view convertPointToBase:NSMakePoint(80, 60)], q = [view convertPointFromBase:NSMakePoint(80, 60)];
    printf("base %.0fx%.0f, %.0fx%.0f, %.0f,%.0f, %.0f,%.0f\n", r.width, r.height, s.width, s.height, p.x, p.y, q.x, q.y);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    CGDirectDisplayID display = CGMainDisplayID();
    CFDictionaryRef desktop = CGDisplayCurrentMode(display);
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    View *view = [[View alloc] initWithFrame:NSMakeRect(0, 0, 640, 480) pixelFormat:format];
    [format release];
    count = 0;
    CGDisplayCapture(display);
    CGDisplaySwitchToMode(display, CGDisplayBestModeForParameters(display, 32, 800, 600, NULL));
    Window *window = [[Window alloc] initWithContentRect:NSMakeRect(0, 0, 800, 600) styleMask:NSBorderlessWindowMask
                                                 backing:NSBackingStoreBuffered defer:NO];
    [window setDelegate:(id)window];
    [view setPostsFrameChangedNotifications:YES];
    [[NSNotificationCenter defaultCenter] addObserver:view selector:@selector(moved:) name:NSViewFrameDidChangeNotification object:view];
    [window setContentView:view];
    [window setLevel:CGShieldingWindowLevel()];
    [window makeKeyAndOrderFront:nil];
    tell("in the mode");
    draw(view);
    base(view);

    [window setFrame:NSMakeRect(0, 0, 400, 300) display:NO];
    tell("smaller");
    [window setFrame:NSMakeRect(0, 0, 800, 600) display:NO];
    tell("full again");
    draw(view);

    CGDisplaySwitchToMode(display, desktop);
    CGDisplayRelease(display);
    hear([window frame].size);
    hear([view bounds].size);
    tell("back");
    draw(view);
    [[NSNotificationCenter defaultCenter] removeObserver:view];
    [window setDelegate:nil];
    [view release];
    [window close];
    [pool release];
    return 0;
}
