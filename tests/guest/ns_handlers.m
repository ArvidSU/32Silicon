#import <Foundation/Foundation.h>
#include <setjmp.h>
#include <stdio.h>

typedef struct {
    jmp_buf state;
    id exception;
    void *others;
    void *thread;
    void *reserved;
} Handler;

extern void _NSAddHandler2(Handler *handler);
extern void _NSRemoveHandler2(Handler *handler);
extern id _NSExceptionObjectFromHandler2(Handler *handler);

static int guarded(int raise_it)
{
    volatile int result = 0;
    Handler handler;
    _NSAddHandler2(&handler);
    if (!_setjmp(handler.state)) {
        if (raise_it) [NSException raise:@"S32Test" format:@"raised %d", raise_it];
        result = 1;
        _NSRemoveHandler2(&handler);
    } else {
        NSException *e = _NSExceptionObjectFromHandler2(&handler);
        printf("caught %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
        result = 2;
    }
    return result;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    printf("normal path %d\n", guarded(0));
    printf("exception path %d\n", guarded(7));
    Handler outer;
    _NSAddHandler2(&outer);
    if (!_setjmp(outer.state)) {
        printf("inner %d\n", guarded(3));
        [NSException raise:@"S32Outer" format:@"outer"];
        _NSRemoveHandler2(&outer);
    } else {
        printf("outer caught %s\n", [[_NSExceptionObjectFromHandler2(&outer) name] UTF8String]);
    }
    @try {
        [NSException raise:@"S32Modern" format:@"modern"];
    } @catch (NSException *e) {
        printf("@try still works %s\n", [[e name] UTF8String]);
    }
    [pool release];
    return 0;
}
