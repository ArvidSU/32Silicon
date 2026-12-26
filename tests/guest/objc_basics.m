#import <Foundation/Foundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int load_count;

@interface Shape : NSObject {
    int sides;
    float scale;
    double weight;
    NSString *name;
}
+ (id)shapeWithSides:(int)n;
- (id)initWithSides:(int)n;
- (int)sides;
- (float)scale;
- (double)area;
- (NSRect)bounds;
- (NSPoint)center;
- (NSSize)extent;
- (void)setScale:(float)s weight:(double)w;
- (long long)big:(long long)v;
- (NSString *)name;
@end

@interface Square : Shape
- (NSString *)kind;
@end

@interface Shape (Extras)
- (int)doubled;
@end

@implementation Shape
+ (void)load
{
    ++load_count;
}

+ (void)initialize
{
    printf("initialize %s\n", class_getName(self));
}

+ (id)shapeWithSides:(int)n
{
    return [[[self alloc] initWithSides:n] autorelease];
}

- (id)initWithSides:(int)n
{
    if ((self = [super init])) {
        sides = n;
        scale = 1.5f;
        weight = 2.25;
        name = [[NSString alloc] initWithFormat:@"shape%d", n];
    }
    return self;
}

- (void)dealloc
{
    printf("dealloc %s\n", [name UTF8String]);
    [name release];
    [super dealloc];
}

- (NSString *)description
{
    return [NSString stringWithFormat:@"<%@ sides=%d>", NSStringFromClass([self class]), sides];
}

- (int)sides
{
    return sides;
}

- (float)scale
{
    return scale;
}

- (double)area
{
    return sides * weight;
}

- (NSRect)bounds
{
    return NSMakeRect(1, 2, sides * scale, weight);
}

- (NSPoint)center
{
    return NSMakePoint(sides / 2.0f, scale);
}

- (NSSize)extent
{
    return NSMakeSize(scale * 2, sides);
}

- (void)setScale:(float)s weight:(double)w
{
    scale = s;
    weight = w;
}

- (long long)big:(long long)v
{
    return v * 3;
}

- (NSString *)name
{
    return name;
}
@end

@implementation Shape (Extras)
- (int)doubled
{
    return sides * 2;
}
@end

@implementation Square
- (double)area
{
    return [super area] + 100;
}

- (NSString *)kind
{
    return @"square";
}
@end

static int added_method(id self, SEL _cmd, int x)
{
    return [self sides] + x;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    printf("load %d\n", load_count);
    Square *sq = [[Square alloc] initWithSides:4];
    Shape *tri = [Shape shapeWithSides:3];
    printf("sides %d %d\n", [sq sides], [tri sides]);
    printf("scale %.2f area %.2f %.2f\n", [sq scale], [sq area], [tri area]);
    NSRect b = [sq bounds];
    printf("bounds %.1f %.1f %.1f %.1f\n", b.origin.x, b.origin.y, b.size.width, b.size.height);
    NSPoint p = [sq center];
    NSSize e = [tri extent];
    printf("center %.1f %.1f extent %.1f %.1f\n", p.x, p.y, e.width, e.height);
    [tri setScale:0.5f weight:10.125];
    printf("after set %.2f %.3f big %lld\n", [tri scale], [tri area], [tri big:5000000000LL]);
    printf("doubled %d kind %s name %s\n", [sq doubled], [[sq kind] UTF8String], [[sq name] UTF8String]);
    printf("description %s / %s\n", [[sq description] UTF8String], [[NSString stringWithFormat:@"%@", tri] UTF8String]);
    printf("class %s super %s meta %d\n", object_getClassName(sq), class_getName(class_getSuperclass([sq class])),
           (int)class_isMetaClass(object_getClass([Square class])));
    printf("kind %d %d %d member %d\n", (int)[sq isKindOfClass:[Shape class]], (int)[sq isKindOfClass:[NSObject class]],
           (int)[tri isKindOfClass:[Square class]], (int)[sq isMemberOfClass:[Shape class]]);
    printf("responds %d %d %d instances %d\n", (int)[sq respondsToSelector:@selector(kind)],
           (int)[tri respondsToSelector:@selector(kind)], (int)[tri respondsToSelector:@selector(doubled)],
           (int)[Square instancesRespondToSelector:@selector(area)]);
    printf("selectors %d %d %s %s\n", @selector(area) == NSSelectorFromString(@"area"),
           sel_registerName("sides") == @selector(sides), sel_getName(@selector(setScale:weight:)),
           [NSStringFromSelector(@selector(bounds)) UTF8String]);
    printf("lookup %s %d\n", [NSStringFromClass(NSClassFromString(@"Square")) UTF8String],
           objc_getClass("Square") == [Square class]);
    printf("perform %d %s\n", (int)(long)[sq performSelector:@selector(sides)] == 4,
           [[[sq performSelector:@selector(kind)] uppercaseString] UTF8String]);
    int (*imp)(id, SEL) = (int (*)(id, SEL))[tri methodForSelector:@selector(doubled)];
    Method m = class_getInstanceMethod([Shape class], @selector(sides));
    int (*imp2)(id, SEL) = (int (*)(id, SEL))method_getImplementation(m);
    printf("imp %d %d types %d\n", imp(tri, @selector(doubled)), imp2(sq, @selector(sides)), method_getTypeEncoding(m)[0] == 'i');
    class_addMethod([Shape class], sel_registerName("plus:"), (IMP)added_method, "i12@0:4i8");
    printf("added %d %d\n", (int)[tri respondsToSelector:sel_registerName("plus:")],
           ((int (*)(id, SEL, int))objc_msgSend)(sq, sel_registerName("plus:"), 10));
    Method ma = class_getInstanceMethod([Shape class], @selector(sides));
    Method mb = class_getInstanceMethod([Shape class], @selector(doubled));
    method_exchangeImplementations(ma, mb);
    printf("exchanged %d %d\n", [tri sides], [tri doubled]);
    method_exchangeImplementations(ma, mb);
    printf("retain %lu\n", (unsigned long)[sq retainCount]);
    [sq retain];
    printf("retain %lu\n", (unsigned long)[sq retainCount]);
    [sq release];
    [sq release];
    printf("draining\n");
    [pool release];
    printf("done\n");
    return 0;
}
