// sdk: 10.6
// framework: Foundation
#import <Foundation/Foundation.h>
#include <stdio.h>

@interface Thing : NSObject
@end
@implementation Thing
- (NSString *)description { return @"a thing"; }
@end

static void show(NSString *s) { printf("%s\n", s ? [s UTF8String] : "nil"); }

static NSString *forward(NSString *format, ...) {
    va_list list;
    va_start(list, format);
    NSString *s = [[[NSString alloc] initWithFormat:format arguments:list] autorelease];
    va_end(list);
    return s;
}

int main(void) {
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    Thing *thing = [[Thing new] autorelease];
    unichar wide[] = {0x43f, 0x440, 0x438, 0};
    show([NSString stringWithFormat:@"%2$@ %1$@ %1$@", @"one", @"two"]);
    show([NSString stringWithFormat:@"%3$d of %2$lld for %1$@", @"name", 5000000000LL, 3]);
    show([NSString stringWithFormat:@"%1$*2$d|", 7, 5]);
    show([NSString stringWithFormat:@"%@ %@ %@", thing, [NSNumber numberWithInt:4], nil]);
    show([NSString stringWithFormat:@"%10@|%-10@|%.2@|", @"right", @"left", @"cut"]);
    show([NSString stringWithFormat:@"%d %5.2f %s %c %C %S %x %%", -1, 2.345, "text", 'c', (unichar)0x416, wide, 255]);
    show([NSString stringWithFormat:@"%s", "caf\xc3\xa9"]);
    show([NSString stringWithFormat:@"%s", "caf\x8e"]);
    show([NSString stringWithFormat:@"%10s|%-10s|%.3s|", "right", "left", "cutoff"]);
    show([NSString stringWithFormat:@"%ld %lu %qu %hd %hhd", -5L, 5UL, 1ULL << 40, (short)70000, (char)300]);
    show([NSString stringWithFormat:@"%p %p", (void *)0x1234, NULL]);
    show([NSString stringWithFormat:@"%05d|%+d|% d|%-5d|%#x|%#o", 42, 42, 42, 42, 42, 42]);
    show([NSString stringWithFormat:@"%g %e %G %.0f %a", 0.0001, 12345.678, 1e20, 2.5, 1.0]);
    show([NSString stringWithFormat:@"%f %f %f", INFINITY, -INFINITY, NAN]);
    show([NSString stringWithFormat:@"%s %S", (char *)NULL, (unichar *)NULL]);
    show([NSString stringWithFormat:@"%"]);
    show([NSString stringWithFormat:@"100%"]);
    show([NSString stringWithFormat:@"50%% of %k done", 1]);
    show([NSString stringWithFormat:@"%i%@", 3, @"rd"]);
    show([NSString stringWithFormat:@"%'d %'.2f", 1234567, 1234567.891]);
    show([NSString stringWithFormat:@"%@", [NSArray arrayWithObjects:@"a", @"b c", [NSNumber numberWithDouble:1.5], nil]]);
    show([NSString stringWithFormat:@"%@", [NSDictionary dictionaryWithObject:@"v" forKey:@"k"]]);
    show(forward(@"%2$s-%1$d %3$@", 9, "s", @"o"));
    show([@"start " stringByAppendingFormat:@"%2$d %1$d", 1, 2]);
    NSMutableString *m = [NSMutableString stringWithString:@"m "];
    [m appendFormat:@"%02d:%02d", 5, 7];
    show(m);
    show([[[NSString alloc] initWithFormat:@"%d %.1f" locale:[[[NSLocale alloc] initWithLocaleIdentifier:@"de_DE"] autorelease], 1234, 1.5] autorelease]);
    show([NSString localizedStringWithFormat:@"%d", 12]);
    NSLocale *german = [[[NSLocale alloc] initWithLocaleIdentifier:@"de_DE"] autorelease];
    show([(NSString *)CFStringCreateWithFormat(NULL, (CFDictionaryRef)german, CFSTR("%d %.2f %g %e"), 12345, 12345.678, 0.5, 1.5) autorelease]);
    show([(NSString *)CFStringCreateWithFormat(NULL, NULL, CFSTR("%d %.2f"), 12345, 12345.678) autorelease]);
    show([(NSString *)CFStringCreateWithFormat(NULL, NULL, CFSTR("%6@|%-6@|"), @"ab", @"cd") autorelease]);
    NSDictionary *separators = [NSDictionary dictionaryWithObject:@"#" forKey:@"NSDecimalSeparator"];
    show([[[NSString alloc] initWithFormat:@"%.1f" locale:separators, 2.5] autorelease]);
    show([NSString stringWithFormat:@"%5k|%-5.2k|%lk|%y|%!|", 1, 2, 3]);
    show([NSString stringWithFormat:@"%lf %.1lf %Lf", 1.5, 2.25, (long double)3.5]);
    show([NSString stringWithFormat:@"%5c|%-5c|%05s|%.0f|%5.1f|", 'a', 'b', "zero", 0.5, 9.96]);
    show([NSString stringWithFormat:@"%i %D %U %O %X", -7, 8L, 9UL, 8UL, 0xabcu]);
    show([NSString stringWithFormat:@"%5d%%|%-8.3f|%+.1e|%08.3f|%+05d", 50, 1.5, 12345.0, -3.14159, 7]);
    show([NSString stringWithFormat:@"%zu %td %jd", (size_t)10, (ptrdiff_t)-3, (intmax_t)1 << 35]);
    show([NSString stringWithFormat:@"%.3s|%5.2S|", "\xe9t\xe9s", wide]);
    char expanded[64];
    snprintf(expanded, sizeof expanded, "%2$s|%1$5d|%3$.2f|%4$lld", 7, "seven", 7.125, 1LL << 33);
    printf("%s\n", expanded);
    snprintf(expanded, sizeof expanded, "%1$s %1$s %2$*3$d %2$.*3$d", "x", 4, 3);
    printf("%s\n", expanded);
    [pool drain];
    return 0;
}
