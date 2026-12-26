// sdk: 10.6
// Date and time utilities (DateTimeUtils.h). Expected results come from Inside Macintosh:
// Operating System Utilities, chapter 4 "Date, Time, and Measurement Utilities": seconds
// since midnight, January 1, 1904; the 32-bit range ends at 6:28:15 A.M. on February 6,
// 2040; dayOfWeek 1 is Sunday; the out-of-range rules for DateTimeRec (day 0 is the last
// day of the previous month, month 5 day -1 is April 29, month 2 day -15 is January 16,
// the 366th day of January 1992 is December 31, 1992, hour 1 minute -10 is 0:50, a year of
// 2045 returns 1909) and LongDateRec (month 0/1993 is 12/1992, month -2/1993 is 10/1992,
// day -10 of month 10 is September 20, year 0 is 1 B.C.), "11:33 A.M. on January 1, 1904
// results in 41580" (the Carbon Date, Time, and Measurement Utilities Reference), the
// July 4, 1776 round trip of Listing 4-7, ValidDate returning validDateFields (-1) or the
// least significant bad field, and SetDateTime/SetTime on Mac OS X ("Only the root user
// can set the time"). Calendar arithmetic is the proleptic Gregorian calendar with 86,400
// seconds a day. Relations with the host clock use the C library's localtime, because
// the 1904 seconds are local time (TN1150; "this function converts local time ... to
// GMT/UTC", UCConvertSecondsToCFAbsoluteTime in the Carbon reference).
// See docs/specs/carbon-core.md, Phase 1 and Corrections.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static void show(const char *label, const DateTimeRec *d)
{
    printf("%s %04d-%02d-%02d %02d:%02d:%02d dow %d\n", label, d->year, d->month, d->day, d->hour, d->minute, d->second,
           d->dayOfWeek);
}

static void show_long(const char *label, const LongDateRec *d)
{
    printf("%s era %d %04d-%02d-%02d %02d:%02d:%02d dow %d doy %d pm %d\n", label, d->ld.era, d->ld.year, d->ld.month,
           d->ld.day, d->ld.hour, d->ld.minute, d->ld.second, d->ld.dayOfWeek, d->ld.dayOfYear, d->ld.pm);
}

static unsigned long secs_of(short year, short month, short day, short hour, short minute, short second)
{
    DateTimeRec d = {year, month, day, hour, minute, second, 0};
    unsigned long s = 0;
    DateToSeconds(&d, &s);
    return s;
}

static void normalized(const char *label, short year, short month, short day, short hour, short minute, short second)
{
    DateTimeRec d;
    memset(&d, 0, sizeof(d));
    SecondsToDate(secs_of(year, month, day, hour, minute, second), &d);
    show(label, &d);
}

static void long_normalized(const char *label, short era, short year, short month, short day, short hour, short minute)
{
    LongDateRec in, out;
    memset(&in, 0, sizeof(in));
    memset(&out, 0, sizeof(out));
    in.ld.era = era;
    in.ld.year = year;
    in.ld.month = month;
    in.ld.day = day;
    in.ld.hour = hour;
    in.ld.minute = minute;
    LongDateTime s = 0;
    LongDateToSeconds(&in, &s);
    LongSecondsToDate(&s, &out);
    show_long(label, &out);
}

static long local_now(void)
{
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    return (long)((long long)now + 2082844800LL + lt.tm_gmtoff);
}

