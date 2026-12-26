#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void show(const char *label, CFStringRef s)
{
    char buffer[512];
    if (!s) {
        printf("%s: (null)\n", label);
        return;
    }
    if (!CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8)) strcpy(buffer, "<unconvertible>");
    printf("%s: [%s]\n", label, buffer);
}

static void numbers(void)
{
    SInt8 i8 = -5;
    SInt16 i16 = -300;
    SInt32 i32 = 123456;
    SInt64 i64 = -9876543210LL;
    float f = 1.5f;
    double d = -2.25;
    long l = 77;
    CFIndex ix = 88;
    CFNumberRef n8 = CFNumberCreate(NULL, kCFNumberSInt8Type, &i8);
    CFNumberRef n16 = CFNumberCreate(NULL, kCFNumberSInt16Type, &i16);
    CFNumberRef n32 = CFNumberCreate(NULL, kCFNumberSInt32Type, &i32);
    CFNumberRef n64 = CFNumberCreate(NULL, kCFNumberSInt64Type, &i64);
    CFNumberRef nf = CFNumberCreate(NULL, kCFNumberFloatType, &f);
    CFNumberRef nd = CFNumberCreate(NULL, kCFNumberDoubleType, &d);
    CFNumberRef nl = CFNumberCreate(NULL, kCFNumberLongType, &l);
    CFNumberRef nix = CFNumberCreate(NULL, kCFNumberCFIndexType, &ix);
    SInt64 big = 0;
    SInt32 small = 0;
    double back = 0;
    CFNumberGetValue(n8, kCFNumberSInt64Type, &big);
    printf("sint8 as 64: %lld\n", big);
    CFNumberGetValue(n16, kCFNumberSInt32Type, &small);
    printf("sint16 as 32: %d\n", (int)small);
    CFNumberGetValue(n32, kCFNumberDoubleType, &back);
    printf("sint32 as double: %.1f\n", back);
    printf("sint32 to 16 lossless: %d\n", CFNumberGetValue(n32, kCFNumberSInt16Type, &i16) == 0 || i16 == (SInt16)123456);
    CFNumberGetValue(n64, kCFNumberSInt64Type, &big);
    printf("sint64: %lld\n", big);
    CFNumberGetValue(nf, kCFNumberDoubleType, &back);
    printf("float: %.2f float type: %d\n", back, CFNumberIsFloatType(nf));
    int truncated = 0;
    printf("double to int lossless: %d\n", CFNumberGetValue(nd, kCFNumberIntType, &truncated));
    printf("double to int: %d\n", truncated);
    long lb = 0;
    CFNumberGetValue(nl, kCFNumberLongType, &lb);
    CFIndex ib = 0;
    CFNumberGetValue(nix, kCFNumberCFIndexType, &ib);
    printf("long: %ld cfindex: %ld\n", lb, (long)ib);
    printf("types: %d %d %d %d %d %d\n", (int)CFNumberGetType(n8), (int)CFNumberGetType(n16), (int)CFNumberGetType(n32),
           (int)CFNumberGetType(n64), (int)CFNumberGetType(nf), (int)CFNumberGetType(nd));
    printf("byte sizes: %ld %ld %ld\n", (long)CFNumberGetByteSize(n8), (long)CFNumberGetByteSize(n64), (long)CFNumberGetByteSize(nd));
    printf("compare: %ld %ld %ld\n", (long)CFNumberCompare(n8, n16, NULL), (long)CFNumberCompare(n32, n16, NULL),
           (long)CFNumberCompare(n32, n32, NULL));
    printf("is number: %d\n", CFGetTypeID(nd) == CFNumberGetTypeID());
    printf("infinity: %d\n", CFNumberCompare(kCFNumberPositiveInfinity, n64, NULL) == kCFCompareGreaterThan);
    CFRelease(n8);
    CFRelease(n16);
    CFRelease(n32);
    CFRelease(n64);
    CFRelease(nf);
    CFRelease(nd);
    CFRelease(nl);
    CFRelease(nix);
    printf("booleans: %d %d type %d\n", CFBooleanGetValue(kCFBooleanTrue), CFBooleanGetValue(kCFBooleanFalse),
           CFGetTypeID(kCFBooleanTrue) == CFBooleanGetTypeID());
    printf("null type: %d\n", CFGetTypeID(kCFNull) == CFNullGetTypeID());
}

