#import <Foundation/Foundation.h>

@interface Item : NSObject {
@public
    int count;
    float speed;
    double weight;
    BOOL ready;
    char letter;
    unsigned char byte;
    short small;
    unsigned short word;
    unsigned int plain;
    long long big;
    unsigned long long huge;
    NSString *label;
    NSRect box;
    NSPoint place;
    NSSize size;
    NSRange range;
    int _both, both;
    int _isHidden;
    int isOpen;
    void *pointer;
    struct { int a, b; } odd;
    int watched;
}
@end
@implementation Item
- (void)setNilValueForKey:(NSString *)key { printf("nil for %s\n", [key UTF8String]); }
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
    printf("observed %s %s -> %s\n", [path UTF8String], [[[change objectForKey:NSKeyValueChangeOldKey] description] UTF8String],
           [[[change objectForKey:NSKeyValueChangeNewKey] description] UTF8String]);
}
@end
@interface Closed : NSObject { int hidden; }
@end
@implementation Closed
+ (BOOL)accessInstanceVariablesDirectly { return NO; }
@end
@interface Tracker : NSObject
@end
@implementation Tracker
- (void)dealloc { printf("tracker gone\n"); [super dealloc]; }
@end

static void show(id object, NSString *key)
{
    @try {
        id value = [object valueForKey:key];
        printf("%s = %s", [key UTF8String], [[value description] UTF8String]);
        if ([value isKindOfClass:[NSValue class]]) printf(" (%s)", [value objCType]);
        printf("\n");
    } @catch (NSException *e) {
        printf("%s raises %s\n", [key UTF8String], [[e name] UTF8String]);
    }
}
static void put(id object, id value, NSString *key)
{
    @try {
        [object setValue:value forKey:key];
    } @catch (NSException *e) {
        printf("setting %s raises %s\n", [key UTF8String], [[e name] UTF8String]);
    }
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    Item *item = [Item new];
    NSNumber *n = [NSNumber numberWithDouble:-3.75];
    NSArray *keys = [NSArray arrayWithObjects:@"count", @"speed", @"weight", @"ready", @"letter", @"small", @"big", nil];
    for (NSString *key in keys) {
        put(item, n, key);
        show(item, key);
    }
    n = [NSNumber numberWithUnsignedLongLong:200];
    for (NSString *key in [NSArray arrayWithObjects:@"byte", @"word", @"plain", @"huge", nil]) {
        put(item, n, key);
        show(item, key);
    }
    printf("direct %d %g %g %d %d %d %u %u %llu\n", item->count, item->speed, item->weight, item->letter, item->small, item->byte, item->word, item->plain, item->huge);
    put(item, @"17", @"count");
    printf("from text %d\n", item->count);
    put(item, [NSValue valueWithRect:NSMakeRect(1, 2, 3, 4)], @"box");
    put(item, [NSValue valueWithPoint:NSMakePoint(5, 6)], @"place");
    put(item, [NSValue valueWithSize:NSMakeSize(7, 8)], @"size");
    put(item, [NSValue valueWithRange:NSMakeRange(9, 10)], @"range");
    show(item, @"box");
    show(item, @"place");
    show(item, @"size");
    show(item, @"range");
    printf("structs %g %g %g %u\n", item->box.size.height, item->place.y, item->size.width, item->range.length);
    put(item, [NSNumber numberWithInt:3], @"both");
    put(item, [NSNumber numberWithInt:4], @"hidden");
    put(item, [NSNumber numberWithInt:5], @"open");
    printf("search order %d %d %d %d\n", item->_both, item->both, item->_isHidden, item->isOpen);
    show(item, @"both");
    show(item, @"hidden");
    show(item, @"open");
    put(item, nil, @"count");
    put(item, nil, @"label");
    show(item, @"pointer");
    show(item, @"missing");
    put(item, [NSNumber numberWithInt:1], @"missing");
    put(item, [NSNumber numberWithInt:1], @"pointer");
    Closed *closed = [Closed new];
    show(closed, @"hidden");
    put(closed, [NSNumber numberWithInt:1], @"hidden");

    Tracker *tracker = [Tracker new];
    printf("retain %u", (unsigned)[tracker retainCount]);
    [item setValue:tracker forKey:@"label"];
    printf(" kept %u\n", (unsigned)[tracker retainCount]);
    [tracker release];
    printf("still there\n");
    [item setValue:@"text" forKey:@"label"];
    printf("replaced by %s\n", [item->label UTF8String]);

    [item addObserver:item forKeyPath:@"watched" options:NSKeyValueObservingOptionNew | NSKeyValueObservingOptionOld context:NULL];
    [item setValue:[NSNumber numberWithInt:8] forKey:@"watched"];
    item->watched = 9;
    [item setValue:[NSNumber numberWithInt:10] forKeyPath:@"watched"];
    [item removeObserver:item forKeyPath:@"watched"];
    NSDictionary *many = [item dictionaryWithValuesForKeys:[NSArray arrayWithObjects:@"count", @"watched", @"label", nil]];
    printf("many %d %d %s\n", [[many objectForKey:@"count"] intValue], [[many objectForKey:@"watched"] intValue], [[many objectForKey:@"label"] UTF8String]);
    [item setValuesForKeysWithDictionary:[NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithInt:77], @"count", @"new", @"label", nil]];
    printf("set many %d %s\n", item->count, [item->label UTF8String]);
    [pool drain];
    return 0;
}
