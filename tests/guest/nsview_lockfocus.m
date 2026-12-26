// sdk: 10.6
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface GLCanvas : NSView {
    NSOpenGLContext *context;
    int locks;
    int drawn;
    BOOL quiet;
}
- (NSOpenGLContext *)openGLContext;
- (void)reset;
@end

@implementation GLCanvas
- (id)initWithFrame:(NSRect)frame
{
    self = [super initWithFrame:frame];
    NSOpenGLPixelFormatAttribute attributes[] = {NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 32, 0};
    NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
    context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
    [format release];
    quiet = YES;
    return self;
}
- (NSOpenGLContext *)openGLContext
{
    return context;
}
- (void)lockFocus
{
    ++locks;
    [super lockFocus];
    if ([context view] != self) [context setView:self];
    [context makeCurrentContext];
}
- (void)drawRect:(NSRect)rect
{
    ++drawn;
    if (quiet) return;
    printf("drawRect: after %d lockFocus, context on this view %d, current %d\n", locks, [context view] == self,
           [NSOpenGLContext currentContext] == context);
}
- (int)locks
{
    return locks;
}
- (void)reset
{
    locks = drawn = 0;
    quiet = NO;
}
- (void)dealloc
{
    [context clearDrawable];
    [context release];
    [super dealloc];
}
@end

static int plain_drawn;

@interface Plain : NSView
@end

@implementation Plain
- (void)drawRect:(NSRect)rect
{
    ++plain_drawn;
}
@end

static void settle(void)
{
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.3]];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 240) styleMask:NSTitledWindowMask
                                                     backing:NSBackingStoreBuffered defer:NO];
    GLCanvas *canvas = [[GLCanvas alloc] initWithFrame:NSMakeRect(0, 0, 200, 240)];
    Plain *plain = [[Plain alloc] initWithFrame:NSMakeRect(200, 0, 120, 240)];
    [[window contentView] addSubview:canvas];
    [[window contentView] addSubview:plain];
    [window orderFront:nil];
    settle();
    [canvas reset];
    plain_drawn = 0;
    [canvas display];
    [plain display];
    settle();
    printf("after display: %d lockFocus, plain drawn %d\n", [canvas locks], plain_drawn > 0);
    [canvas setNeedsDisplay:YES];
    [canvas display];
    settle();
    printf("after second display: %d lockFocus\n", [canvas locks]);
    [NSOpenGLContext clearCurrentContext];
    [canvas removeFromSuperview];
    [canvas release];
    [plain release];
    [window close];
    [pool release];
    return 0;
}
