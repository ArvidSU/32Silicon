#import <Foundation/Foundation.h>
#include <stdio.h>

typedef int (^Adder)(int);

static Adder make_adder(int base)
{
    __block int calls = 0;
    Adder block = ^int(int x) {
        ++calls;
        return base + x + calls * 1000;
    };
    return [[block copy] autorelease];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Adder add = make_adder(5);
    printf("adder %d %d\n", add(1), add(2));
    Adder kept = Block_copy(add);
    printf("copied %d\n", kept(3));
    Block_release(kept);
    NSArray *words = [NSArray arrayWithObjects:@"pear", @"fig", @"banana", @"kiwi", nil];
    __block int letters = 0;
    [words enumerateObjectsUsingBlock:^(id word, NSUInteger index, BOOL *stop) {
        letters += (int)[word length];
        printf("word %lu %s\n", (unsigned long)index, [word UTF8String]);
        if (index == 2) *stop = YES;
    }];
    printf("letters %d\n", letters);
    NSUInteger found = [words indexOfObjectPassingTest:^BOOL(id word, NSUInteger index, BOOL *stop) {
        return [word hasPrefix:@"k"];
    }];
    NSArray *sorted = [words sortedArrayUsingComparator:^NSComparisonResult(id a, id b) {
        return [a length] < [b length] ? NSOrderedAscending : [a length] > [b length] ? NSOrderedDescending
                                                                                        : [a compare:b];
    }];
    printf("found %lu sorted %s\n", (unsigned long)found, [[sorted componentsJoinedByString:@","] UTF8String]);
    [pool release];
    return 0;
}
