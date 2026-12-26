// sdk: 10.6
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static const char *text(id value) { return value ? [[value description] UTF8String] : "(null)"; }

static void numbers(const char *name, NSNumberFormatter *f)
{
    static const double values[] = {0, 1, -1, 0.5, -0.25, 3.14159265, 42, 999.5, 1234.5, 1234567, -9876543.21, 1e10, 1e-7, 123456789012345.0};
    printf("%s:", name);
    for (size_t k = 0; k < sizeof(values) / sizeof(values[0]); ++k) printf(" [%s]", text([f stringFromNumber:[NSNumber numberWithDouble:values[k]]]));
    printf(" int [%s] big [%s]\n", text([f stringFromNumber:[NSNumber numberWithInt:7]]), text([f stringFromNumber:[NSNumber numberWithLongLong:9007199254740993LL]]));
}

static void parse(const char *name, NSNumberFormatter *f)
{
    static NSString *const texts[] = {@"0", @"12", @"-3.5", @"1,234.5", @"1234.5", @"abc", @"12abc", @"", @" 7", @"50%", @"$5.00", @"1E3", @"+4", @"(5)"};
    printf("%s parses:", name);
    for (size_t k = 0; k < sizeof(texts) / sizeof(texts[0]); ++k) printf(" %s", text([f numberFromString:texts[k]]));
    printf("\n");
}

