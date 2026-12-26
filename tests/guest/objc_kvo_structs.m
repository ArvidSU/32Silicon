// Setters with structures, plain and observed. Protocols of today's macOS have a setPosition: and a setViewport:
// with other structures.
#import <Foundation/Foundation.h>

typedef struct { float x, y, z; } Triple;
typedef struct { int a; float b; } Mixed;

@interface Shape : NSObject {
    NSPoint position;
    NSRect viewport;
    Triple triple;
    Mixed mixed;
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
- (Triple)triple { return triple; }
- (void)setTriple:(Triple)t { triple = t; printf("triple %g %g %g\n", t.x, t.y, t.z); }
- (Mixed)mixed { return mixed; }
- (void)setMixed:(Mixed)m { mixed = m; printf("mixed %d %g\n", m.a, m.b); }
@end

@interface Watcher : NSObject
@end
@implementation Watcher
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
    printf("observed %s\n", [path UTF8String]);
}
@end

static void change(Shape *shape, float by)
{
    Triple t = {by, by + 1, by + 2};
    Mixed m = {(int)by, by / 4};
    @try {
        [shape setValue:[NSValue valueWithPoint:NSMakePoint(by, 2)] forKey:@"position"];
        [shape setValue:[NSValue valueWithRect:NSMakeRect(by, 2, 640, 400)] forKey:@"viewport"];
        [shape setPosition:NSMakePoint(by, 5)];
        [shape setViewport:NSMakeRect(by, 5, 320, 200)];
        [shape setTriple:t];
        [shape setMixed:m];
    } @catch (NSException *e) {
        printf("%s\n", [[e name] UTF8String]);
    }
    printf("now %g %g %g %g %g\n", [shape position].x, [shape viewport].size.width, [shape viewport].size.height,
           [shape triple].z, [shape mixed].b);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Shape *shape = [[Shape alloc] init];
    Watcher *watcher = [[Watcher alloc] init];
    NSArray *keys = [NSArray arrayWithObjects:@"position", @"viewport", @"triple", @"mixed", nil];
    change(shape, 1);
    for (NSString *key in keys) [shape addObserver:watcher forKeyPath:key options:0 context:NULL];
    change(shape, 7);
    for (NSString *key in keys) [shape removeObserver:watcher forKeyPath:key];
    change(shape, 3);
    [watcher release];
    [shape release];
    [pool drain];
    return 0;
}
