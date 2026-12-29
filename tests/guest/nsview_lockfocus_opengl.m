// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

/* A program may paint a view with lockFocus and draw in it with OpenGL too. OpenGL's surface lies over what was painted, and what was painted beside it shows. */

static NSWindow *window;

static void settle(void) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]]; }

static void seen(const char *what, float x, float y)
{
    settle();
    NSView *all = [window contentView];
    [all lockFocus];
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithFocusedViewRect:NSMakeRect(x, y, 4, 4)];
    [all unlockFocus];
    NSColor *c = [[rep colorAtX:1 y:1] colorUsingColorSpaceName:NSDeviceRGBColorSpace];
    printf("%s: %s%s%s\n", what, [c redComponent] > .6 ? "red " : "", [c greenComponent] > .6 ? "green " : "",
           [c blueComponent] > .6 ? "blue" : "");
    [rep release];
}

static void paint(NSView *view)
{
    [view lockFocus];
    CGContextRef c = (CGContextRef)[[NSGraphicsContext currentContext] graphicsPort];
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 500, 500));
    [[NSGraphicsContext currentContext] flushGraphics];
    [view unlockFocus];
}

@interface Blue : NSView
@end
@implementation Blue
- (void)drawRect:(NSRect)r
{
    [[NSColor colorWithDeviceRed:0 green:0 blue:1 alpha:1] set];
    NSRectFill([self bounds]);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 300, 200) styleMask:NSTitledWindowMask
                                           backing:NSBackingStoreBuffered defer:NO];
    [window setContentView:[[[Blue alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)] autorelease]];
    NSView *game = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 150, 200)] autorelease];
    NSView *beside = [[[NSView alloc] initWithFrame:NSMakeRect(150, 0, 150, 200)] autorelease];
    [[window contentView] addSubview:game];
    [[window contentView] addSubview:beside];

    [window display];
    paint(game);
    seen("painted", 50, 50);
    [context setView:game];
    [context makeCurrentContext];
    [context flushBuffer];
    seen("then OpenGL draws there", 50, 50);
    paint(game);
    seen("painted under OpenGL", 50, 50);
    paint(beside);
    seen("painted beside OpenGL", 200, 50);
    seen("still under OpenGL", 50, 50);
    paint([window contentView]);
    seen("painted all over, under OpenGL", 50, 50);
    seen("painted all over, beside OpenGL", 200, 50);
    [context clearDrawable];
    seen("OpenGL gone", 50, 50);
    [context release];
    [format release];
    [pool drain];
    return 0;
}