static void data(void)
{
    const UInt8 bytes[] = {1, 2, 3, 4, 5, 6, 7, 8};
    CFDataRef d = CFDataCreate(NULL, bytes, sizeof(bytes));
    const UInt8 *p = CFDataGetBytePtr(d);
    printf("data length %ld bytes %d %d stable %d\n", (long)CFDataGetLength(d), p[0], p[7], p == CFDataGetBytePtr(d));
    UInt8 part[3];
    CFDataGetBytes(d, CFRangeMake(2, 3), part);
    printf("range: %d %d %d\n", part[0], part[1], part[2]);
    CFMutableDataRef m = CFDataCreateMutableCopy(NULL, 0, d);
    CFDataAppendBytes(m, bytes, 4);
    UInt8 *w = CFDataGetMutableBytePtr(m);
    w[0] = 99;
    CFDataGetBytes(m, CFRangeMake(0, 1), part);
    printf("mutable length %ld first %d last %d\n", (long)CFDataGetLength(m), part[0], CFDataGetBytePtr(m)[11]);
    CFDataReplaceBytes(m, CFRangeMake(1, 2), (const UInt8 *)"\x10\x11\x12", 3);
    CFDataDeleteBytes(m, CFRangeMake(5, 2));
    CFDataSetLength(m, 6);
    p = CFDataGetBytePtr(m);
    printf("edited: %d %d %d %d %d %d len %ld\n", p[0], p[1], p[2], p[3], p[4], p[5], (long)CFDataGetLength(m));
    CFDataIncreaseLength(m, 2);
    printf("increased: %ld zero %d\n", (long)CFDataGetLength(m), CFDataGetBytePtr(m)[7]);
    printf("equal: %d %d\n", CFEqual(d, m), CFEqual(d, CFDataCreateCopy(NULL, d)));
    UInt8 *heap = malloc(4);
    memcpy(heap, "abcd", 4);
    CFDataRef nc = CFDataCreateWithBytesNoCopy(NULL, heap, 4, kCFAllocatorMalloc);
    printf("nocopy pointer kept: %d\n", CFDataGetBytePtr(nc) == heap);
    CFRelease(nc);
    static UInt8 fixed[4] = {9, 8, 7, 6};
    nc = CFDataCreateWithBytesNoCopy(NULL, fixed, 4, kCFAllocatorNull);
    printf("nocopy null deallocator: %d %d\n", CFDataGetBytePtr(nc) == fixed, CFDataGetBytePtr(nc)[3]);
    CFRelease(nc);
    CFDataRef needle = CFDataCreate(NULL, bytes + 4, 2);
    CFRange r = CFDataFind(d, needle, CFRangeMake(0, 8), 0);
    printf("find: %ld %ld\n", (long)r.location, (long)r.length);
    CFRelease(needle);
    CFRelease(m);
    CFRelease(d);
}

