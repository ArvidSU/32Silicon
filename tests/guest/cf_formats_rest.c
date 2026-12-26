// sdk: 10.6
#include "cf_show.h"

#include <stdlib.h>

static const char *R(CFRange r)
{
    static char ring[16][40];
    static int turn;
    char *out = ring[turn++ & 15];
    if (r.location == kCFNotFound) snprintf(out, 40, "none+%ld", (long)r.length);
    else snprintf(out, 40, "%ld+%ld", (long)r.location, (long)r.length);
    return out;
}

static CFLocaleRef us, german, french;
static CFTimeZoneRef utc, berlin, new_york;

static void locales(void)
{
    const char *names[] = {"en_US", "de_DE", "fr_FR", "ja_JP", "ar_EG"};
    const CFStringRef keys[] = {kCFLocaleIdentifier, kCFLocaleLanguageCode, kCFLocaleCountryCode, kCFLocaleScriptCode, kCFLocaleVariantCode, kCFLocaleCalendarIdentifier,
        kCFLocaleUsesMetricSystem, kCFLocaleMeasurementSystem, kCFLocaleDecimalSeparator, kCFLocaleGroupingSeparator, kCFLocaleCurrencySymbol, kCFLocaleCurrencyCode, kCFLocaleCollationIdentifier};
    const char *labels[] = {"identifier", "language", "country", "script", "variant", "calendar", "metric", "system", "decimal", "grouping", "currency", "currency code", "collation"};
    for (int k = 0; k < 5; ++k) {
        CFLocaleRef l = CFLocaleCreate(NULL, str(names[k]));
        printf("%s", names[k]);
        for (int j = 0; j < 13; ++j) printf(" %s %s;", labels[j], show(CFLocaleGetValue(l, keys[j])));
        CFTypeRef set = CFLocaleGetValue(l, kCFLocaleExemplarCharacterSet), calendar = CFLocaleGetValue(l, kCFLocaleCalendar);
        printf(" exemplar %s has a %d calendar %s\n", show(set), set && CFCharacterSetIsCharacterMember(set, 'a'), show(calendar));
    }
    CFLocaleRef copy = CFLocaleCreateCopy(NULL, german), system = CFLocaleGetSystem();
    printf("copy %s equal %d system '%s' decimal %s\n", show(copy), CFEqual(copy, german), show(system), show(CFLocaleGetValue(system, kCFLocaleDecimalSeparator)));
    printf("display names: %s", show(CFLocaleCopyDisplayNameForPropertyValue(us, kCFLocaleLanguageCode, CFSTR("fr"))));
    printf(", %s", show(CFLocaleCopyDisplayNameForPropertyValue(german, kCFLocaleCountryCode, CFSTR("FR"))));
    printf(", %s", show(CFLocaleCopyDisplayNameForPropertyValue(us, kCFLocaleCurrencyCode, CFSTR("EUR"))));
    printf(", %s", show(CFLocaleCopyDisplayNameForPropertyValue(french, kCFLocaleIdentifier, CFSTR("en_GB"))));
    printf(", %s\n", show(CFLocaleCopyDisplayNameForPropertyValue(us, kCFLocaleCountryCode, CFSTR("QQ"))));
    printf("directions: en %ld ar %ld lines %ld ja %ld unknown %ld\n", (long)CFLocaleGetLanguageCharacterDirection(CFSTR("en")), (long)CFLocaleGetLanguageCharacterDirection(CFSTR("ar")),
           (long)CFLocaleGetLanguageLineDirection(CFSTR("en")), (long)CFLocaleGetLanguageLineDirection(CFSTR("ja")), (long)CFLocaleGetLanguageCharacterDirection(CFSTR("qq")));
    const struct { const char *name; CFArrayRef list; const char *has; } lists[] = {
        {"identifiers", CFLocaleCopyAvailableLocaleIdentifiers(), "en_US"}, {"countries", CFLocaleCopyISOCountryCodes(), "DE"}, {"languages", CFLocaleCopyISOLanguageCodes(), "ja"},
        {"currencies", CFLocaleCopyISOCurrencyCodes(), "USD"}, {"common currencies", CFLocaleCopyCommonISOCurrencyCodes(), "EUR"}, {"preferred", CFLocaleCopyPreferredLanguages(), "en"},
        {"time zones", CFTimeZoneCopyKnownNames(), "Europe/Berlin"}};
    for (int k = 0; k < 7; ++k) {
        CFIndex n = lists[k].list ? CFArrayGetCount(lists[k].list) : -1;
        printf("%s%s %s has %s %d", k ? "; " : "", lists[k].name, n > 100 ? "over 100" : n > 0 ? "some" : "none", lists[k].has,
               n > 0 && CFArrayContainsValue(lists[k].list, CFRangeMake(0, n), str(lists[k].has)));
    }
    printf("\n");
}

