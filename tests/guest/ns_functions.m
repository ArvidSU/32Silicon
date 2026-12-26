#import <Foundation/Foundation.h>
#include <stdio.h>

static NSInteger reverse(id a, id b, void *context)
{
    (*(int *)context)++;
    return [b compare:a];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int calls = 0;
    NSArray *words = [NSArray arrayWithObjects:@"pear", @"apple", @"fig", @"kiwi", nil];
    NSArray *sorted = [words sortedArrayUsingFunction:reverse context:&calls];
    printf("sorted %s, comparator ran %d\n", [[sorted componentsJoinedByString:@" "] UTF8String], calls > 0);
    NSMutableArray *mutable = [[words mutableCopy] autorelease];
    [mutable sortUsingFunction:reverse context:&calls];
    printf("in place %s\n", [[mutable componentsJoinedByString:@" "] UTF8String]);

    NSMapTable *objects = NSCreateMapTable(NSObjectMapKeyCallBacks, NSObjectMapValueCallBacks, 0);
    NSMapInsert(objects, @"a", @"one");
    NSMapInsert(objects, [NSString stringWithFormat:@"%c", 'b'], @"two");
    printf("map count %lu, a %s, b %s, missing %d\n", (unsigned long)NSCountMapTable(objects),
           [(NSString *)NSMapGet(objects, @"a") UTF8String], [(NSString *)NSMapGet(objects, @"b") UTF8String],
           NSMapGet(objects, @"z") == NULL);
    void *original = NULL, *value = NULL;
    printf("member %d %s\n", NSMapMember(objects, @"b", &original, &value), [(NSString *)value UTF8String]);
    NSMapEnumerator e = NSEnumerateMapTable(objects);
    void *key;
    int pairs = 0;
    while (NSNextMapEnumeratorPair(&e, &key, &value)) ++pairs;
    NSEndMapTableEnumeration(&e);
    printf("enumerated %d\n", pairs);
    NSMapRemove(objects, @"a");
    printf("after remove %lu, absent insert returned %d\n", (unsigned long)NSCountMapTable(objects),
           NSMapInsertIfAbsent(objects, @"c", @"three") == NULL);
    NSFreeMapTable(objects);

    NSMapTable *ints = NSCreateMapTable(NSIntegerMapKeyCallBacks, NSNonOwnedPointerMapValueCallBacks, 0);
    NSMapInsert(ints, (void *)0, (void *)0x1234);
    NSMapInsert(ints, (void *)7, (void *)0x5678);
    printf("int keys %lu, zero %lx, seven %lx\n", (unsigned long)NSCountMapTable(ints), (unsigned long)NSMapGet(ints, (void *)0),
           (unsigned long)NSMapGet(ints, (void *)7));
    NSFreeMapTable(ints);

    NSHashTable *set = NSCreateHashTable(NSObjectHashCallBacks, 0);
    NSHashInsert(set, @"x");
    NSHashInsert(set, [NSString stringWithFormat:@"%c", 'x']);
    NSHashInsert(set, @"y");
    printf("hash count %lu, has y %d\n", (unsigned long)NSCountHashTable(set), NSHashGet(set, @"y") != NULL);
    NSHashEnumerator h = NSEnumerateHashTable(set);
    int items = 0;
    while (NSNextHashEnumeratorItem(&h)) ++items;
    NSEndHashTableEnumeration(&h);
    printf("hash enumerated %d\n", items);
    NSFreeHashTable(set);

    printf("hfs type %d, file type %s\n", NSHFSTypeCodeFromFileType(@"'TEXT'") == 'TEXT',
           [NSFileTypeForHFSTypeCode('TEXT') UTF8String]);
    printf("root %s\n", [NSOpenStepRootDirectory() UTF8String]);
    NSRect slice, rest;
    NSDivideRect(NSMakeRect(0, 0, 100, 50), &slice, &rest, 30, NSMinXEdge);
    printf("divide %s %s\n", [NSStringFromRect(slice) UTF8String], [NSStringFromRect(rest) UTF8String]);
    NSDivideRect(NSMakeRect(10, 10, 100, 50), &slice, &rest, 80, NSMaxYEdge);
    printf("divide %s %s\n", [NSStringFromRect(slice) UTF8String], [NSStringFromRect(rest) UTF8String]);
    [pool release];
    return 0;
}