static void dates(const char *name, NSDateFormatter *f)
{
    printf("%s:", name);
    static const double values[] = {0, 86399, 315532800, -1000000000, 299999999};
    for (size_t k = 0; k < sizeof(values) / sizeof(values[0]); ++k) printf(" [%s]", text([f stringFromDate:[NSDate dateWithTimeIntervalSinceReferenceDate:values[k]]]));
    printf(" format '%s'\n", text([f dateFormat]));
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    setvbuf(stdout, NULL, _IONBF, 0);
    NSLocale *us = [[[NSLocale alloc] initWithLocaleIdentifier:@"en_US"] autorelease];
    printf("default behaviour %ld %ld\n", (long)[NSNumberFormatter defaultFormatterBehavior], (long)[NSDateFormatter defaultFormatterBehavior]);

    NSNumberFormatter *f = [[[NSNumberFormatter alloc] init] autorelease];
    [f setLocale:us];
    numbers("plain", f);
    parse("plain", f);
    static const char *const names[] = {"none", "decimal", "currency", "percent", "scientific", "spelled"};
    for (int style = 0; style < 5; ++style) {
        f = [[[NSNumberFormatter alloc] init] autorelease];
        [f setLocale:us];
        [f setNumberStyle:(NSNumberFormatterStyle)style];
        numbers(names[style], f);
        parse(names[style], f);
        printf("  format '%s' '%s' integers %lu-%lu fraction %lu-%lu significant %lu-%lu uses %d grouping %d by %lu width %lu pad '%s' at %lu rounding %lu\n", text([f positiveFormat]), text([f negativeFormat]),
               (unsigned long)[f minimumIntegerDigits], (unsigned long)[f maximumIntegerDigits], (unsigned long)[f minimumFractionDigits], (unsigned long)[f maximumFractionDigits],
               (unsigned long)[f minimumSignificantDigits], (unsigned long)[f maximumSignificantDigits], [f usesSignificantDigits], [f usesGroupingSeparator], (unsigned long)[f groupingSize],
               (unsigned long)[f formatWidth], text([f paddingCharacter]), (unsigned long)[f paddingPosition], (unsigned long)[f roundingMode]);
    }

    f = [[[NSNumberFormatter alloc] init] autorelease];
    [f setLocale:us];
    [f setMaximumFractionDigits:2];
    numbers("two places", f);
    [f setMinimumFractionDigits:2];
    numbers("always two", f);
    [f setMinimumIntegerDigits:3];
    numbers("three before", f);
    f = [[[NSNumberFormatter alloc] init] autorelease];
    [f setLocale:us];
    [f setFormat:@"#,##0.00"];
    numbers("pattern", f);
    [f setFormat:@"0.0;zero;(0.0)"];
    numbers("three patterns", f);
    [f setPositiveFormat:@"+#0.###"];
    numbers("positive", f);
    f = [[[NSNumberFormatter alloc] init] autorelease];
    [f setLocale:us];
    [f setFormatWidth:8];
    numbers("width", f);
    [f setPaddingCharacter:@"0"];
    numbers("zeros", f);
    f = [[[NSNumberFormatter alloc] init] autorelease];
    [f setLocale:us];
    [f setUsesSignificantDigits:YES];
    numbers("significant", f);
    [f setMaximumSignificantDigits:3];
    numbers("three digits", f);
    f = [[[NSNumberFormatter alloc] init] autorelease];
    [f setLocale:us];
    [f setNumberStyle:NSNumberFormatterDecimalStyle];
    [f setMinimum:[NSNumber numberWithInt:0]];
    [f setMaximum:[NSNumber numberWithInt:100]];
    parse("limited", f);
    [f setAllowsFloats:NO];
    parse("whole", f);
    [f setLenient:YES];
    parse("lenient", f);
    NSString *error = nil;
    id got = nil;
    BOOL ok = [f getObjectValue:&got forString:@"150" errorDescription:&error];
    printf("too big %d %s %d\n", ok, text(got), error != nil);

    [NSNumberFormatter setDefaultFormatterBehavior:NSNumberFormatterBehavior10_0];
    f = [[[NSNumberFormatter alloc] init] autorelease];
    printf("old behaviour %ld format '%s'\n", (long)[f formatterBehavior], text([f format]));
    [f setFormat:@"$#,##0.00;0.00;($#,##0.00)"];
    printf("old: %s %s %s\n", text([f stringForObjectValue:[NSNumber numberWithDouble:1234.5]]), text([f stringForObjectValue:[NSNumber numberWithDouble:-3]]), text([f stringForObjectValue:[NSNumber numberWithInt:0]]));
    [f setFormat:@"0.000"];
    printf("old: %s %s\n", text([f stringForObjectValue:[NSNumber numberWithDouble:1234.5]]), text([f stringForObjectValue:[NSNumber numberWithDouble:-0.0004]]));
    ok = [f getObjectValue:&got forString:@"17.25" errorDescription:&error];
    printf("old parses %d %s %s\n", ok, text(got), ok ? object_getClassName(got) : "-");
    [NSNumberFormatter setDefaultFormatterBehavior:NSNumberFormatterBehavior10_4];

    NSDateFormatter *d = [[[NSDateFormatter alloc] init] autorelease];
    [d setLocale:us];
    [d setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
    dates("no style", d);
    for (int style = 1; style < 5; ++style) {
        [d setDateStyle:(NSDateFormatterStyle)style];
        [d setTimeStyle:NSDateFormatterNoStyle];
        dates("date style", d);
    }
    [d setDateStyle:NSDateFormatterNoStyle];
    [d setTimeStyle:NSDateFormatterShortStyle];
    dates("time", d);
    [d setTimeStyle:NSDateFormatterMediumStyle];
    dates("time", d);
    static NSString *const patterns[] = {@"yyyy-MM-dd HH:mm:ss", @"EEE, d MMM yyyy h:mm a", @"D w e Q", @"yy.M.d G", @"SSS A zzz ZZZ", @"'week' ww 'of' YYYY"};
    for (size_t k = 0; k < sizeof(patterns) / sizeof(patterns[0]); ++k) {
        [d setDateFormat:patterns[k]];
        dates("pattern", d);
    }
    f = [[[NSNumberFormatter alloc] init] autorelease];
    [f setLocale:us];
    [f setNumberStyle:NSNumberFormatterDecimalStyle];
    [f setNumberStyle:NSNumberFormatterNoStyle];
    [f setMaximumFractionDigits:1];
    numbers("back to none", f);
    for (int style = 0; style < 4; ++style) {
        f = [[[NSNumberFormatter alloc] init] autorelease];
        [f setLocale:us];
        [f setMinimumIntegerDigits:3];
        [f setMaximumFractionDigits:1];
        [f setNumberStyle:(NSNumberFormatterStyle)style];
        printf("digits then style: %lu %lu [%s]\n", (unsigned long)[f minimumIntegerDigits], (unsigned long)[f maximumFractionDigits], text([f stringFromNumber:[NSNumber numberWithDouble:0.25]]));
    }
    printf("xml %ld %ld\n", (long)[[NSXMLElement elementWithName:@"a"] attributes] ? (long)[[[NSXMLElement elementWithName:@"a"] attributes] count] : -1L,
           (long)[[[[[NSXMLDocument alloc] initWithXMLString:@"<a><b c='1'/></a>" options:0 error:NULL] autorelease] rootElement] attributes] ? 1L : 0L);
    printf("shared: %s %s\n", text([NSDateFormatter localizedStringFromDate:[NSDate dateWithTimeIntervalSinceReferenceDate:0] dateStyle:NSDateFormatterNoStyle timeStyle:NSDateFormatterNoStyle]),
           text([NSNumberFormatter localizedStringFromNumber:[NSNumber numberWithInt:5] numberStyle:NSNumberFormatterNoStyle]));
    [d setTimeStyle:NSDateFormatterShortStyle];
    [d setDateStyle:NSDateFormatterNoStyle];
    printf("time parsed %d\n", [d dateFromString:@"5:19 AM"] != nil);
    CFDateFormatterRef cf = CFDateFormatterCreate(NULL, (CFLocaleRef)us, kCFDateFormatterNoStyle, kCFDateFormatterShortStyle);
    CFDateFormatterSetProperty(cf, kCFDateFormatterTimeZone, [NSTimeZone timeZoneForSecondsFromGMT:0]);
    printf("cf %s '%s'\n", text([(NSString *)CFDateFormatterCreateStringWithAbsoluteTime(NULL, cf, 60) autorelease]), text((NSString *)CFDateFormatterGetFormat(cf)));
    CFRelease(cf);
    [d setDateFormat:@"yyyy-MM-dd HH:mm"];
    printf("parsed %g %s %s\n", [[d dateFromString:@"2010-03-04 05:06"] timeIntervalSinceReferenceDate], text([d dateFromString:@"2010-3-4 5:6"]), text([d dateFromString:@"rubbish"]));
    d = [[[NSDateFormatter alloc] initWithDateFormat:@"%Y-%m-%d %H:%M:%S" allowNaturalLanguage:NO] autorelease];
    [d setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:0]];
    printf("old date behaviour %ld '%s' %s\n", (long)[d formatterBehavior], text([d dateFormat]), text([d stringForObjectValue:[NSCalendarDate dateWithString:@"2003-02-01 04:05:06 +0000" calendarFormat:@"%Y-%m-%d %H:%M:%S %z"]]));
    ok = [d getObjectValue:&got forString:@"2004-05-06 07:08:09" errorDescription:&error];
    printf("old date parses %d %s\n", ok, ok ? object_getClassName(got) : "-");
    [pool drain];
    return 0;
}
