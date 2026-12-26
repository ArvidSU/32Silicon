#import <Foundation/Foundation.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>

static NSArray *small;
static int calls, raise_at;

static NSInteger compare(id a, id b, void *context)
{
    ++calls;
    if (calls == raise_at) CFArrayAppendValue((CFMutableArrayRef)small, @"more");
    return [a compare:b] + (NSInteger)(strlen([a UTF8String]) - strlen([b UTF8String]));
}

static void sort_once(int at)
{
    NSMutableArray *list = [NSMutableArray arrayWithObjects:@"d", @"b", @"c", @"a", @"e", @"g", @"f", nil];
    calls = 0;
    raise_at = at;
    @try {
        [list sortUsingFunction:compare context:NULL];
        printf("sorted: %s\n", [[list componentsJoinedByString:@""] UTF8String]);
    } @catch (NSException *e) {
        printf("caught %s at call %d\n", [[e name] UTF8String], calls);
    }
}

static int emulated(void)
{
    x86_thread_state32_t state;
    mach_msg_type_number_t count = x86_THREAD_STATE32_COUNT;
    return thread_get_state(mach_thread_self(), x86_THREAD_STATE32, (thread_state_t)&state, &count) == KERN_SUCCESS;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    small = [[NSArray alloc] initWithObjects:@"only", nil];
    sort_once(0);
    if (emulated()) {
        for (int k = 1; k <= 4; ++k) sort_once(k);
    } else {
        printf("host exceptions across guest frames need an emulated cpu\n");
    }
    sort_once(0);
    unsigned long sum = 0;
    for (int k = 0; k < 100000; ++k) sum += strlen("after the exceptions") + (unsigned)toupper(k & 127);
    printf("after: %lu\n", sum);
    [small release];
    [pool release];
    return 0;
}
