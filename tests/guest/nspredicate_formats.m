// sdk: 10.6
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <stdarg.h>
#include <stdio.h>

/* Predicates made from a format with numbers, over the values that methods of the program's classes return. */

enum { AWAY = 2, AVAILABLE = 1, OFFLINE = 4 };

@interface Status : NSObject {
    int type;
}
- (id)initWithType:(int)t;
- (int)statusType;
- (short)small;
- (unsigned char)tiny;
- (double)exact;
- (NSString *)title;
@end

@implementation Status
- (id)initWithType:(int)t
{
    if ((self = [super init])) type = t;
    return self;
}
- (int)statusType { return type; }
- (short)small { return -type; }
- (unsigned char)tiny { return type + 200; }
- (double)exact { return type / 4.0; }
- (NSString *)title { return [NSString stringWithFormat:@"status %d", type]; }
@end

static void show(NSArray *all, NSPredicate *p)
{
    printf("%s:", [[p predicateFormat] UTF8String]);
    NSArray *found = [all filteredArrayUsingPredicate:p];
    for (Status *s in found) printf(" %d", [s statusType]);
    printf("\n");
}

static NSPredicate *with(NSString *format, ...)
{
    va_list list;
    va_start(list, format);
    NSPredicate *p = [NSPredicate predicateWithFormat:format arguments:list];
    va_end(list);
    return p;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSMutableArray *all = [NSMutableArray array];
    for (int k = 0; k < 6; ++k) [all addObject:[[[Status alloc] initWithType:k] autorelease]];
    show(all, [NSPredicate predicateWithFormat:@"statusType == 1"]);
    show(all, [NSPredicate predicateWithFormat:@"statusType == %d", AVAILABLE]);
    show(all, [NSPredicate predicateWithFormat:@"statusType == %i", AWAY]);
    show(all, [NSPredicate predicateWithFormat:@"statusType != %u AND statusType < %ld", OFFLINE, 3L]);
    show(all, [NSPredicate predicateWithFormat:@"%K == %d", @"statusType", 3]);
    show(all, [NSPredicate predicateWithFormat:@"statusType == %@", [NSNumber numberWithInt:5]]);
    show(all, [NSPredicate predicateWithFormat:@"small < %d", -3]);
    show(all, [NSPredicate predicateWithFormat:@"tiny > %d", 203]);
    show(all, [NSPredicate predicateWithFormat:@"exact >= %f", 0.75]);
    show(all, [NSPredicate predicateWithFormat:@"title == %@ OR statusType == %d", @"status 2", OFFLINE]);
    show(all, [NSPredicate predicateWithFormat:@"statusType IN {%d, %d}", 1, 5]);
    show(all, [NSPredicate predicateWithFormat:@"title ENDSWITH %@ AND title != 'say \\'%d\\' %@' AND statusType >= %qi", @"5", 5LL]);
    show(all, [NSPredicate predicateWithFormat:@"title != %@ AND statusType == %d", nil, 3]);
    show(all, [NSPredicate predicateWithFormat:@"statusType BETWEEN %@", [NSArray arrayWithObjects:[NSNumber numberWithInt:2], [NSNumber numberWithInt:3], nil]]);
    show(all, with(@"statusType > %d AND exact < %f AND %K != %@", 1, 1.1, @"title", @"status 3"));
    @try {
        [NSPredicate predicateWithFormat:@"statusType == == %d", 1];
    } @catch (NSException *e) {
        printf("%s\n", [[e name] UTF8String]);
    }
    @try {
        [[NSAssertionHandler currentHandler] handleFailureInMethod:@selector(small) object:[all lastObject] file:@"file.m" lineNumber:7
                                                       description:@"%d of %@ at %.2f", 3, @"four", 0.5];
    } @catch (NSException *e) {
        printf("%s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
    }
    CIFilter *f = [CIFilter filterWithName:@"CIColorControls" keysAndValues:@"inputSaturation", [NSNumber numberWithFloat:0.25],
                                           @"inputContrast", [NSNumber numberWithFloat:2], nil];
    printf("%s %s %s\n", [[f name] UTF8String], [[[f valueForKey:@"inputSaturation"] description] UTF8String],
           [[[f valueForKey:@"inputContrast"] description] UTF8String]);
    [pool drain];
    return 0;
}