static void calendars(void)
{
    CFCalendarRef c = CFCalendarCreateWithIdentifier(NULL, kCFGregorianCalendar);
    CFCalendarSetTimeZone(c, berlin);
    CFCalendarSetLocale(c, us);
    printf("calendar %s zone %s locale %s first %ld minimum %ld\n", show(CFCalendarGetIdentifier(c)), show(CFCalendarCopyTimeZone(c)), show(CFCalendarCopyLocale(c)),
           (long)CFCalendarGetFirstWeekday(c), (long)CFCalendarGetMinimumDaysInFirstWeek(c));
    CFAbsoluteTime at = 0;
    int ok = CFCalendarComposeAbsoluteTime(c, &at, "yMdHms", 2009, 3, 29, 14, 30, 5);
    printf("composed %d %.0f\n", ok, at);
    const struct { const char *name; CFCalendarUnit unit; } units[] = {{"era", kCFCalendarUnitEra}, {"year", kCFCalendarUnitYear}, {"month", kCFCalendarUnitMonth}, {"day", kCFCalendarUnitDay},
        {"hour", kCFCalendarUnitHour}, {"minute", kCFCalendarUnitMinute}, {"second", kCFCalendarUnitSecond}, {"week", kCFCalendarUnitWeek}, {"weekday", kCFCalendarUnitWeekday}, {"ordinal", kCFCalendarUnitWeekdayOrdinal}};
    for (int k = 0; k < 10; ++k) {
        CFAbsoluteTime start = -1;
        CFTimeInterval length = -1;
        Boolean found = CFCalendarGetTimeRangeOfUnit(c, units[k].unit, at, &start, &length);
        printf("%s: least %s most %s in year %s in month %s", units[k].name, R(CFCalendarGetMinimumRangeOfUnit(c, units[k].unit)), R(CFCalendarGetMaximumRangeOfUnit(c, units[k].unit)),
               R(CFCalendarGetRangeOfUnit(c, units[k].unit, kCFCalendarUnitYear, at)), R(CFCalendarGetRangeOfUnit(c, units[k].unit, kCFCalendarUnitMonth, at)));
        printf(" number in year %ld in month %ld in day %ld", (long)CFCalendarGetOrdinalityOfUnit(c, units[k].unit, kCFCalendarUnitYear, at),
               (long)CFCalendarGetOrdinalityOfUnit(c, units[k].unit, kCFCalendarUnitMonth, at), (long)CFCalendarGetOrdinalityOfUnit(c, units[k].unit, kCFCalendarUnitDay, at));
        if (k) printf(" span %d %.0f %.0f\n", found, start, length);
        else printf(" span %d\n", found);
    }
    CFCalendarSetFirstWeekday(c, 2);
    CFCalendarSetMinimumDaysInFirstWeek(c, 4);
    CFAbsoluteTime start;
    CFTimeInterval length;
    CFCalendarGetTimeRangeOfUnit(c, kCFCalendarUnitWeek, at, &start, &length);
    printf("monday weeks: first %ld minimum %ld week starts %.0f long %.0f number %ld\n", (long)CFCalendarGetFirstWeekday(c), (long)CFCalendarGetMinimumDaysInFirstWeek(c), start, length,
           (long)CFCalendarGetOrdinalityOfUnit(c, kCFCalendarUnitWeek, kCFCalendarUnitYear, at));
    CFCalendarRef current = CFCalendarCopyCurrent();
    printf("current %s\n", show(CFCalendarGetIdentifier(current)));
}