static void times(void)
{
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    printf("now is after 2020: %d\n", now > 600000000.0);
    CFTimeZoneRef gmt = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, 0);
    CFAbsoluteTime t = 123456789.5;
    CFGregorianDate g = CFAbsoluteTimeGetGregorianDate(t, gmt);
    printf("gregorian: %d-%02d-%02d %02d:%02d:%04.1f\n", (int)g.year, g.month, g.day, g.hour, g.minute, g.second);
    printf("back: %.1f valid %d\n", CFGregorianDateGetAbsoluteTime(g, gmt), CFGregorianDateIsValid(g, kCFGregorianAllUnits));
    printf("day of week %d day of year %d week %d\n", (int)CFAbsoluteTimeGetDayOfWeek(t, gmt), (int)CFAbsoluteTimeGetDayOfYear(t, gmt),
           (int)CFAbsoluteTimeGetWeekOfYear(t, gmt));
    CFGregorianUnits units = {0, 1, 2, 3, 0, 30.0};
    CFAbsoluteTime later = CFAbsoluteTimeAddGregorianUnits(t, gmt, units);
    printf("added: %.1f\n", later - t);
    CFGregorianUnits diff = CFAbsoluteTimeGetDifferenceAsGregorianUnits(later, t, gmt, kCFGregorianAllUnits);
    printf("difference: %d %d %d %d %d %.1f\n", (int)diff.years, (int)diff.months, (int)diff.days, (int)diff.hours, (int)diff.minutes,
           diff.seconds);
    printf("gmt offset: %.0f dst %d\n", CFTimeZoneGetSecondsFromGMT(gmt, t), CFTimeZoneIsDaylightSavingTime(gmt, t));
    CFTimeZoneRef ny = CFTimeZoneCreateWithName(NULL, CFSTR("America/New_York"), true);
    printf("new york: %.0f dst %d\n", CFTimeZoneGetSecondsFromGMT(ny, t), CFTimeZoneIsDaylightSavingTime(ny, t));
    show("tz name", CFTimeZoneGetName(ny));
    CFStringRef abbreviation = CFTimeZoneCopyAbbreviation(ny, t);
    show("tz abbreviation", abbreviation);
    CFRelease(abbreviation);
    CFTimeZoneRef def = CFTimeZoneCopyDefault();
    printf("default tz exists: %d\n", def != NULL && CFGetTypeID(def) == CFTimeZoneGetTypeID());
    CFRelease(def);
    CFDateRef a = CFDateCreate(NULL, t);
    CFDateRef b = CFDateCreate(NULL, later);
    printf("date: %.1f interval %.1f compare %ld\n", CFDateGetAbsoluteTime(a), CFDateGetTimeIntervalSinceDate(b, a), (long)CFDateCompare(a, b, NULL));
    CFRelease(a);
    CFRelease(b);
    CFRelease(ny);
    CFRelease(gmt);
}

static void uuids(void)
{
    CFUUIDRef u = CFUUIDCreateWithBytes(NULL, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0, 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef);
    CFStringRef s = CFUUIDCreateString(NULL, u);
    show("uuid", s);
    CFUUIDBytes b = CFUUIDGetUUIDBytes(u);
    printf("uuid bytes: %02x %02x %02x\n", b.byte0, b.byte7, b.byte15);
    CFUUIDRef parsed = CFUUIDCreateFromString(NULL, s);
    printf("parsed equal: %d\n", CFEqual(parsed, u));
    CFUUIDRef constant = CFUUIDGetConstantUUIDWithBytes(NULL, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0, 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef);
    CFUUIDRef again = CFUUIDGetConstantUUIDWithBytes(NULL, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0, 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef);
    printf("constant uuid unique: %d equal %d\n", constant == again, CFEqual(constant, u));
    CFUUIDRef from_bytes = CFUUIDCreateFromUUIDBytes(NULL, b);
    printf("from bytes equal: %d\n", CFEqual(from_bytes, u));
    CFUUIDRef random = CFUUIDCreate(NULL);
    printf("random differs: %d\n", !CFEqual(random, u));
    CFRelease(random);
    CFRelease(from_bytes);
    CFRelease(parsed);
    CFRelease(s);
    CFRelease(u);
}

