#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

@interface Counter : NSObject {
    unsigned value;
}
- (unsigned)tick;
- (unsigned)add:(unsigned)amount;
@end

@implementation Counter
- (unsigned)tick { return ++value; }
- (unsigned)add:(unsigned)amount { return value += amount; }
@end

@interface Child : Counter
@end

@implementation Child
- (unsigned)tick { return [super tick] + 1; }
@end

static void report(const char *name, clock_t start, unsigned calls)
{
    double ns = (double)(clock() - start) / CLOCKS_PER_SEC * 1e9 / calls;
    printf("%s: %.1f ns/call\n", name, ns);
}

int main(int argc, char **argv)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    unsigned scale = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    unsigned n = 500000 * scale;
    unsigned long sum = 0;

    Counter *counter = [[Counter alloc] init];
    clock_t t = clock();
    for (unsigned i = 0; i < n; ++i) sum += [counter tick];
    report("guest message", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += [counter add:i];
    report("guest message with argument", t, n);

    Child *child = [[Child alloc] init];
    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += [child tick];
    report("guest message to super", t, n);

    NSString *text = [NSString stringWithUTF8String:"hello, bridge"];
    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += [text length];
    report("host message", t, n);

    t = clock();
    for (unsigned i = 0; i < n / 5; ++i) {
        NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
        sum += [[NSNumber numberWithUnsignedInt:i] unsignedIntValue];
        [inner release];
    }
    report("host object create and release", t, n / 5);

    NSMutableArray *array = [NSMutableArray array];
    for (unsigned i = 0; i < 64; ++i) [array addObject:counter];
    t = clock();
    for (unsigned i = 0; i < n / 5; ++i) sum += [[array objectAtIndex:i & 63] tick];
    report("host collection of guest objects", t, n / 5);

    t = clock();
    for (unsigned i = 0; i < n / 320; ++i) [array makeObjectsPerformSelector:@selector(tick)];
    report("host calls guest method", t, n / 320 * 64);

    t = clock();
    for (unsigned i = 0; i < n / 5; ++i) {
        NSObject *object = [[NSObject alloc] init];
        sum += (unsigned long)[object retain];
        [object release];
        [object release];
    }
    report("host object alloc, retain and release", t, n / 5);

    [child release];
    [counter release];
    printf("sum %lu\n", sum);
    [pool release];
    return 0;
}
