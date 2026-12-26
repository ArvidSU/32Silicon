#import <Foundation/Foundation.h>
#include <stdio.h>

@interface NSString (GuestReplace)
- (NSString *)stringByReplacingRange:(NSRange)range with:(NSString *)text;
- (int)guestLength;
@end

@implementation NSString (GuestReplace)
- (NSString *)stringByReplacingRange:(NSRange)range with:(NSString *)text
{
    NSMutableString *copy = [NSMutableString stringWithString:self];
    [copy replaceCharactersInRange:range withString:text];
    return copy;
}

- (int)guestLength
{
    return (int)[self length] * 10;
}
@end

@interface NSObject (GuestTag)
+ (NSString *)guestTag;
- (id)guestSelf;
@end

@implementation NSObject (GuestTag)
+ (NSString *)guestTag
{
    return [NSString stringWithFormat:@"tag:%@", NSStringFromClass(self)];
}

- (id)guestSelf
{
    return self;
}
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *s = [NSString stringWithFormat:@"hello %@", @"world"];
    printf("replace %s\n", [[s stringByReplacingRange:NSMakeRange(0, 5) with:@"HELLO"] UTF8String]);
    printf("length %d via perform %d\n", [s guestLength],
           (int)(long)[s performSelector:@selector(guestLength)]);
    printf("responds %d %d\n", (int)[s respondsToSelector:@selector(guestLength)],
           (int)[@"x" respondsToSelector:@selector(stringByReplacingRange:with:)]);
    printf("class tag %s %s\n", [[NSArray guestTag] UTF8String], [[NSString guestTag] UTF8String]);
    NSNumber *n = [NSNumber numberWithInt:3];
    printf("self %d %d\n", [n guestSelf] == n, [[NSArray arrayWithObject:n] valueForKey:@"guestSelf"] != nil);
    [pool release];
    return 0;
}