int main(void)
{
    DateTimeRec d;
    SecondsToDate(0, &d);
    show("zero", &d);
    SecondsToDate(0xFFFFFFFFUL, &d);
    show("last", &d);
    SecondsToDate(3061152000UL, &d);
    show("2001", &d);
    SecondsToDate(41580, &d);
    show("41580", &d);
    printf("2009-12-25 10:30:15 is %lu\n", secs_of(2009, 12, 25, 10, 30, 15));
    printf("1904-01-01 11:33 is %lu\n", secs_of(1904, 1, 1, 11, 33, 0));
    printf("2040-02-06 06:28:15 is %lu\n", secs_of(2040, 2, 6, 6, 28, 15));

    normalized("day 300 of january 1994", 1994, 1, 300, 0, 0, 0);
    normalized("day 366 of january 1992", 1992, 1, 366, 0, 0, 0);
    normalized("day 367 of january 1992", 1992, 1, 367, 0, 0, 0);
    normalized("february day 0", 1993, 2, 0, 0, 0, 0);
    normalized("may day -1", 1993, 5, -1, 0, 0, 0);
    normalized("february day -15", 1993, 2, -15, 0, 0, 0);
    normalized("month 13", 1993, 13, 5, 0, 0, 0);
    normalized("hour 25", 1993, 3, 1, 25, 0, 0);
    normalized("hour 1 minute -10", 1993, 3, 1, 1, -10, 0);
    normalized("minute 1 second -10", 1993, 3, 1, 0, 1, -10);
    memset(&d, 0, sizeof(d));
    SecondsToDate(secs_of(2045, 1, 1, 0, 0, 0), &d);
    printf("year 2045 wraps to %d\n", d.year);

    LongDateRec ld;
    LongDateTime ls = 0;
    memset(&ld, 0, sizeof(ld));
    ld.ld.year = 1776;
    ld.ld.month = 7;
    ld.ld.day = 4;
    LongDateToSeconds(&ld, &ls);
    printf("1776-07-04 is %lld\n", (long long)ls);
    LongDateRec back;
    memset(&back, 0, sizeof(back));
    LongSecondsToDate(&ls, &back);
    show_long("1776 back", &back);
    ls = 0xFFFFFFFFLL + 1;
    LongSecondsToDate(&ls, &back);
    show_long("past 2040", &back);
    ls = 3344581815LL;
    LongSecondsToDate(&ls, &back);
    show_long("christmas 2009", &back);
    long_normalized("long month 0", 0, 1993, 0, 15, 0, 0);
    long_normalized("long month -2", 0, 1993, -2, 15, 0, 0);
    long_normalized("long day -10", 0, 1993, 10, -10, 0, 0);
    long_normalized("long minute -10", 0, 1993, 3, 1, 10, -10);
    long_normalized("long year 0", 0, 0, 3, 1, 0, 0);
    long_normalized("long year -1993", 0, -1993, 3, 1, 0, 0);

    memset(&ld, 0, sizeof(ld));
    ld.ld.year = 1999;
    ld.ld.month = 4;
    ld.ld.day = 30;
    ld.ld.hour = 12;
    LongDateTime fixed = 0;
    printf("valid %d\n", ValidDate(&ld, dateStdMask, &fixed));
    LongDateTime expected = 0;
    LongDateToSeconds(&ld, &expected);
    printf("valid date seconds match %d\n", fixed == expected);
    ld.ld.day = 31;
    printf("april 31 -> %d\n", ValidDate(&ld, dateStdMask, &fixed));
    ld.ld.day = 30;
    ld.ld.hour = 25;
    ld.ld.minute = 70;
    printf("hour 25 minute 70 -> %d\n", ValidDate(&ld, dateStdMask, &fixed));
    printf("same with hours unchecked -> %d\n", ValidDate(&ld, dateStdMask & ~minuteMask & ~hourMask, &fixed));

    TogglePB pb;
    memset(&pb, 0, sizeof(pb));
    pb.togFlags = dateStdMask;
    pb.amChars = 'AM  ';
    pb.pmChars = 'PM  ';
    LongDateTime t = 3028100370LL;
    ToggleResults r = ToggleDate(&t, minuteField, 1, 0, &pb);
    printf("toggle minute up %d -> %lld\n", r, (long long)t);
    t = 3028100370LL;
    r = ToggleDate(&t, monthField, 1, 0, &pb);
    printf("toggle month up %d -> %lld\n", r, (long long)t);
    t = 3028100370LL;
    r = ToggleDate(&t, yearField, -1, 0, &pb);
    printf("toggle year down %d -> %lld\n", r, (long long)t);
    t = 3028100370LL;
    r = ToggleDate(&t, hourField, 0, 7, &pb);
    printf("set hour to 7 %d -> %lld\n", r, (long long)t);
    t = 3028100370LL;
    r = ToggleDate(&t, pmField, 1, 0, &pb);
    printf("toggle pm %d -> %lld\n", r, (long long)t);
    t = 3028100370LL;
    r = ToggleDate(&t, hourField, 0, 25, &pb);
    printf("set hour to 25 %d -> %lld\n", r, (long long)t);
    r = ToggleDate(&t, res1Field, 1, 0, &pb);
    printf("toggle a reserved field %d\n", r);

    unsigned long now = 0, read = 0;
    GetDateTime(&now);
    long local = local_now();
    printf("GetDateTime is local time %d\n", (long)now - local >= -2 && (long)now - local <= 2);
    printf("ReadDateTime %d", ReadDateTime(&read));
    printf(" agrees %d\n", (long)(read - now) >= 0 && (long)(read - now) <= 2);
    DateTimeRec today;
    GetTime(&today);
    unsigned long today_secs = 0;
    DateToSeconds(&today, &today_secs);
    printf("GetTime agrees %d\n", (long)(today_secs - now) >= 0 && (long)(today_secs - now) <= 2);
    UInt32 uc = 0;
    UCConvertCFAbsoluteTimeToSeconds(CFAbsoluteTimeGetCurrent(), &uc);
    printf("UCConvertCFAbsoluteTimeToSeconds is local time %d\n", (long)uc - local >= -2 && (long)uc - local <= 2);
    CFAbsoluteTime at = 0;
    UCConvertSecondsToCFAbsoluteTime((UInt32)now, &at);
    double drift = at - CFAbsoluteTimeGetCurrent();
    printf("UCConvertSecondsToCFAbsoluteTime takes local time %d\n", drift > -3 && drift < 3);
    LongDateTime long_now = 0;
    UCConvertCFAbsoluteTimeToLongDateTime(CFAbsoluteTimeGetCurrent(), &long_now);
    SInt64 local64 = (SInt64)(UInt32)local;
    printf("UCConvertCFAbsoluteTimeToLongDateTime is local time %d\n",
           long_now - local64 >= -2 && long_now - local64 <= 2);
    printf("SetDateTime %d\n", SetDateTime(0));
    DateTimeRec when = {1950, 1, 1, 0, 0, 0, 0};
    SetTime(&when);
    GetDateTime(&read);
    printf("clock unchanged %d\n", (long)(read - now) >= 0 && (long)(read - now) <= 5);

    DateCacheRecord cache;
    printf("init date cache %d\n", InitDateCache(&cache));
    Str255 text, long_text;
    DateString((long)3344581815UL, shortDate, text, NULL);
    LongDateTime xmas = 3344581815LL;
    LongDateString(&xmas, shortDate, long_text, NULL);
    printf("LongDateString matches DateString %d\n", text[0] > 0 && !memcmp(text, long_text, text[0] + 1));
    DateString((long)3344581815UL, longDate, text, NULL);
    LongDateString(&xmas, longDate, long_text, NULL);
    printf("long forms match %d\n", text[0] > 0 && !memcmp(text, long_text, text[0] + 1));
    TimeString((long)3344581815UL, true, text, NULL);
    LongTimeString(&xmas, true, long_text, NULL);
    printf("LongTimeString matches TimeString %d\n", text[0] > 0 && !memcmp(text, long_text, text[0] + 1));
    LongDateTime early = -4023216000LL;
    LongDateString(&early, longDate, long_text, NULL);
    printf("1776 has a long date string %d\n", long_text[0] > 0);

    LongDateRec parsed;
    SInt32 used = 0;
    DateString((long)3344581815UL, shortDate, text, NULL);
    memset(&parsed, 0, sizeof(parsed));
    StringToDateStatus status = StringToDate((Ptr)text + 1, text[0], &cache, &used, &parsed);
    printf("short date parses %d, all used %d, date %04d-%02d-%02d dow %d\n", (status & fatalDateTime) == 0,
           used == text[0], parsed.ld.year, parsed.ld.month, parsed.ld.day, parsed.ld.dayOfWeek);
    printf("short date found no long date %d\n", (status & longDateFound) == 0);
    DateString((long)3344581815UL, longDate, text, NULL);
    memset(&parsed, 0, sizeof(parsed));
    status = StringToDate((Ptr)text + 1, text[0], &cache, &used, &parsed);
    printf("long date parses %d, long date found %d, date %04d-%02d-%02d\n", (status & fatalDateTime) == 0,
           (status & longDateFound) != 0, parsed.ld.year, parsed.ld.month, parsed.ld.day);
    TimeString((long)3344581815UL, true, text, NULL);
    memset(&parsed, 0, sizeof(parsed));
    status = StringToTime((Ptr)text + 1, text[0], &cache, &used, &parsed);
    printf("time parses %d, time %02d:%02d:%02d, date fields untouched %d\n", (status & fatalDateTime) == 0,
           parsed.ld.hour, parsed.ld.minute, parsed.ld.second, parsed.ld.year == 0 && parsed.ld.month == 0);
    char garbage[] = "zzz qqq";
    memset(&parsed, 0, sizeof(parsed));
    status = StringToDate(garbage, (SInt32)strlen(garbage), &cache, &used, &parsed);
    printf("garbage is fatal %d, not found %d\n", (status & fatalDateTime) != 0,
           (status & dateTimeNotFound) == dateTimeNotFound);
    DateString((long)3344581815UL, shortDate, text, NULL);
    char padded[300];
    memcpy(padded, text + 1, text[0]);
    memcpy(padded + text[0], " and more", 9);
    memset(&parsed, 0, sizeof(parsed));
    status = StringToDate(padded, text[0] + 9, &cache, &used, &parsed);
    printf("left over characters %d, used the date only %d\n", (status & leftOverChars) != 0, used <= text[0] + 1);
    return 0;
}