static void urls(void)
{
    CFURLRef u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/Users/someone/Documents/file name.txt"), kCFURLPOSIXPathStyle, false);
    show("url string", CFURLGetString(u));
    CFStringRef last = CFURLCopyLastPathComponent(u);
    CFStringRef ext = CFURLCopyPathExtension(u);
    show("last", last);
    show("extension", ext);
    CFURLRef parent = CFURLCreateCopyDeletingLastPathComponent(NULL, u);
    CFStringRef path = CFURLCopyFileSystemPath(parent, kCFURLPOSIXPathStyle);
    show("parent", path);
    printf("parent is directory: %d\n", CFURLHasDirectoryPath(parent));
    CFURLRef child = CFURLCreateCopyAppendingPathComponent(NULL, parent, CFSTR("other"), true);
    char buffer[256];
    printf("fs rep: %d %s\n", CFURLGetFileSystemRepresentation(child, true, (UInt8 *)buffer, sizeof(buffer)), buffer);
    CFURLRef web = CFURLCreateWithString(NULL, CFSTR("http://user@example.com:8080/a/b.html?x=1#frag"), NULL);
    CFStringRef scheme = CFURLCopyScheme(web), host = CFURLCopyHostName(web), query = CFURLCopyQueryString(web, NULL),
                fragment = CFURLCopyFragment(web, NULL), web_path = CFURLCopyPath(web);
    show("scheme", scheme);
    show("host", host);
    show("query", query);
    show("fragment", fragment);
    show("path", web_path);
    printf("port: %d\n", (int)CFURLGetPortNumber(web));
    CFURLRef relative = CFURLCreateWithString(NULL, CFSTR("../c.png"), web);
    CFURLRef absolute = CFURLCopyAbsoluteURL(relative);
    show("absolute", CFURLGetString(absolute));
    CFURLRef from_bytes = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)"/tmp/x/", 7, true);
    show("from fs rep", CFURLGetString(from_bytes));
    CFStringRef escaped = CFURLCreateStringByAddingPercentEscapes(NULL, CFSTR("a b&c"), NULL, CFSTR("&"), kCFStringEncodingUTF8);
    show("escaped", escaped);
    CFStringRef unescaped = CFURLCreateStringByReplacingPercentEscapes(NULL, escaped, CFSTR(""));
    show("unescaped", unescaped);
    CFRelease(unescaped);
    CFRelease(escaped);
    CFRelease(from_bytes);
    CFRelease(absolute);
    CFRelease(relative);
    CFRelease(web_path);
    CFRelease(fragment);
    CFRelease(query);
    CFRelease(host);
    CFRelease(scheme);
    CFRelease(web);
    CFRelease(child);
    CFRelease(path);
    CFRelease(parent);
    CFRelease(ext);
    CFRelease(last);
    CFRelease(u);
}

