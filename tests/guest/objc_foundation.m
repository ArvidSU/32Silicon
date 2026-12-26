#import <Foundation/Foundation.h>
#include <stdio.h>

@interface Item : NSObject {
    int value;
    float scale;
    NSRect rect;
    id note;
}
- (id)initWithValue:(int)v;
- (int)value;
- (NSComparisonResult)compare:(Item *)other;
- (float)scale;
- (void)setScale:(float)s;
- (NSRect)rect;
- (void)setRect:(NSRect)r;
- (void)heard:(NSNotification *)n;
- (void)later:(id)arg;
@end

@implementation Item
- (id)initWithValue:(int)v
{
    if ((self = [super init])) {
        value = v;
        scale = 1;
    }
    return self;
}

- (void)dealloc
{
    printf("dealloc item %d\n", value);
    [super dealloc];
}

- (int)value
{
    return value;
}

- (NSComparisonResult)compare:(Item *)other
{
    if (value < [other value]) return NSOrderedAscending;
    return value > [other value] ? NSOrderedDescending : NSOrderedSame;
}

- (NSString *)description
{
    return [NSString stringWithFormat:@"item%d", value];
}

- (BOOL)isEqual:(id)other
{
    return [other isKindOfClass:[Item class]] && [(Item *)other value] == value;
}

- (NSUInteger)hash
{
    return (NSUInteger)value;
}

- (float)scale
{
    return scale;
}

- (void)setScale:(float)s
{
    scale = s;
}

- (NSRect)rect
{
    return rect;
}

- (void)setRect:(NSRect)r
{
    rect = r;
}

- (void)heard:(NSNotification *)n
{
    printf("heard %s from %s\n", [[n name] UTF8String], [[[n object] description] UTF8String]);
}

- (void)later:(id)arg
{
    printf("later %s\n", [[arg description] UTF8String]);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *s = [NSString stringWithFormat:@"%@ %d %.2f %s %C %x", @"fmt", 42, 3.5, "cstr", (unichar)0x41, 255];
    printf("format [%s] length %lu\n", [s UTF8String], (unsigned long)[s length]);
    NSRange r = [s rangeOfString:@"42"];
    printf("range %lu %lu\n", (unsigned long)r.location, (unsigned long)r.length);
    printf("substring %s upper %s\n", [[s substringFromIndex:4] UTF8String], [[@"abc" uppercaseString] UTF8String]);
    printf("compare %d %d\n", (int)[@"a" compare:@"b"], (int)[@"same" isEqualToString:@"same"]);
    NSNumber *n = [NSNumber numberWithInt:7];
    NSNumber *big = [NSNumber numberWithLongLong:123456789012LL];
    NSNumber *d = [NSNumber numberWithDouble:2.5];
    printf("numbers %d %lld %.2f %.2f %ld\n", [n intValue], [big longLongValue], [d doubleValue], [d floatValue],
           (long)[n integerValue]);
    Item *a = [[[Item alloc] initWithValue:3] autorelease];
    Item *b = [[[Item alloc] initWithValue:1] autorelease];
    Item *c = [[[Item alloc] initWithValue:2] autorelease];
    NSArray *items = [NSArray arrayWithObjects:a, b, c, nil];
    NSArray *sorted = [items sortedArrayUsingSelector:@selector(compare:)];
    printf("sorted %s count %lu\n", [[sorted componentsJoinedByString:@","] UTF8String], (unsigned long)[sorted count]);
    int total = 0;
    for (Item *i in sorted) total = total * 10 + [i value];
    printf("enumerated %d\n", total);
    printf("index %lu contains %d\n", (unsigned long)[items indexOfObject:[[[Item alloc] initWithValue:2] autorelease]],
           (int)[items containsObject:b]);
    NSDictionary *dict = [NSDictionary dictionaryWithObjectsAndKeys:@"one", @"k1", a, @"k2", nil];
    printf("dict %s %s %lu\n", [[dict objectForKey:@"k1"] UTF8String], [[[dict objectForKey:@"k2"] description] UTF8String],
           (unsigned long)[dict count]);
    NSMutableDictionary *byItem = [NSMutableDictionary dictionary];
    [byItem setObject:@"found" forKey:@"x"];
    NSMutableArray *list = [NSMutableArray array];
    for (int k = 0; k < 5; ++k) [list addObject:[NSNumber numberWithInt:k * k]];
    [list removeObjectAtIndex:0];
    printf("list %s\n", [[list description] UTF8String] ? [[list componentsJoinedByString:@" "] UTF8String] : "");
    const char bytes[] = "hello bytes";
    NSData *data = [NSData dataWithBytes:bytes length:sizeof(bytes)];
    printf("data %lu %s\n", (unsigned long)[data length], (const char *)[data bytes]);
    [a setValue:[NSNumber numberWithFloat:2.5f] forKey:@"scale"];
    [a setValue:[NSValue valueWithRect:NSMakeRect(1, 2, 3, 4)] forKey:@"rect"];
    NSRect got = [[a valueForKey:@"rect"] rectValue];
    printf("kvc %.1f %.1f %.1f %.1f %.1f %d\n", [[a valueForKey:@"scale"] floatValue], got.origin.x, got.origin.y,
           got.size.width, got.size.height, [[a valueForKey:@"value"] intValue]);
    [[NSNotificationCenter defaultCenter] addObserver:b selector:@selector(heard:) name:@"Ping" object:nil];
    [[NSNotificationCenter defaultCenter] postNotificationName:@"Ping" object:c];
    [[NSNotificationCenter defaultCenter] removeObserver:b];
    [b performSelector:@selector(later:) withObject:@"arg" afterDelay:0.01];
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
    printf("perform %s\n", [[[a performSelector:@selector(description)] description] UTF8String]);
    NSSet *set = [NSSet setWithObjects:a, b, nil];
    printf("set %lu member %d\n", (unsigned long)[set count], (int)[set containsObject:a]);
    printf("draining\n");
    [pool release];
    printf("done\n");
    return 0;
}