static void date_formatters(void)
{
    CFDateFormatterRef f = CFDateFormatterCreate(NULL, us, kCFDateFormatterMediumStyle, kCFDateFormatterShortStyle);
    CFDateFormatterSetProperty(f, kCFDateFormatterTimeZone, utc);
    printf("styles %ld %ld locale %s format %s\n", (long)CFDateFormatterGetDateStyle(f), (long)CFDateFormatterGetTimeStyle(f), show(CFDateFormatterGetLocale(f)), show(CFDateFormatterGetFormat(f)));
    const struct { const char *name; CFStringRef key; } keys[] = {{"lenient", kCFDateFormatterIsLenient}, {"time zone", kCFDateFormatterTimeZone}, {"calendar name", kCFDateFormatterCalendarName},
        {"default format", kCFDateFormatterDefaultFormat}, {"am", kCFDateFormatterAMSymbol}, {"pm", kCFDateFormatterPMSymbol}, {"eras", kCFDateFormatterEraSymbols}, {"months", kCFDateFormatterMonthSymbols},
        {"short months", kCFDateFormatterShortMonthSymbols}, {"weekdays", kCFDateFormatterWeekdaySymbols}, {"short weekdays", kCFDateFormatterShortWeekdaySymbols}, {"default date", kCFDateFormatterDefaultDate},
        {"calendar", kCFDateFormatterCalendar}, {"long eras", kCFDateFormatterLongEraSymbols}, {"very short months", kCFDateFormatterVeryShortMonthSymbols}, {"quarters", kCFDateFormatterQuarterSymbols},
        {"short quarters", kCFDateFormatterShortQuarterSymbols}, {"gregorian start", kCFDateFormatterGregorianStartDate}};
    for (int k = 0; k < 18; ++k) printf("%s %s\n", keys[k].name, show(CFDateFormatterCopyProperty(f, keys[k].key)));
    CFTypeRef two = CFDateFormatterCopyProperty(f, kCFDateFormatterTwoDigitStartDate);
    printf("two digit start %s\n", two ? CFGetTypeID(two) == CFDateGetTypeID() ? "a date" : "not a date" : "(null)");
    printf("mar 5: %s\n", show(CFDateFormatterCreateStringWithAbsoluteTime(NULL, f, 258000000)));
    CFDateFormatterSetProperty(f, kCFDateFormatterAMSymbol, CFSTR("morning"));
    CFDateFormatterSetProperty(f, kCFDateFormatterShortMonthSymbols, array_of("J F M A Y U L G S O N D"));
    printf("own symbols: %s\n", show(CFDateFormatterCreateStringWithAbsoluteTime(NULL, f, 258000000 - 6 * 3600)));
    CFDateFormatterRef g = CFDateFormatterCreate(NULL, us, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);
    CFDateFormatterSetProperty(g, kCFDateFormatterTimeZone, utc);
    CFDateFormatterSetFormat(g, CFSTR("yyyy-MM-dd HH:mm"));
    CFRange range = {0, 26};
    CFDateRef date = CFDateFormatterCreateDateFromString(NULL, g, CFSTR("2009-02-13 23:31 and so on"), &range);
    printf("parsed %s range %s", show(date), R(range));
    range = CFRangeMake(3, 16);
    date = CFDateFormatterCreateDateFromString(NULL, g, CFSTR("at 2009-02-13 23:31"), &range);
    printf(" from 3: %s range %s", show(date), R(range));
    date = CFDateFormatterCreateDateFromString(NULL, g, CFSTR("no date"), NULL);
    printf(" not a date: %s\n", show(date));
    CFDateFormatterRef t = CFDateFormatterCreate(NULL, us, kCFDateFormatterNoStyle, kCFDateFormatterShortStyle);
    CFDateFormatterSetProperty(t, kCFDateFormatterTimeZone, utc);
    CFAbsoluteTime at = 0;
    printf("time from 2:40 PM: %d", CFDateFormatterGetAbsoluteTimeFromString(t, CFSTR("2:40 PM"), NULL, &at));
    printf(" shown %s\n", show(CFDateFormatterCreateStringWithAbsoluteTime(NULL, t, at)));
    const char *templates[] = {"yMMMd", "jmm", "MMMMEEEEd", "yQQQ"};
    CFLocaleRef all[] = {us, german, french};
    for (int k = 0; k < 4; ++k)
        for (int j = 0; j < 3; ++j)
            printf("%stemplate %s %s: %s", j ? " " : "", templates[k], show(all[j]), show(CFDateFormatterCreateDateFormatFromTemplate(NULL, str(templates[k]), 0, all[j]))), j == 2 ? printf("\n") : 0;
}

