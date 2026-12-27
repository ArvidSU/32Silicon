// sdk: 10.6
// A method whose argument points to a structure with a very long type description, called by the system.
#import <Foundation/Foundation.h>
#include <stdio.h>

struct corner { int horizontal; float vertical; char name[8]; void *owner; };
struct side { struct corner first, second, third, fourth, fifth, sixth; };
struct body { struct side top, bottom, left, right, front, back, inner, outer, upper, lower; int marker; };

@interface Holder : NSObject
- (float)scale:(float)value with:(struct body *)body;
- (void)note:(NSNotification *)note;
@end

@implementation Holder
- (float)scale:(float)value with:(struct body *)body { return value * body->marker; }
- (void)note:(NSNotification *)note { printf("noted %s\n", [[note name] UTF8String]); }
@end

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    static struct body body = {.marker = 6};
    printf("description longer than 1024: %d\n", strlen(@encode(struct body *)) > 1024);
    Holder *holder = [[Holder alloc] init];
    SEL sel = @selector(scale:with:);
    @try {
        NSInvocation *call = [NSInvocation invocationWithMethodSignature:[holder methodSignatureForSelector:sel]];
        float value = 1.5f, result = 0;
        struct body *pointer = &body;
        [call setTarget:holder];
        [call setSelector:sel];
        [call setArgument:&value atIndex:2];
        [call setArgument:&pointer atIndex:3];
        [call invoke];
        [call getReturnValue:&result];
        printf("result %g\n", result);
    } @catch (NSException *e) {
        printf("exception %s\n", [[e name] UTF8String]);
    }
    [[NSNotificationCenter defaultCenter] addObserver:holder selector:@selector(note:) name:@"Ready" object:nil];
    [[NSNotificationCenter defaultCenter] postNotificationName:@"Ready" object:nil];
    [pool release];
    return 0;
}
