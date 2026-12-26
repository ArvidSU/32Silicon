// Observed setters with structures: wide members, a large structure, two observers, keys observed one at a time,
// manual notification, a subclass, and a setter that raises. Then setters named _set..., arrays of arrays and a long
// double in a structure, a program's own methods named _original_..., observers added and removed while being told,
// and large structures in an invocation.
#import <Foundation/Foundation.h>

typedef struct { float scale; double time; long long frame; } Sample;
typedef struct { double m[16]; } Matrix;

@interface Shape : NSObject {
    NSPoint position;
    Sample sample;
    Sample quiet;
    Matrix matrix;
    double length;
}
@end
@implementation Shape
+ (BOOL)automaticallyNotifiesObserversForKey:(NSString *)key
{
    if ([key isEqualToString:@"quiet"]) return NO;
    return [super automaticallyNotifiesObserversForKey:key];
}
- (NSPoint)position { return position; }
- (void)setPosition:(NSPoint)p
{
    if (p.x < 0) [NSException raise:@"Negative" format:@"x"];
    position = p;
    printf("position %g %g\n", p.x, p.y);
}
- (Sample)sample { return sample; }
- (void)setSample:(Sample)s { sample = s; printf("sample %g %.10g %lld\n", s.scale, s.time, s.frame); }
- (Sample)quiet { return quiet; }
- (void)setQuiet:(Sample)s { quiet = s; printf("quiet %g %.10g %lld\n", s.scale, s.time, s.frame); }
- (Matrix)matrix { return matrix; }
- (void)setMatrix:(Matrix)m { matrix = m; printf("matrix %g %g\n", m.m[0], m.m[15]); }
- (double)length { return length; }
- (void)setLength:(double)l { length = l; printf("length %.10g\n", l); }
@end

@interface Child : Shape
@end
@implementation Child
- (void)setSample:(Sample)s { printf("child\n"); [super setSample:s]; }
@end

@interface Watcher : NSObject {
@public
    const char *name;
}
@end
@implementation Watcher
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
    printf("%s observed %s", name, [path UTF8String]);
    if ([path isEqualToString:@"position"]) {
        NSPoint p = [[change objectForKey:NSKeyValueChangeNewKey] pointValue];
        printf(" %g %g", p.x, p.y);
    }
    printf("\n");
}
@end

static void change(Shape *shape, double by)
{
    Sample s = {by, by + 0.000001, 5000000000LL + (long long)by};
    Matrix m = {{by, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, by + 1}};
    [shape setPosition:NSMakePoint(by, 2)];
    [shape setSample:s];
    [shape setQuiet:s];
    [shape setMatrix:m];
    [shape setLength:by + 0.000001];
    printf("now %g %.10g %lld %g %.10g\n", [shape position].x, [shape sample].time, [shape sample].frame,
           [shape matrix].m[15], [shape length]);
}

typedef struct { short v[3]; const char *name; } Named;

// the types that observing has setters of its own for, and ones it passes through as integers
@interface Plain : NSObject {
    NSSize size;
    CGPoint anchor;
    NSRect frame;
    NSRange range;
    Named named;
    float ratio;
    int count;
    long long total;
    BOOL on;
    const char *text;
    SEL action;
}
@end
@implementation Plain
- (NSSize)size { return size; }
- (void)setSize:(NSSize)v { size = v; printf("size %g %g\n", v.width, v.height); }
- (CGPoint)anchor { return anchor; }
- (void)setAnchor:(CGPoint)v { anchor = v; printf("anchor %g %g\n", v.x, v.y); }
- (NSRect)frame { return frame; }
- (void)setFrame:(NSRect)v { frame = v; printf("frame %g %g\n", v.origin.y, v.size.height); }
- (NSRange)range { return range; }
- (void)setRange:(NSRange)v { range = v; printf("range %u %u\n", (unsigned)v.location, (unsigned)v.length); }
- (Named)named { return named; }
- (void)setNamed:(Named)v { named = v; printf("named %d %s\n", v.v[2], v.name); }
- (float)ratio { return ratio; }
- (void)setRatio:(float)v { ratio = v; printf("ratio %g\n", v); }
- (int)count { return count; }
- (void)setCount:(int)v { count = v; printf("count %d\n", v); }
- (long long)total { return total; }
- (void)setTotal:(long long)v { total = v; printf("total %lld\n", v); }
- (BOOL)on { return on; }
- (void)setOn:(BOOL)v { on = v; printf("on %d\n", v); }
- (const char *)text { return text; }
- (void)setText:(const char *)v { text = v; printf("text %s\n", v); }
- (SEL)action { return action; }
- (void)setAction:(SEL)v { action = v; printf("action %s\n", sel_getName(v)); }
@end

static void plain(void)
{
    Plain *p = [[Plain alloc] init];
    Watcher *watcher = [[Watcher alloc] init];
    watcher->name = "plain";
    NSArray *keys = [NSArray arrayWithObjects:@"size", @"anchor", @"frame", @"range", @"named", @"ratio", @"count", @"total", @"on",
                                              @"text", @"action", nil];
    for (NSString *key in keys) [p addObserver:watcher forKeyPath:key options:0 context:NULL];
    Named n = {{1, 2, 3}, "three"};
    [p setSize:NSMakeSize(3, 4)];
    [p setAnchor:CGPointMake(7, 8)];
    [p setFrame:NSMakeRect(1, 2, 3, 4)];
    [p setRange:NSMakeRange(5, 6)];
    [p setNamed:n];
    [p setRatio:0.25f];
    [p setCount:-7];
    [p setTotal:-5000000000LL];
    [p setOn:YES];
    [p setText:"words"];
    [p setAction:@selector(description)];
    [p setValue:[NSNumber numberWithFloat:0.5f] forKey:@"ratio"];
    for (NSString *key in keys) [p removeObserver:watcher forKeyPath:key];
    [p release];
    [watcher release];
}

