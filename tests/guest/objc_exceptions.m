#import <Foundation/Foundation.h>
#include <stdio.h>

@interface Thrower : NSObject
- (void)throwCustom:(int)n;
- (int)guarded:(NSArray *)array;
@end

@interface MyError : NSException
@end

@implementation MyError
@end

@implementation Thrower
- (void)throwCustom:(int)n
{
    @throw [MyError exceptionWithName:@"MyError" reason:[NSString stringWithFormat:@"custom %d", n] userInfo:nil];
}

- (int)guarded:(NSArray *)array
{
    @try {
        return [[array objectAtIndex:5] intValue];
    } @catch (NSException *e) {
        printf("guarded caught %s\n", [[e name] UTF8String]);
        return -1;
    } @finally {
        printf("guarded finally\n");
    }
    return 0;
}
@end

static int depth(int n)
{
    if (n < 0) return -1;
    if (n == 0) [NSException raise:@"Deep" format:@"depth reached %d", 3];
    return depth(n - 1) + 1;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Thrower *t = [[[Thrower alloc] init] autorelease];
    NSArray *array = [NSArray arrayWithObjects:@"a", @"b", nil];
    @try {
        [array objectAtIndex:9];
        printf("not reached\n");
    } @catch (NSException *e) {
        printf("host exception %s\n", [[e name] UTF8String]);
    }
    @try {
        [t throwCustom:7];
    } @catch (MyError *e) {
        printf("custom %s: %s kind %d\n", [[e name] UTF8String], [[e reason] UTF8String],
               (int)[e isKindOfClass:[NSException class]]);
    } @catch (NSException *e) {
        printf("wrong handler\n");
    }
    printf("guarded result %d\n", [t guarded:array]);
    @try {
        @try {
            depth(3);
        } @finally {
            printf("inner finally\n");
        }
    } @catch (NSException *e) {
        printf("outer %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
    }
    @try {
        @try {
            [NSException raise:NSInvalidArgumentException format:@"first"];
        } @catch (NSException *e) {
            printf("rethrowing %s\n", [[e reason] UTF8String]);
            @throw;
        }
    } @catch (id e) {
        printf("rethrown %s\n", [[e reason] UTF8String]);
    }
    @synchronized(t) {
        printf("synchronized\n");
    }
    @try {
        [t performSelector:@selector(missingSelector)];
    } @catch (NSException *e) {
        printf("unrecognized %s\n", [[e name] UTF8String]);
    }
    [pool release];
    printf("done\n");
    return 0;
}