static void plists(void)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int v = 7;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &v);
    CFDictionarySetValue(d, CFSTR("number"), n);
    CFDictionarySetValue(d, CFSTR("flag"), kCFBooleanTrue);
    CFDictionarySetValue(d, CFSTR("name"), CFSTR("Peg"));
    CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(a, CFSTR("one"));
    CFArrayAppendValue(a, n);
    CFDictionarySetValue(d, CFSTR("list"), a);
    CFDataRef blob = CFDataCreate(NULL, (const UInt8 *)"\x00\x01\x02", 3);
    CFDictionarySetValue(d, CFSTR("blob"), blob);
    printf("valid xml plist: %d\n", CFPropertyListIsValid(d, kCFPropertyListXMLFormat_v1_0));
    CFDataRef xml = CFPropertyListCreateXMLData(NULL, d);
    printf("xml has header: %d\n", CFDataGetLength(xml) > 40 && memcmp(CFDataGetBytePtr(xml), "<?xml", 5) == 0);
    CFStringRef error = NULL;
    CFPropertyListRef back = CFPropertyListCreateFromXMLData(NULL, xml, kCFPropertyListImmutable, &error);
    printf("round trip equal: %d error %d\n", CFEqual(back, d), error != NULL);
    show("name", CFDictionaryGetValue(back, CFSTR("name")));
    CFArrayRef list = CFDictionaryGetValue(back, CFSTR("list"));
    printf("list count %ld\n", (long)CFArrayGetCount(list));
    CFDataRef binary = CFPropertyListCreateData(NULL, d, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
    CFPropertyListFormat format = 0;
    CFPropertyListRef back2 = CFPropertyListCreateWithData(NULL, binary, kCFPropertyListMutableContainers, &format, NULL);
    printf("binary round trip: %d format %d\n", CFEqual(back2, d), (int)format);
    CFDataRef bad = CFDataCreate(NULL, (const UInt8 *)"<plist><dict><key>", 18);
    CFPropertyListRef none = CFPropertyListCreateFromXMLData(NULL, bad, kCFPropertyListImmutable, &error);
    printf("bad plist: %d error string %d\n", none != NULL, error != NULL);
    if (error) CFRelease(error);
    CFPropertyListRef deep = CFPropertyListCreateDeepCopy(NULL, d, kCFPropertyListImmutable);
    printf("deep copy equal: %d\n", CFEqual(deep, d));
    CFRelease(deep);
    CFRelease(bad);
    CFRelease(back2);
    CFRelease(binary);
    CFRelease(back);
    CFRelease(xml);
    CFRelease(blob);
    CFRelease(a);
    CFRelease(n);
    CFRelease(d);
}

static void errors(void)
{
    const void *keys[] = {kCFErrorDescriptionKey};
    const void *values[] = {CFSTR("it broke")};
    CFErrorRef e = CFErrorCreateWithUserInfoKeysAndValues(NULL, kCFErrorDomainPOSIX, 2, keys, values, 1);
    show("error domain", CFErrorGetDomain(e));
    printf("error code: %ld\n", (long)CFErrorGetCode(e));
    CFDictionaryRef info = CFErrorCopyUserInfo(e);
    show("error info", CFDictionaryGetValue(info, kCFErrorDescriptionKey));
    CFRelease(info);
    CFRelease(e);
}

static void formatters(void)
{
    CFLocaleRef locale = CFLocaleCreate(NULL, CFSTR("en_US"));
    show("locale id", CFLocaleGetIdentifier(locale));
    show("locale decimal", CFLocaleGetValue(locale, kCFLocaleDecimalSeparator));
    CFNumberFormatterRef f = CFNumberFormatterCreate(NULL, locale, kCFNumberFormatterDecimalStyle);
    int score = 1234567;
    CFStringRef s = CFNumberFormatterCreateStringWithValue(NULL, f, kCFNumberIntType, &score);
    show("formatted score", s);
    CFRelease(s);
    double value = 0;
    CFRange r = CFRangeMake(0, 5);
    printf("parsed: %d %.1f\n", CFNumberFormatterGetValueFromString(f, CFSTR("1,500"), &r, kCFNumberDoubleType, &value), value);
    CFRelease(f);
    CFDateFormatterRef df = CFDateFormatterCreate(NULL, locale, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);
    CFDateFormatterSetFormat(df, CFSTR("yyyy-MM-dd HH:mm"));
    CFTimeZoneRef gmt = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, 0);
    CFDateFormatterSetProperty(df, kCFDateFormatterTimeZone, gmt);
    s = CFDateFormatterCreateStringWithAbsoluteTime(NULL, df, 123456789.0);
    show("formatted date", s);
    CFAbsoluteTime at = 0;
    printf("parsed date: %d %.0f\n", CFDateFormatterGetAbsoluteTimeFromString(df, s, NULL, &at), at);
    CFRelease(s);
    CFRelease(gmt);
    CFRelease(df);
    CFRelease(locale);
}

int main(void)
{
    numbers();
    data();
    times();
    uuids();
    urls();
    plists();
    errors();
    formatters();
    return 0;
}
