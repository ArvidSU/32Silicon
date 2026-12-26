// An object's own geometry properties take part in Core Animation, which knows their types by name.
#import <Foundation/Foundation.h>

@interface CABasicAnimation : NSObject
+ (id)animationWithKeyPath:(NSString *)path;
- (void)setDuration:(double)duration;
- (void)setFromValue:(id)value;
- (void)setToValue:(id)value;
- (void)applyForTime:(double)time presentationObject:(id)shown modelObject:(id)model;
@end

@interface Shape : NSObject {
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
- (NSRect)viewportRect { return viewport; }
- (void)setViewportRect:(NSRect)r
{
    viewport = r;
    printf("viewport %g %g %g %g\n", r.origin.x, r.origin.y, r.size.width, r.size.height);
}
- (NSPoint)spot { return spot; }
- (void)setSpot:(NSPoint)p { spot = p; printf("spot %g %g\n", p.x, p.y); }
- (NSSize)extent { return extent; }
- (void)setExtent:(NSSize)s { extent = s; printf("extent %g %g\n", s.width, s.height); }
@end

static void animate(Shape *shape, NSString *key, NSValue *to)
{
    @try {
        CABasicAnimation *animation = [CABasicAnimation animationWithKeyPath:key];
        [animation setDuration:1];
        [animation setFromValue:[shape valueForKey:key]];
        [animation setToValue:to];
        [animation applyForTime:0.5 presentationObject:shape modelObject:shape];
    } @catch (NSException *e) {
        printf("%s: %s\n", [key UTF8String], [[e name] UTF8String]);
    }
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Shape *shape = [[Shape alloc] init];
    animate(shape, @"viewportRect", [NSValue valueWithRect:NSMakeRect(10, 20, 640, 400)]);
    animate(shape, @"spot", [NSValue valueWithPoint:NSMakePoint(8, 6)]);
    animate(shape, @"extent", [NSValue valueWithSize:NSMakeSize(32, 64)]);
    printf("types %d %d\n", !strcmp([[shape valueForKey:@"viewportRect"] objCType], @encode(NSRect)),
           !strcmp([[shape methodSignatureForSelector:@selector(viewportRect)] methodReturnType], @encode(NSRect)));
    [shape release];
    [pool drain];
    return 0;
}
