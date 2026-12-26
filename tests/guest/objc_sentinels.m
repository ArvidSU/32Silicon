#import <Foundation/Foundation.h>
#include <stdio.h>

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSArray *list = [NSArray arrayWithObjects:@"a", @"b", nil];
    printf("index missing %d found %lu\n", [list indexOfObject:@"z"] == NSNotFound, (unsigned long)[list indexOfObject:@"b"]);
    NSRange none = [@"abc" rangeOfString:@"z"];
    printf("range missing %d %lu\n", none.location == NSNotFound, (unsigned long)none.length);
    printf("empty index set %d\n", [[NSIndexSet indexSet] firstIndex] == NSNotFound);
    NSIndexSet *everything = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(3, 4)];
    printf("below %d above %lu\n", [everything indexLessThanIndex:3] == NSNotFound,
           (unsigned long)[everything indexGreaterThanIndex:4]);
    NSRange from = [@"abcabc" rangeOfString:@"c" options:NSBackwardsSearch range:NSMakeRange(0, 6)];
    printf("backwards %lu\n", (unsigned long)from.location);
    NSValue *value = [NSValue valueWithRange:NSMakeRange(NSNotFound, 0)];
    printf("range value keeps not found %d\n", [value rangeValue].location == NSNotFound);
    NSMutableIndexSet *set = [NSMutableIndexSet indexSet];
    [set addIndex:NSNotFound - 1];
    printf("near limit %d\n", [set lastIndex] == NSNotFound - 1);
    [pool release];
    return 0;
}