typedef struct { float m[2][2]; } Grid;
typedef struct { long double v; } Long;

@interface Extra : NSObject {
    Named under;
    Named spot;
    Grid grid;
    Long lng;
}
@end
@implementation Extra
- (Named)under { return under; }
- (void)_setUnder:(Named)v { under = v; printf("under %d %s\n", v.v[2], v.name); }
- (Named)spot { return spot; }
- (void)setSpot:(Named)v { spot = v; printf("spot %d %s\n", v.v[2], v.name); }
- (void)_original_setSpot:(Named)v { printf("own original %s\n", v.name); }
- (Grid)grid { return grid; }
- (void)setGrid:(Grid)v { grid = v; printf("grid %g %g\n", v.m[0][1], v.m[1][1]); }
- (Long)lng { return lng; }
- (void)setLng:(Long)v { lng = v; printf("lng %g\n", (double)v.v); }
- (void)bump:(Named)v { printf("bump %s\n", v.name); }
- (double)sum:(Matrix)a and:(Matrix)b { return a.m[0] + a.m[15] + b.m[0] + b.m[15]; }
- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel
{
    if (sel == @selector(_original_bump:)) sel = @selector(bump:);
    return [super methodSignatureForSelector:sel];
}
- (void)forwardInvocation:(NSInvocation *)invocation
{
    printf("forwarded %s\n", sel_getName([invocation selector]));
}
@end

// adds an observer while being told of a change, and later removes itself
@interface Changer : NSObject {
@public
    int stage;
}
@end
@implementation Changer
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
    printf("changer observed %s\n", [path UTF8String]);
    ++stage;
    if (stage == 1) {
        Grid g = {{{5, 6}, {7, 8}}};
        [object addObserver:self forKeyPath:@"grid" options:0 context:NULL];
        [object setGrid:g];
    } else if (stage == 8) {
        [object removeObserver:self forKeyPath:@"spot"];
        [object removeObserver:self forKeyPath:@"grid"];
    }
}
@end

static void extra(void)
{
    Extra *e = [[Extra alloc] init];
    Changer *changer = [[Changer alloc] init];
    Named n = {{1, 2, 3}, "three"};
    Grid g = {{{1, 2}, {3, 4}}};
    Long l = {2.5L};
    Matrix a = {{1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2}}, b = {{3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4}};
    NSValue *named = [NSValue valueWithBytes:&n objCType:@encode(Named)];
    [e _original_setSpot:n];
    [(id)e _original_bump:n];
    [e setValue:named forKey:@"under"];
    [e setValue:[NSValue valueWithBytes:&g objCType:@encode(Grid)] forKey:@"grid"];
    NSArray *keys = [NSArray arrayWithObjects:@"under", @"spot", @"lng", nil];
    for (NSString *key in keys) [e addObserver:changer forKeyPath:key options:0 context:NULL];
    [e _setUnder:n];
    [e setValue:named forKey:@"under"];
    [e setSpot:n];
    [e setValue:named forKey:@"spot"];
    [e setLng:l];
    [e setGrid:g];
    [(id)e _original_bump:n];
    [e setSpot:n];
    [e setGrid:g];
    [e removeObserver:changer forKeyPath:@"under"];
    [e removeObserver:changer forKeyPath:@"lng"];
    [e _setUnder:n];
    [e _original_setSpot:n];
    NSInvocation *invocation = [NSInvocation invocationWithMethodSignature:[e methodSignatureForSelector:@selector(sum:and:)]];
    [invocation setTarget:e];
    [invocation setSelector:@selector(sum:and:)];
    [invocation setArgument:&a atIndex:2];
    [invocation setArgument:&b atIndex:3];
    [invocation invoke];
    double sum = 0;
    [invocation getReturnValue:&sum];
    printf("sum %g\n", sum);
    [e release];
    [changer release];
}

static void add(Shape *shape, Watcher *watcher, NSString *key)
{
    [shape addObserver:watcher forKeyPath:key options:NSKeyValueObservingOptionNew context:NULL];
}

static void run(Shape *shape)
{
    Watcher *first = [[Watcher alloc] init], *second = [[Watcher alloc] init];
    first->name = "first";
    second->name = "second";
    add(shape, first, @"position");
    change(shape, 1);
    for (NSString *key in [NSArray arrayWithObjects:@"sample", @"quiet", @"matrix", @"length", nil]) add(shape, first, key);
    add(shape, second, @"sample");
    change(shape, 2);
    [shape setValue:[NSValue valueWithPoint:NSMakePoint(3, 4)] forKey:@"position"];
    [shape removeObserver:first forKeyPath:@"sample"];
    change(shape, 3);
    @try {
        [shape setPosition:NSMakePoint(-1, 0)];
    } @catch (NSException *e) {
        printf("raised %s\n", [[e name] UTF8String]);
    }
    @try {
        [shape setValue:[NSValue valueWithPoint:NSMakePoint(-1, 0)] forKey:@"position"];
    } @catch (NSException *e) {
        printf("raised %s\n", [[e name] UTF8String]);
    }
    [shape setPosition:NSMakePoint(8, 9)];
    [shape removeObserver:second forKeyPath:@"sample"];
    for (NSString *key in [NSArray arrayWithObjects:@"position", @"quiet", @"matrix", @"length", nil])
        [shape removeObserver:first forKeyPath:key];
    change(shape, 4);
    [first release];
    [second release];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Shape *shape = [[Shape alloc] init];
    run(shape);
    [shape release];
    Child *child = [[Child alloc] init];
    run(child);
    [child release];
    plain();
    extra();
    [pool drain];
    return 0;
}
