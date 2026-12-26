#import <Foundation/Foundation.h>
#include <stdio.h>

static const char *joined(NSArray *a)
{
    return [[a componentsJoinedByString:@","] UTF8String];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSMutableArray *a = [NSMutableArray arrayWithObjects:@"a", @"b", @"c", nil];
    [a performSelector:@selector(removeObjectAtIndex:) withObject:(id)1];
    printf("removed: %s\n", joined(a));
    printf("count: %lu\n", (unsigned long)(NSUInteger)[a performSelector:@selector(count)]);
    printf("first: %s\n", [[a performSelector:@selector(objectAtIndex:) withObject:(id)0] UTF8String]);
    [a performSelector:@selector(exchangeObjectAtIndex:withObjectAtIndex:) withObject:(id)0 withObject:(id)1];
    printf("exchanged: %s\n", joined(a));
    [a performSelector:@selector(addObject:) withObject:@"d"];
    printf("added: %s\n", joined(a));
    [a performSelector:@selector(removeAllObjects)];
    printf("emptied: %lu\n", (unsigned long)[a count]);
    [pool release];
    return 0;
}
