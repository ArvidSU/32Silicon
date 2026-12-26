// sdk: 10.6
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static const char *text(CFStringRef s)
{
    static char buffers[8][128];
    static int next;
    char *b = buffers[next++ & 7];
    if (!s || !CFStringGetCString(s, b, 128, kCFStringEncodingUTF8)) strcpy(b, "(null)");
    return b;
}

static void zone(const char *label, CFTimeZoneRef z)
{
    if (!z) {
        printf("%s: none\n", label);
        return;
    }
    CFAbsoluteTime winter = 252460800, summer = 268099200;
    printf("%s: name %s winter %s %.0f %d summer %s %.0f %d\n", label, text(CFTimeZoneGetName(z)),
           text(CFTimeZoneCopyAbbreviation(z, winter)), CFTimeZoneGetSecondsFromGMT(z, winter), CFTimeZoneIsDaylightSavingTime(z, winter),
           text(CFTimeZoneCopyAbbreviation(z, summer)), CFTimeZoneGetSecondsFromGMT(z, summer), CFTimeZoneIsDaylightSavingTime(z, summer));
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    static const char *const names[] = {"America/New_York", "America/Los_Angeles", "Europe/London", "Europe/Paris", "Asia/Tokyo",
                                        "Asia/Kolkata", "Australia/Sydney", "GMT", "UTC", "Etc/GMT+5"};
    for (unsigned k = 0; k < sizeof(names) / sizeof(names[0]); ++k) {
        CFStringRef s = CFStringCreateWithCString(NULL, names[k], kCFStringEncodingUTF8);
        zone(names[k], CFTimeZoneCreateWithName(NULL, s, false));
    }
    zone("EST by abbreviation", CFTimeZoneCreateWithName(NULL, CFSTR("EST"), true));
    zone("PDT by abbreviation", CFTimeZoneCreateWithName(NULL, CFSTR("PDT"), true));
    zone("unknown", CFTimeZoneCreateWithName(NULL, CFSTR("No/Where"), true));
    static const int offsets[] = {0, 3600, -18000, 19800, 1};
    for (unsigned k = 0; k < sizeof(offsets) / sizeof(offsets[0]); ++k) {
        char label[32];
        snprintf(label, sizeof(label), "%d seconds", offsets[k]);
        zone(label, CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, offsets[k]));
    }
    CFDictionaryRef known = CFTimeZoneCopyAbbreviationDictionary();
    printf("dictionary: EST %s PST %s GMT %s\n", text(CFDictionaryGetValue(known, CFSTR("EST"))), text(CFDictionaryGetValue(known, CFSTR("PST"))),
           text(CFDictionaryGetValue(known, CFSTR("GMT"))));
    NSTimeZone *z = [NSTimeZone timeZoneWithName:@"America/New_York"];
    NSDate *winter = [NSDate dateWithTimeIntervalSinceReferenceDate:252460800], *summer = [NSDate dateWithTimeIntervalSinceReferenceDate:268099200];
    printf("nstimezone %s %s\n", [[z abbreviationForDate:winter] UTF8String], [[z abbreviationForDate:summer] UTF8String]);
    printf("by abbreviation %s\n", [[[NSTimeZone timeZoneWithAbbreviation:@"PST"] name] UTF8String]);
    printf("for seconds %s\n", [[[NSTimeZone timeZoneForSecondsFromGMT:7200] name] UTF8String]);
    [pool release];
    return 0;
}
