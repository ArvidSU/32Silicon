// A view's own geometry properties are animated through its animator: Core Animation knows their types by name.
#import <Foundation/Foundation.h>
#if !__OBJC2__
@class NSExtensionContext;
@interface NSItemProvider : NSObject
@end
#endif
#import <AppKit/AppKit.h>

@interface CABasicAnimation : NSObject
+ (id)animation;
@end

@interface Shape : NSView {
    NSRect viewport;
    NSPoint spot;
    NSSize extent;
}
- (NSRect)viewportRect;
- (void)setViewportRect:(NSRect)r;
- (NSPoint)spot;
- (void)setSpot:(NSPoint)p;
- (NSSize)extent;
- (void)setExtent:(NSSize)s;
@end
@implementation Shape
+ (id)defaultAnimationForKey:(NSString *)key
{
    if ([key isEqualToString:@"viewportRect"] || [key isEqualToString:@"spot"] || [key isEqualToString:@"extent"])
        return [CABasicAnimation animation];
    return [super defaultAnimationForKey:key];
}
- (NSRect)viewportRect { return viewport; }
- (void)setViewportRect:(NSRect)r { viewport = r; }
- (NSPoint)spot { return spot; }
- (void)setSpot:(NSPoint)p { spot = p; }
- (NSSize)extent { return extent; }
- (void)setExtent:(NSSize)s { extent = s; }
- (BOOL)arrived { return viewport.size.width == 640 && spot.x == 8 && extent.width == 32; }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
    Shape *shape = [[Shape alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    [shape setViewportRect:NSMakeRect(0, 0, 320, 200)];
    [NSAnimationContext beginGrouping];
    [[NSAnimationContext currentContext] setDuration:0.1];
    [[shape animator] setViewportRect:NSMakeRect(10, 20, 640, 400)];
    [[shape animator] setSpot:NSMakePoint(8, 6)];
    [[shape animator] setExtent:NSMakeSize(32, 64)];
    [NSAnimationContext endGrouping];
    for (int k = 0; k < 200 && ![shape arrived]; ++k)
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    NSRect r = [shape viewportRect];
    printf("viewport %g %g %g %g\n", r.origin.x, r.origin.y, r.size.width, r.size.height);
    printf("spot %g %g\n", [shape spot].x, [shape spot].y);
    printf("extent %g %g\n", [shape extent].width, [shape extent].height);
    printf("types %d %d\n", !strcmp([[shape valueForKey:@"viewportRect"] objCType], @encode(NSRect)),
           !strcmp([[shape methodSignatureForSelector:@selector(viewportRect)] methodReturnType], @encode(NSRect)));
    [shape release];
    [pool drain];
    return 0;
}