static void number_formatters(void)
{
    const CFNumberFormatterStyle styles[] = {kCFNumberFormatterNoStyle, kCFNumberFormatterDecimalStyle, kCFNumberFormatterCurrencyStyle, kCFNumberFormatterPercentStyle, kCFNumberFormatterScientificStyle, kCFNumberFormatterSpellOutStyle};
    const struct { const char *name; CFStringRef key; } keys[] = {{"currency", kCFNumberFormatterCurrencyCode}, {"decimal", kCFNumberFormatterDecimalSeparator}, {"currency decimal", kCFNumberFormatterCurrencyDecimalSeparator},
        {"always", kCFNumberFormatterAlwaysShowDecimalSeparator}, {"grouping", kCFNumberFormatterGroupingSeparator}, {"uses", kCFNumberFormatterUseGroupingSeparator}, {"percent", kCFNumberFormatterPercentSymbol},
        {"zero", kCFNumberFormatterZeroSymbol}, {"nan", kCFNumberFormatterNaNSymbol}, {"infinity", kCFNumberFormatterInfinitySymbol}, {"minus", kCFNumberFormatterMinusSign}, {"plus", kCFNumberFormatterPlusSign},
        {"symbol", kCFNumberFormatterCurrencySymbol}, {"exponent", kCFNumberFormatterExponentSymbol}, {"min integer", kCFNumberFormatterMinIntegerDigits}, {"max integer", kCFNumberFormatterMaxIntegerDigits},
        {"min fraction", kCFNumberFormatterMinFractionDigits}, {"max fraction", kCFNumberFormatterMaxFractionDigits}, {"size", kCFNumberFormatterGroupingSize}, {"second size", kCFNumberFormatterSecondaryGroupingSize},
        {"rounding", kCFNumberFormatterRoundingMode}, {"increment", kCFNumberFormatterRoundingIncrement}, {"width", kCFNumberFormatterFormatWidth}, {"position", kCFNumberFormatterPaddingPosition},
        {"padding", kCFNumberFormatterPaddingCharacter}, {"default", kCFNumberFormatterDefaultFormat}, {"multiplier", kCFNumberFormatterMultiplier}, {"+prefix", kCFNumberFormatterPositivePrefix},
        {"+suffix", kCFNumberFormatterPositiveSuffix}, {"-prefix", kCFNumberFormatterNegativePrefix}, {"-suffix", kCFNumberFormatterNegativeSuffix}, {"per mill", kCFNumberFormatterPerMillSymbol},
        {"international", kCFNumberFormatterInternationalCurrencySymbol}, {"currency grouping", kCFNumberFormatterCurrencyGroupingSeparator}, {"lenient", kCFNumberFormatterIsLenient},
        {"significant", kCFNumberFormatterUseSignificantDigits}, {"min significant", kCFNumberFormatterMinSignificantDigits}, {"max significant", kCFNumberFormatterMaxSignificantDigits}};
    for (int k = 0; k < 6; ++k) {
        CFNumberFormatterRef f = CFNumberFormatterCreate(NULL, us, styles[k]);
        double x = -1234.567;
        printf("style %ld locale %s format %s: %s\n", (long)CFNumberFormatterGetStyle(f), show(CFNumberFormatterGetLocale(f)), show(CFNumberFormatterGetFormat(f)),
               show(CFNumberFormatterCreateStringWithValue(NULL, f, kCFNumberDoubleType, &x)));
        if (k == 5) continue;
        printf("  ");
        for (int j = 0; j < 38; ++j) printf("%s%s '%s'", j ? ", " : "", keys[j].name, show(CFNumberFormatterCopyProperty(f, keys[j].key)));
        printf("\n");
    }
    CFNumberFormatterRef f = CFNumberFormatterCreate(NULL, us, kCFNumberFormatterDecimalStyle);
    CFNumberFormatterSetProperty(f, kCFNumberFormatterFormatWidth, num(12));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterPaddingCharacter, CFSTR("*"));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterMinFractionDigits, num(2));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterGroupingSeparator, CFSTR("'"));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterMinusSign, CFSTR("~"));
    const double numbers[] = {0, 12.5, -98765.4321, 1e7};
    printf("own:");
    for (int k = 0; k < 4; ++k) printf(" '%s'", show(CFNumberFormatterCreateStringWithValue(NULL, f, kCFNumberDoubleType, &numbers[k])));
    f = CFNumberFormatterCreate(NULL, us, kCFNumberFormatterDecimalStyle);
    CFNumberFormatterSetProperty(f, kCFNumberFormatterPositivePrefix, CFSTR("+"));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterNegativePrefix, CFSTR("("));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterNegativeSuffix, CFSTR(")"));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterMultiplier, num(10));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterZeroSymbol, CFSTR("nil"));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterRoundingMode, num(kCFNumberFormatterRoundDown));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterMaxFractionDigits, num(1));
    for (int k = 0; k < 4; ++k) printf(" '%s'", show(CFNumberFormatterCreateStringWithValue(NULL, f, kCFNumberDoubleType, &numbers[k])));
    printf("\n");
    f = CFNumberFormatterCreate(NULL, german, kCFNumberFormatterDecimalStyle);
    CFRange range = {0, 10};
    CFNumberRef n = CFNumberFormatterCreateNumberFromString(NULL, f, CFSTR("1.234,5 km"), &range, 0);
    printf("german %s range %s float %d", show(n), R(range), n && CFNumberIsFloatType(n));
    range = CFRangeMake(0, 7);
    n = CFNumberFormatterCreateNumberFromString(NULL, f, CFSTR("1.234,5"), &range, kCFNumberFormatterParseIntegersOnly);
    printf(" integers only %s range %s float %d", show(n), R(range), n && CFNumberIsFloatType(n));
    n = CFNumberFormatterCreateNumberFromString(NULL, f, CFSTR("none"), NULL, 0);
    printf(" none %s", show(n));
    double value = -1;
    range = CFRangeMake(0, 5);
    Boolean ok = CFNumberFormatterGetValueFromString(f, CFSTR("7,125"), &range, kCFNumberDoubleType, &value);
    printf(" value %d %g %s\n", ok, value, R(range));
    f = CFNumberFormatterCreate(NULL, french, kCFNumberFormatterDecimalStyle);
    value = 1234567.5;
    CFStringRef text = CFNumberFormatterCreateStringWithValue(NULL, f, kCFNumberDoubleType, &value);
    value = -1;
    ok = CFNumberFormatterGetValueFromString(f, text, NULL, kCFNumberDoubleType, &value);
    printf("french '%s' separator '%s' back %d %g", show(text), show(CFNumberFormatterCopyProperty(f, kCFNumberFormatterGroupingSeparator)), ok, value);
    f = CFNumberFormatterCreate(NULL, us, kCFNumberFormatterCurrencyStyle);
    value = -1;
    ok = CFNumberFormatterGetValueFromString(f, CFSTR("$1,234.50"), NULL, kCFNumberDoubleType, &value);
    printf(" dollars %d %g\n", ok, value);
    const char *codes[] = {"USD", "JPY", "KWD", "CHF", "XXX", "ZZZ"};
    for (int k = 0; k < 6; ++k) {
        int32_t digits = -1;
        double increment = -1;
        Boolean known = CFNumberFormatterGetDecimalInfoForCurrencyCode(str(codes[k]), &digits, &increment);
        printf("%s%s %d %d %g", k ? "; " : "", codes[k], known, (int)digits, increment);
    }
    printf("\nnan %s infinity %s %d %d\n", show(kCFNumberNaN), show(kCFNumberNegativeInfinity), CFNumberIsFloatType(kCFNumberNaN), (int)CFNumberGetType(kCFNumberNegativeInfinity));
}

