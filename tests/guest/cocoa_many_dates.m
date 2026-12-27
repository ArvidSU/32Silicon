#import <Foundation/Foundation.h>
#include <stdio.h>

/* Braid's launcher asks for the time in a loop that never sleeps, so it makes millions of dates before Play is pressed */
int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSDate *kept = [[NSDate dateWithTimeIntervalSinceReferenceDate:1234.5] retain];
    NSDate *made = [[NSDate alloc] initWithTimeIntervalSinceReferenceDate:5000];
    NSMutableArray *list = [NSMutableArray array];
    NSDate *held, *copied, *back;
    double sum = 0;
    int k;
    for (k = 0; k < 10; ++k) [list addObject:[NSDate dateWithTimeIntervalSince1970:k]];
    held = [list objectAtIndex:7];
    for (k = 0; k < 4400000; ++k) {
        NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
        sum += [[NSDate dateWithTimeIntervalSinceReferenceDate:k * 0.001] timeIntervalSinceReferenceDate];
        [inner release];
    }
    printf("sum %.0f\n", sum);
    for (k = 0; k < 1000; ++k) {
        NSDate *own = [[NSDate alloc] initWithTimeIntervalSinceReferenceDate:k];
        sum += [own timeIntervalSinceReferenceDate];
        [own release];
    }
    printf("kept %.1f made %.0f held %.0f sum %.0f\n", [kept timeIntervalSinceReferenceDate], [made timeIntervalSinceReferenceDate],
           [held timeIntervalSince1970], sum);
    copied = [kept copy];
    printf("copy %d equal %d hash %d order %d later %.0f\n", [copied isEqualToDate:kept], [copied isEqual:kept], [copied hash] == [kept hash],
           (int)[kept compare:made], [[made addTimeInterval:10] timeIntervalSinceDate:made]);
    printf("date %d class %d string %s\n", [kept isKindOfClass:[NSDate class]], [[NSDate date] timeIntervalSinceNow] <= 0, [[kept description] UTF8String]);
    printf("cf %d %.1f\n", CFGetTypeID((CFTypeRef)kept) == CFDateGetTypeID(), CFDateGetAbsoluteTime((CFDateRef)kept));
    back = [NSUnarchiver unarchiveObjectWithData:[NSArchiver archivedDataWithRootObject:kept]];
    printf("archived %d", [back isEqualToDate:kept]);
    back = [NSKeyedUnarchiver unarchiveObjectWithData:[NSKeyedArchiver archivedDataWithRootObject:kept]];
    printf(" keyed %d", [back isEqualToDate:kept]);
    back = [NSPropertyListSerialization propertyListFromData:[NSPropertyListSerialization dataFromPropertyList:[NSArray arrayWithObject:kept]
        format:NSPropertyListXMLFormat_v1_0 errorDescription:NULL] mutabilityOption:0 format:NULL errorDescription:NULL];
    printf(" list %.0f\n", [[(NSArray *)back objectAtIndex:0] timeIntervalSinceReferenceDate]);
    [copied release];
    [made release];
    [kept release];
    [pool release];
    return 0;
}
