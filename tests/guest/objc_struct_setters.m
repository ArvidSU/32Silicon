// Setters with structures, called through key-value coding. Protocols of today's macOS have a setPosition: and a
// setViewport: with other structures.
#import <Foundation/Foundation.h>

@interface Shape : NSObject {
    NSPoint position;
    NSRect viewport;
}
@end
@implementation Shape
- (NSPoint)position { return position; }
- (void)setPosition:(NSPoint)p { position = p; printf("position %g %g\n", p.x, p.y); }
- (NSRect)viewport { return viewport; }
- (void)setViewport:(NSRect)r
{
    viewport = r;
    printf("viewport %g %g %g %g\n", r.origin.x, r.origin.y, r.size.width, r.size.height);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Shape *shape = [[Shape alloc] init];
    [shape setValue:[NSValue valueWithPoint:NSMakePoint(1, 2)] forKey:@"position"];
    [shape setValue:[NSValue valueWithRect:NSMakeRect(1, 2, 640, 400)] forKey:@"viewport"];
    printf("now %g %g\n", [shape position].y, [shape viewport].size.width);
    [shape release];
    [pool drain];
    return 0;
}