static void zones(void)
{
    CFTimeZoneRef all[] = {berlin, new_york, utc, CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, 5.5 * 3600)};
    const CFAbsoluteTime summer = 268000000, winter = 283000000;
    for (int k = 0; k < 4; ++k) {
        CFTimeZoneRef z = all[k];
        printf("%s: summer %.0f %d offset %.0f next %.0f", show(z), CFTimeZoneGetSecondsFromGMT(z, summer), CFTimeZoneIsDaylightSavingTime(z, summer), CFTimeZoneGetDaylightSavingTimeOffset(z, summer),
               CFTimeZoneGetNextDaylightSavingTimeTransition(z, summer));
        printf(" winter offset %.0f next %.0f", CFTimeZoneGetDaylightSavingTimeOffset(z, winter), CFTimeZoneGetNextDaylightSavingTimeTransition(z, winter));
        CFDataRef data = CFTimeZoneGetData(z);
        printf(" data %.4s\n", data && CFDataGetLength(data) > 4 ? (const char *)CFDataGetBytePtr(data) : "none");
    }
    const CFTimeZoneNameStyle styles[] = {kCFTimeZoneNameStyleStandard, kCFTimeZoneNameStyleShortStandard, kCFTimeZoneNameStyleDaylightSaving, kCFTimeZoneNameStyleShortDaylightSaving,
        kCFTimeZoneNameStyleGeneric, kCFTimeZoneNameStyleShortGeneric};
    for (int k = 0; k < 6; ++k)
        printf("%sstyle %d: %s, %s, %s", k ? "; " : "", k, show(CFTimeZoneCopyLocalizedName(new_york, styles[k], us)), show(CFTimeZoneCopyLocalizedName(berlin, styles[k], german)),
               show(CFTimeZoneCopyLocalizedName(utc, styles[k], us)));
    printf("\n");
    CFDataRef data = CFTimeZoneGetData(berlin);
    CFTimeZoneRef made = CFTimeZoneCreate(NULL, CFSTR("Mine/Own"), data);
    printf("made %s", show(made));
    if (made) printf(" summer %.0f winter %.0f %s", CFTimeZoneGetSecondsFromGMT(made, summer), CFTimeZoneGetSecondsFromGMT(made, winter), show(CFTimeZoneCopyAbbreviation(made, summer)));
    printf(" bad data %s\n", show(CFTimeZoneCreate(NULL, CFSTR("Bad/Own"), CFDataCreate(NULL, (const UInt8 *)"nothing", 7))));
    CFMutableDictionaryRef names = CFDictionaryCreateMutableCopy(NULL, 0, CFTimeZoneCopyAbbreviationDictionary());
    printf("abbreviations: PST %s EST %s", show(CFDictionaryGetValue(names, CFSTR("PST"))), show(CFDictionaryGetValue(names, CFSTR("EST"))));
    CFDictionarySetValue(names, CFSTR("QQT"), CFSTR("Asia/Tokyo"));
    CFTimeZoneSetAbbreviationDictionary(names);
    printf(" QQT %s\n", show(CFTimeZoneCreateWithName(NULL, CFSTR("QQT"), true)));
    CFTimeZoneRef before = CFTimeZoneCopyDefault();
    CFTimeZoneSetDefault(new_york);
    CFTimeZoneRef now = CFTimeZoneCopyDefault();
    printf("default set to %s", show(now));
    CFGregorianDate d = CFAbsoluteTimeGetGregorianDate(summer, now);
    printf(" hour %d", d.hour);
    CFTimeZoneSetDefault(before);
    CFTimeZoneResetSystem();
    CFTimeZoneRef system = CFTimeZoneCopySystem();
    printf(" and back %d system %d\n", CFEqual(CFTimeZoneCopyDefault(), before), system != NULL);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    us = CFLocaleCreate(NULL, CFSTR("en_US")), german = CFLocaleCreate(NULL, CFSTR("de_DE")), french = CFLocaleCreate(NULL, CFSTR("fr_FR"));
    utc = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, 0), berlin = CFTimeZoneCreateWithName(NULL, CFSTR("Europe/Berlin"), true), new_york = CFTimeZoneCreateWithName(NULL, CFSTR("America/New_York"), true);
    locales();
    calendars();
    date_formatters();
    number_formatters();
    zones();
    return 0;
}
