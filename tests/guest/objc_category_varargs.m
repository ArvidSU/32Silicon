// A method the program adds to NSObject takes variable arguments, and is sent to objects of the program's own classes.
#import <Foundation/Foundation.h>
#include <stdarg.h>
#include <stdio.h>

@interface NSObject (Sums)
- (int)sum:(int)count, ...;
+ (int)classSum:(int)count, ...;
- (NSString *)name;
@end
@implementation NSObject (Sums)
static int add(int count, va_list list)
{
    int total = 0;
    while (count--) total += va_arg(list, int);
    return total;
}
- (int)sum:(int)count, ...
{
    va_list list;
    va_start(list, count);
    int total = add(count, list);
    va_end(list);
    return total;
}
+ (int)classSum:(int)count, ...
{
    va_list list;
    va_start(list, count);
    int total = add(count, list);
    va_end(list);
    return total;
}
- (NSString *)name { return @"category"; }
@end

@interface Base : NSObject {
    int value;
}
@property int value;
@end
@implementation Base
@synthesize value;
@end

@interface Derived : Base
@end
@implementation Derived
- (int)sum:(int)count, ... { return 1000 + [super sum:3, 1, 2, 3]; }
@end

@interface Worker : NSThread
@end
@implementation Worker
@end

@interface Watcher : NSObject
@end
@implementation Watcher
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
    printf("changed %s\n", [path UTF8String]);
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Base *base = [[Base alloc] init];
    Watcher *watcher = [[Watcher alloc] init];
    printf("host object %d\n", [[[[NSObject alloc] init] autorelease] sum:3, 10, 20, 30]);
    printf("own object %d\n", [base sum:4, 1, 2, 3, 4]);
    printf("again %d\n", [base sum:2, 50, 60]);
    [base addObserver:watcher forKeyPath:@"value" options:0 context:NULL];
    printf("observed %d\n", [base sum:3, 7, 8, 9]);
    base.value = 5;
    [base removeObserver:watcher forKeyPath:@"value"];
    printf("no longer observed %d\n", [base sum:3, 7, 8, 9]);
    printf("super %d\n", [[[[Derived alloc] init] autorelease] sum:0]);
    printf("class %d\n", [Base classSum:3, 4, 5, 6]);
    printf("instance method on a class %d\n", [(id)[Base class] sum:3, 4, 5, 7]);
    Worker *worker = [[[Worker alloc] init] autorelease];
    [worker setName:@"thread"];
    printf("names %s %s\n", [[base name] UTF8String], [[worker name] UTF8String]);
    [watcher release];
    [base release];
    [pool drain];
    return 0;
}
