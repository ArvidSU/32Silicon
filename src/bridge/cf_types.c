#include "cf.h"
#include "window.h"
#include "../log.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#define ALLOC(i) cf_allocator_in(A(c, i))

static void *obj(struct gcall *c, unsigned i)
{
    const void *o = CFA(c, i);
    if (!o && A(c, i)) s32_warn("%s: argument %u (0x%08x) is not a CoreFoundation object", bridge_current_name(c), i, A(c, i));
    return (void *)(uintptr_t)o;
}

static double arg_double(const struct gcall *c, unsigned i)
{
    return AD(c, i);
}

static int guest_number_type(uint32_t type, CFNumberType *host)
{
    switch (type) {
    case kCFNumberSInt8Type: case kCFNumberCharType: *host = (CFNumberType)type; return 1;
    case kCFNumberSInt16Type: case kCFNumberShortType: *host = (CFNumberType)type; return 2;
    case kCFNumberSInt32Type: case kCFNumberIntType: *host = (CFNumberType)type; return 4;
    case kCFNumberSInt64Type: case kCFNumberLongLongType: *host = (CFNumberType)type; return 8;
    case kCFNumberFloat32Type: case kCFNumberFloatType: *host = (CFNumberType)type; return 4;
    case kCFNumberFloat64Type: case kCFNumberDoubleType: *host = (CFNumberType)type; return 8;
    case kCFNumberLongType: case kCFNumberCFIndexType: case kCFNumberNSIntegerType: *host = kCFNumberSInt32Type; return 4;
    case kCFNumberCGFloatType: *host = kCFNumberFloat32Type; return 4;
    default: *host = kCFNumberSInt32Type; return 0;
    }
}

static uint32_t number_type_out(CFNumberType host)
{
    switch (host) {
    case kCFNumberLongType: case kCFNumberCFIndexType: case kCFNumberNSIntegerType: return kCFNumberSInt64Type;
    case kCFNumberCGFloatType: return kCFNumberFloat64Type;
    default: return (uint32_t)host;
    }
}

static int number_type_size(uint32_t type)
{
    CFNumberType host;
    int size = guest_number_type(type, &host);
    return size ? size : 4;
}

BRIDGE(b_CFNumberGetTypeID) { R32(c, (uint32_t)CFNumberGetTypeID()); }

BRIDGE(b_CFNumberCreate)
{
    CFNumberType host;
    int size = guest_number_type(A(c, 1), &host);
    if (!size || !A(c, 2)) {
        R32(c, 0);
        return;
    }
    uint8_t buffer[16] = {0};
    memcpy(buffer, AP(c, 2), (size_t)size);
    RGIVE(c, CFNumberCreate(ALLOC(0), host, buffer));
}

BRIDGE(b_CFNumberGetValue)
{
    CFNumberRef n = obj(c, 0);
    CFNumberType host;
    int size = guest_number_type(A(c, 1), &host);
    if (!n || !size || !A(c, 2)) {
        RBOOL(c, 0);
        return;
    }
    uint8_t buffer[16] = {0};
    Boolean exact = CFNumberGetValue(n, host, buffer);
    memcpy(AP(c, 2), buffer, (size_t)size);
    RBOOL(c, exact);
}

BRIDGE(b_CFNumberGetType)
{
    CFNumberRef n = obj(c, 0);
    R32(c, n ? number_type_out(CFNumberGetType(n)) : 0);
}

BRIDGE(b_CFNumberGetByteSize)
{
    CFNumberRef n = obj(c, 0);
    R32(c, n ? (uint32_t)number_type_size(number_type_out(CFNumberGetType(n))) : 0);
}

BRIDGE(b_CFNumberIsFloatType)
{
    CFNumberRef n = obj(c, 0);
    RBOOL(c, n && CFNumberIsFloatType(n));
}

BRIDGE(b_CFNumberCompare)
{
    CFNumberRef a = obj(c, 0), b = obj(c, 1);
    if (!a || !b) {
        R32(c, (uint32_t)(a ? kCFCompareGreaterThan : b ? kCFCompareLessThan : kCFCompareEqualTo));
        return;
    }
    R32(c, (uint32_t)(int32_t)CFNumberCompare(a, b, NULL));
}

BRIDGE(b_CFBooleanGetTypeID) { R32(c, (uint32_t)CFBooleanGetTypeID()); }

BRIDGE(b_CFBooleanGetValue)
{
    const void *b = obj(c, 0);
    RBOOL(c, b && CFGetTypeID(b) == CFBooleanGetTypeID() && CFBooleanGetValue(b));
}

BRIDGE(b_CFDataGetTypeID) { R32(c, (uint32_t)CFDataGetTypeID()); }

BRIDGE(b_CFDataCreate)
{
    int32_t n = (int32_t)A(c, 2);
    RGIVE(c, CFDataCreate(ALLOC(0), n > 0 ? AP(c, 1) : NULL, n > 0 ? n : 0));
}

BRIDGE(b_CFDataCreateWithBytesNoCopy)
{
    int32_t n = (int32_t)A(c, 2);
    if (n <= 0 || !A(c, 1)) {
        RGIVE(c, CFDataCreate(ALLOC(0), NULL, 0));
        return;
    }
    RGIVE(c, CFDataCreateWithBytesNoCopy(ALLOC(0), AP(c, 1), n, cf_deallocator_in(A(c, 3))));
}

BRIDGE(b_CFDataCreateCopy)
{
    CFDataRef d = obj(c, 1);
    RGIVE(c, d ? CFDataCreateCopy(ALLOC(0), d) : NULL);
}

BRIDGE(b_CFDataCreateMutable) { RGIVE(c, CFDataCreateMutable(ALLOC(0), (int32_t)A(c, 1))); }

BRIDGE(b_CFDataCreateMutableCopy)
{
    CFDataRef d = obj(c, 2);
    RGIVE(c, d ? CFDataCreateMutableCopy(ALLOC(0), (int32_t)A(c, 1), d) : CFDataCreateMutable(ALLOC(0), (int32_t)A(c, 1)));
}

BRIDGE(b_CFDataGetLength)
{
    CFDataRef d = obj(c, 0);
    R32(c, d ? cf_clamp_index(CFDataGetLength(d)) : 0);
}

static uint32_t empty_cell;

static uint32_t data_pointer(CFDataRef d, int mutable_)
{
    const UInt8 *p = CFDataGetBytePtr(d);
    CFIndex n = CFDataGetLength(d);
    if (p && h_in_guest(p)) return h2g(p);
    if (!p || n <= 0) {
        if (!empty_cell) empty_cell = bridge_data_alloc(16);
        return empty_cell;
    }
    if (mutable_) s32_warn("CFDataGetMutableBytePtr on data stored in host memory; guest writes will not reach it");
    return cf_guest_copy(d, CF_COPY_BYTES, p, (uint32_t)n);
}

BRIDGE(b_CFDataGetBytePtr)
{
    CFDataRef d = obj(c, 0);
    R32(c, d ? data_pointer(d, 0) : 0);
}

BRIDGE(b_CFDataGetMutableBytePtr)
{
    CFDataRef d = obj(c, 0);
    R32(c, d ? data_pointer(d, 1) : 0);
}

BRIDGE(b_CFDataGetBytes)
{
    CFDataRef d = obj(c, 0);
    CFRange r = cf_checked_range(c, 1, d ? CFDataGetLength(d) : 0);
    if (d && A(c, 3) && r.length > 0 && r.location >= 0 && r.location + r.length <= CFDataGetLength(d))
        CFDataGetBytes(d, r, AP(c, 3));
}

BRIDGE(b_CFDataSetLength)
{
    CFMutableDataRef d = (CFMutableDataRef)obj(c, 0);
    if (d) CFDataSetLength(d, (int32_t)A(c, 1));
}

BRIDGE(b_CFDataIncreaseLength)
{
    CFMutableDataRef d = (CFMutableDataRef)obj(c, 0);
    if (d) CFDataIncreaseLength(d, (int32_t)A(c, 1));
}

BRIDGE(b_CFDataAppendBytes)
{
    CFMutableDataRef d = (CFMutableDataRef)obj(c, 0);
    int32_t n = (int32_t)A(c, 2);
    if (d && n > 0) CFDataAppendBytes(d, AP(c, 1), n);
}

BRIDGE(b_CFDataReplaceBytes)
{
    CFMutableDataRef d = (CFMutableDataRef)obj(c, 0);
    int32_t n = (int32_t)A(c, 4);
    if (d) CFDataReplaceBytes(d, cf_checked_range(c, 1, CFDataGetLength(d)), n > 0 ? AP(c, 3) : NULL, n > 0 ? n : 0);
}

BRIDGE(b_CFDataDeleteBytes)
{
    CFMutableDataRef d = (CFMutableDataRef)obj(c, 0);
    if (d) CFDataDeleteBytes(d, cf_checked_range(c, 1, CFDataGetLength(d)));
}

BRIDGE(b_CFDataFind)
{
    CFDataRef d = obj(c, 0), find = obj(c, 1);
    RRANGE(c, d && find ? CFDataFind(d, find, cf_checked_range(c, 2, CFDataGetLength(d)), A(c, 4)) : CFRangeMake(kCFNotFound, 0));
}

BRIDGE(b_CFAbsoluteTimeGetCurrent) { RD(c, CFAbsoluteTimeGetCurrent()); }

BRIDGE(b_CFDateGetTypeID) { R32(c, (uint32_t)CFDateGetTypeID()); }
BRIDGE(b_CFDateCreate) { RGIVE(c, CFDateCreate(ALLOC(0), arg_double(c, 1))); }

BRIDGE(b_CFDateGetAbsoluteTime)
{
    CFDateRef d = obj(c, 0);
    RD(c, d ? CFDateGetAbsoluteTime(d) : 0.0);
}

BRIDGE(b_CFDateGetTimeIntervalSinceDate)
{
    CFDateRef d = obj(c, 0), other = obj(c, 1);
    RD(c, d && other ? CFDateGetTimeIntervalSinceDate(d, other) : 0.0);
}

BRIDGE(b_CFDateCompare)
{
    CFDateRef a = obj(c, 0), b = obj(c, 1);
    R32(c, a && b ? (uint32_t)(int32_t)CFDateCompare(a, b, NULL) : 0);
}

static void write_gregorian_date(uint32_t out, CFGregorianDate d)
{
    gw32(out, (uint32_t)d.year);
    gw8(out + 4, (uint8_t)d.month);
    gw8(out + 5, (uint8_t)d.day);
    gw8(out + 6, (uint8_t)d.hour);
    gw8(out + 7, (uint8_t)d.minute);
    memcpy(g2h(out + 8), &d.second, 8);
}

static CFGregorianDate read_gregorian_date(const uint32_t *words)
{
    CFGregorianDate d;
    const uint8_t *b = (const uint8_t *)words;
    int32_t year;
    memcpy(&year, b, 4);
    d.year = year;
    d.month = (SInt8)b[4];
    d.day = (SInt8)b[5];
    d.hour = (SInt8)b[6];
    d.minute = (SInt8)b[7];
    memcpy(&d.second, b + 8, 8);
    return d;
}

static void write_units(uint32_t out, CFGregorianUnits u)
{
    gw32(out, (uint32_t)u.years);
    gw32(out + 4, (uint32_t)u.months);
    gw32(out + 8, (uint32_t)u.days);
    gw32(out + 12, (uint32_t)u.hours);
    gw32(out + 16, (uint32_t)u.minutes);
    memcpy(g2h(out + 20), &u.seconds, 8);
}

static CFGregorianUnits read_units(const uint32_t *words)
{
    CFGregorianUnits u;
    u.years = (int32_t)words[0];
    u.months = (int32_t)words[1];
    u.days = (int32_t)words[2];
    u.hours = (int32_t)words[3];
    u.minutes = (int32_t)words[4];
    memcpy(&u.seconds, &words[5], 8);
    return u;
}

BRIDGE(b_CFAbsoluteTimeGetGregorianDate)
{
    CFGregorianDate d = CFAbsoluteTimeGetGregorianDate(arg_double(c, 1), CFA(c, 3));
    if (A(c, 0)) write_gregorian_date(A(c, 0), d);
    c->pop = 4;
    R32(c, A(c, 0));
}

BRIDGE(b_CFGregorianDateGetAbsoluteTime) { RD(c, CFGregorianDateGetAbsoluteTime(read_gregorian_date(c->args), CFA(c, 4))); }
BRIDGE(b_CFGregorianDateIsValid) { RBOOL(c, CFGregorianDateIsValid(read_gregorian_date(c->args), A(c, 4))); }
BRIDGE(b_CFAbsoluteTimeGetDayOfWeek) { R32(c, (uint32_t)CFAbsoluteTimeGetDayOfWeek(arg_double(c, 0), CFA(c, 2))); }
BRIDGE(b_CFAbsoluteTimeGetDayOfYear) { R32(c, (uint32_t)CFAbsoluteTimeGetDayOfYear(arg_double(c, 0), CFA(c, 2))); }
BRIDGE(b_CFAbsoluteTimeGetWeekOfYear) { R32(c, (uint32_t)CFAbsoluteTimeGetWeekOfYear(arg_double(c, 0), CFA(c, 2))); }

BRIDGE(b_CFAbsoluteTimeAddGregorianUnits)
{
    RD(c, CFAbsoluteTimeAddGregorianUnits(arg_double(c, 0), CFA(c, 2), read_units(c->args + 3)));
}

BRIDGE(b_CFAbsoluteTimeGetDifferenceAsGregorianUnits)
{
    CFGregorianUnits u = CFAbsoluteTimeGetDifferenceAsGregorianUnits(arg_double(c, 1), arg_double(c, 3), CFA(c, 5), A(c, 6));
    if (A(c, 0)) write_units(A(c, 0), u);
    c->pop = 4;
    R32(c, A(c, 0));
}

BRIDGE(b_CFTimeZoneGetTypeID) { R32(c, (uint32_t)CFTimeZoneGetTypeID()); }
BRIDGE(b_CFTimeZoneCopyDefault) { RGIVE(c, CFTimeZoneCopyDefault()); }
BRIDGE(b_CFTimeZoneCopySystem) { RGIVE(c, CFTimeZoneCopySystem()); }
BRIDGE(b_CFTimeZoneResetSystem) { (void)c; CFTimeZoneResetSystem(); }

BRIDGE(b_CFTimeZoneSetDefault)
{
    CFTimeZoneRef tz = obj(c, 0);
    if (tz) CFTimeZoneSetDefault(tz);
}

BRIDGE(b_CFTimeZoneCreateWithName)
{
    CFStringRef name = obj(c, 1);
    RGIVE(c, name ? CFTimeZoneCreateWithName(ALLOC(0), name, (Boolean)A(c, 2)) : NULL);
}

BRIDGE(b_CFTimeZoneCreateWithTimeIntervalFromGMT)
{
    RGIVE(c, CFTimeZoneCreateWithTimeIntervalFromGMT(ALLOC(0), round(arg_double(c, 1) / 60) * 60));
}

static uint64_t big_endian(const uint8_t *p, size_t n)
{
    uint64_t v = 0;
    while (n--) v = v << 8 | *p++;
    return v;
}

static const char *zone_file_abbreviation(CFDataRef data, int64_t at, int32_t offset, int dst)
{
    enum { HEADER = 44 };
    const uint8_t *p = data ? CFDataGetBytePtr(data) : NULL, *end = p ? p + CFDataGetLength(data) : NULL;
    size_t wide = 4;
    for (;;) {
        if (!p || end - p < HEADER || memcmp(p, "TZif", 4)) return NULL;
        size_t n[6];
        for (int k = 0; k < 6; ++k) n[k] = (size_t)big_endian(p + 20 + 4 * k, 4);
        size_t times = n[3], types = n[4], chars = n[5];
        size_t size = times * wide + times + types * 6 + chars + n[2] * (wide + 4) + n[1] + n[0];
        if (size > (size_t)(end - p) - HEADER) return NULL;
        if (wide == 4 && p[4] >= '2') {
            p += HEADER + size;
            wide = 8;
            continue;
        }
        const uint8_t *when = p + HEADER, *index = when + times * wide, *type = index + times, *text = type + types * 6;
        const uint8_t *found = NULL;
        for (size_t k = 0; k < types; ++k)
            if ((int32_t)big_endian(type + 6 * k, 4) == offset && type[6 * k + 4] == dst) found = type + 6 * k;
        for (size_t k = 0; k < times; ++k) {
            int64_t start = wide == 8 ? (int64_t)big_endian(when + 8 * k, 8) : (int32_t)big_endian(when + 4 * k, 4);
            const uint8_t *t = type + 6 * index[k];
            if (start <= at && index[k] < types && (int32_t)big_endian(t, 4) == offset && t[4] == dst) found = t;
        }
        return found && found[5] < chars && memchr(text + found[5], 0, chars - found[5]) ? (const char *)text + found[5] : NULL;
    }
}

CFStringRef cf_zone_abbreviation(CFTimeZoneRef tz, CFAbsoluteTime at)
{
    int32_t offset = (int32_t)CFTimeZoneGetSecondsFromGMT(tz, at);
    CFStringRef name = CFTimeZoneGetName(tz);
    if (CFStringFind(name, CFSTR("/"), 0).length && !CFStringHasPrefix(name, CFSTR("Etc/"))) {
        const char *text = zone_file_abbreviation(CFTimeZoneGetData(tz), (int64_t)floor(at + kCFAbsoluteTimeIntervalSince1970), offset,
                                                  CFTimeZoneIsDaylightSavingTime(tz, at));
        if (text && isalpha((unsigned char)*text)) return CFStringCreateWithCString(NULL, text, kCFStringEncodingASCII);
    }
    int32_t minutes = abs(offset) / 60;
    return CFStringCreateWithFormat(NULL, NULL, CFSTR("GMT%c%02d:%02d"), offset < 0 ? '-' : '+', minutes / 60, minutes % 60);
}

BRIDGE(b_CFTimeZoneGetName)
{
    CFTimeZoneRef tz = obj(c, 0);
    RCF(c, tz ? CFTimeZoneGetName(tz) : NULL);
}

BRIDGE(b_CFTimeZoneGetData)
{
    CFTimeZoneRef tz = obj(c, 0);
    RCF(c, tz ? CFTimeZoneGetData(tz) : NULL);
}

BRIDGE(b_CFTimeZoneGetSecondsFromGMT)
{
    CFTimeZoneRef tz = obj(c, 0);
    RD(c, tz ? CFTimeZoneGetSecondsFromGMT(tz, arg_double(c, 1)) : 0.0);
}

BRIDGE(b_CFTimeZoneCopyAbbreviation)
{
    CFTimeZoneRef tz = obj(c, 0);
    RGIVE(c, tz ? cf_zone_abbreviation(tz, arg_double(c, 1)) : NULL);
}

BRIDGE(b_CFTimeZoneIsDaylightSavingTime)
{
    CFTimeZoneRef tz = obj(c, 0);
    RBOOL(c, tz && CFTimeZoneIsDaylightSavingTime(tz, arg_double(c, 1)));
}

BRIDGE(b_CFTimeZoneGetDaylightSavingTimeOffset)
{
    CFTimeZoneRef tz = obj(c, 0);
    RD(c, tz ? CFTimeZoneGetDaylightSavingTimeOffset(tz, arg_double(c, 1)) : 0.0);
}

BRIDGE(b_CFTimeZoneGetNextDaylightSavingTimeTransition)
{
    CFTimeZoneRef tz = obj(c, 0);
    RD(c, tz ? CFTimeZoneGetNextDaylightSavingTimeTransition(tz, arg_double(c, 1)) : 0.0);
}

BRIDGE(b_CFTimeZoneCopyKnownNames) { RGIVE(c, CFTimeZoneCopyKnownNames()); }
BRIDGE(b_CFTimeZoneCopyAbbreviationDictionary) { RGIVE(c, CFTimeZoneCopyAbbreviationDictionary()); }

BRIDGE(b_CFTimeZoneCopyLocalizedName)
{
    CFTimeZoneRef tz = obj(c, 0);
    RGIVE(c, tz ? CFTimeZoneCopyLocalizedName(tz, (CFTimeZoneNameStyle)A(c, 1), CFA(c, 2)) : NULL);
}

BRIDGE(b_CFLocaleGetTypeID) { R32(c, (uint32_t)CFLocaleGetTypeID()); }
BRIDGE(b_CFLocaleCopyCurrent) { RGIVE(c, CFLocaleCopyCurrent()); }

BRIDGE(b_CFLocaleGetSystem)
{
    CFLocaleRef l = CFLocaleGetSystem();
    cf_make_immortal(l);
    RCF(c, l);
}

BRIDGE(b_CFLocaleCreate)
{
    CFStringRef id = obj(c, 1);
    RGIVE(c, id ? CFLocaleCreate(ALLOC(0), id) : NULL);
}

BRIDGE(b_CFLocaleCreateCopy)
{
    CFLocaleRef l = obj(c, 1);
    RGIVE(c, l ? CFLocaleCreateCopy(ALLOC(0), l) : NULL);
}

BRIDGE(b_CFLocaleGetIdentifier)
{
    CFLocaleRef l = obj(c, 0);
    RCF(c, l ? CFLocaleGetIdentifier(l) : NULL);
}

BRIDGE(b_CFLocaleGetValue)
{
    CFLocaleRef l = obj(c, 0);
    CFStringRef key = obj(c, 1);
    CFTypeRef value = l && key ? CFLocaleGetValue(l, key) : NULL;
    if (value && CFEqual(key, kCFLocaleGroupingSeparator) && CFEqual(value, CFSTR("\u202f"))) value = CFSTR("\u00a0");
    if (value && CFEqual(key, kCFLocaleCollationIdentifier) && !CFStringFind(CFLocaleGetIdentifier(l), CFSTR("collation="), 0).length) value = NULL;
    RCF(c, value);
}

BRIDGE(b_CFLocaleCopyDisplayNameForPropertyValue)
{
    CFLocaleRef l = obj(c, 0);
    CFStringRef key = obj(c, 1), value = obj(c, 2);
    RGIVE(c, l && key && value ? CFLocaleCopyDisplayNameForPropertyValue(l, key, value) : NULL);
}

BRIDGE(b_CFLocaleCopyPreferredLanguages) { RGIVE(c, CFLocaleCopyPreferredLanguages()); }
BRIDGE(b_CFLocaleCopyAvailableLocaleIdentifiers) { RGIVE(c, CFLocaleCopyAvailableLocaleIdentifiers()); }
BRIDGE(b_CFLocaleCopyISOLanguageCodes) { RGIVE(c, CFLocaleCopyISOLanguageCodes()); }
BRIDGE(b_CFLocaleCopyISOCountryCodes) { RGIVE(c, CFLocaleCopyISOCountryCodes()); }

BRIDGE(b_CFLocaleCreateCanonicalLocaleIdentifierFromString)
{
    CFStringRef s = obj(c, 1);
    RGIVE(c, s ? CFLocaleCreateCanonicalLocaleIdentifierFromString(ALLOC(0), s) : NULL);
}

BRIDGE(b_CFLocaleCreateCanonicalLanguageIdentifierFromString)
{
    CFStringRef s = obj(c, 1);
    RGIVE(c, s ? CFLocaleCreateCanonicalLanguageIdentifierFromString(ALLOC(0), s) : NULL);
}

BRIDGE(b_CFNumberFormatterGetTypeID) { R32(c, (uint32_t)CFNumberFormatterGetTypeID()); }

BRIDGE(b_CFNumberFormatterCreate)
{
    RGIVE(c, CFNumberFormatterCreate(ALLOC(0), CFA(c, 1), (CFNumberFormatterStyle)A(c, 2)));
}

BRIDGE(b_CFNumberFormatterGetLocale)
{
    CFNumberFormatterRef f = obj(c, 0);
    RCF(c, f ? CFNumberFormatterGetLocale(f) : NULL);
}

BRIDGE(b_CFNumberFormatterGetStyle)
{
    CFNumberFormatterRef f = obj(c, 0);
    R32(c, f ? (uint32_t)CFNumberFormatterGetStyle(f) : 0);
}

BRIDGE(b_CFNumberFormatterGetFormat)
{
    CFNumberFormatterRef f = obj(c, 0);
    RCF(c, f ? CFNumberFormatterGetFormat(f) : NULL);
}

BRIDGE(b_CFNumberFormatterSetFormat)
{
    CFNumberFormatterRef f = obj(c, 0);
    CFStringRef s = obj(c, 1);
    if (f && s) CFNumberFormatterSetFormat(f, s);
}

BRIDGE(b_CFNumberFormatterCreateStringWithNumber)
{
    CFNumberFormatterRef f = obj(c, 1);
    CFNumberRef n = obj(c, 2);
    RGIVE(c, cf_plain_spaces(f && n ? CFNumberFormatterCreateStringWithNumber(ALLOC(0), f, n) : NULL, 0x00a0));
}

BRIDGE(b_CFNumberFormatterCreateStringWithValue)
{
    CFNumberFormatterRef f = obj(c, 1);
    CFNumberType host;
    int size = guest_number_type(A(c, 2), &host);
    if (!f || !size || !A(c, 3)) {
        R32(c, 0);
        return;
    }
    uint8_t buffer[16] = {0};
    memcpy(buffer, AP(c, 3), (size_t)size);
    RGIVE(c, cf_plain_spaces(CFNumberFormatterCreateStringWithValue(ALLOC(0), f, host, buffer), 0x00a0));
}

static CFRange *read_range(uint32_t address, CFRange *storage)
{
    if (!address) return NULL;
    *storage = CFRangeMake((int32_t)gr32(address), (int32_t)gr32(address + 4));
    return storage;
}

BRIDGE(b_CFNumberFormatterCreateNumberFromString)
{
    CFNumberFormatterRef f = obj(c, 1);
    CFStringRef s = obj(c, 2);
    CFRange storage;
    CFRange *r = read_range(A(c, 3), &storage);
    CFNumberRef n = f && s ? CFNumberFormatterCreateNumberFromString(ALLOC(0), f, s, r, A(c, 4)) : NULL;
    if (r) gw_range(A(c, 3), *r);
    RCF(c, n);
}

BRIDGE(b_CFNumberFormatterGetValueFromString)
{
    CFNumberFormatterRef f = obj(c, 0);
    CFStringRef s = obj(c, 1);
    CFNumberType host;
    int size = guest_number_type(A(c, 3), &host);
    CFRange storage;
    CFRange *r = read_range(A(c, 2), &storage);
    uint8_t buffer[16] = {0};
    Boolean ok = f && s && size && CFNumberFormatterGetValueFromString(f, s, r, host, buffer);
    if (r) gw_range(A(c, 2), *r);
    if (ok && A(c, 4)) memcpy(AP(c, 4), buffer, (size_t)size);
    RBOOL(c, ok);
}

BRIDGE(b_CFNumberFormatterSetProperty)
{
    CFNumberFormatterRef f = obj(c, 0);
    CFStringRef key = obj(c, 1);
    if (f && key) CFNumberFormatterSetProperty(f, key, CFA(c, 2));
}

static CFTypeRef plain_value(CFTypeRef value, UniChar space)
{
    return value && CFGetTypeID(value) == CFStringGetTypeID() ? cf_plain_spaces(value, space) : value;
}

BRIDGE(b_CFNumberFormatterCopyProperty)
{
    CFNumberFormatterRef f = obj(c, 0);
    CFStringRef key = obj(c, 1);
    RGIVE(c, plain_value(f && key ? CFNumberFormatterCopyProperty(f, key) : NULL, 0x00a0));
}

/* the narrow no-break space of newer locale data is in no old font; takes over the reference it is given */
CFStringRef cf_plain_spaces(CFStringRef text, UniChar to)
{
    static const UniChar narrow = 0x202f;
    if (!text) return NULL;
    CFStringRef from = CFStringCreateWithCharacters(NULL, &narrow, 1), space = CFStringCreateWithCharacters(NULL, &to, 1);
    CFRange found;
    if (CFStringFindWithOptions(text, from, CFRangeMake(0, CFStringGetLength(text)), 0, &found)) {
        CFMutableStringRef copy = CFStringCreateMutableCopy(NULL, 0, text);
        CFStringFindAndReplace(copy, from, space, CFRangeMake(0, CFStringGetLength(copy)), 0);
        CFRelease(text);
        text = copy;
    }
    CFRelease(from);
    CFRelease(space);
    return text;
}

BRIDGE(b_CFDateFormatterGetTypeID) { R32(c, (uint32_t)CFDateFormatterGetTypeID()); }

BRIDGE(b_CFDateFormatterCreate)
{
    RGIVE(c, CFDateFormatterCreate(ALLOC(0), CFA(c, 1), (CFDateFormatterStyle)A(c, 2), (CFDateFormatterStyle)A(c, 3)));
}

BRIDGE(b_CFDateFormatterGetFormat)
{
    CFDateFormatterRef f = obj(c, 0);
    CFStringRef format = f ? CFDateFormatterGetFormat(f) : NULL, plain = format ? cf_plain_spaces(CFRetain(format), ' ') : NULL;
    if (plain != format) CFAutorelease(plain);
    else if (plain) CFRelease(plain);
    RCF(c, plain);
}

BRIDGE(b_CFDateFormatterSetFormat)
{
    CFDateFormatterRef f = obj(c, 0);
    CFStringRef s = obj(c, 1);
    if (f && s) CFDateFormatterSetFormat(f, s);
}

BRIDGE(b_CFDateFormatterGetLocale)
{
    CFDateFormatterRef f = obj(c, 0);
    RCF(c, f ? CFDateFormatterGetLocale(f) : NULL);
}

BRIDGE(b_CFDateFormatterCreateStringWithDate)
{
    CFDateFormatterRef f = obj(c, 1);
    CFDateRef d = obj(c, 2);
    RGIVE(c, cf_plain_spaces(f && d ? CFDateFormatterCreateStringWithDate(ALLOC(0), f, d) : NULL, ' '));
}

BRIDGE(b_CFDateFormatterCreateStringWithAbsoluteTime)
{
    CFDateFormatterRef f = obj(c, 1);
    RGIVE(c, cf_plain_spaces(f ? CFDateFormatterCreateStringWithAbsoluteTime(ALLOC(0), f, arg_double(c, 2)) : NULL, ' '));
}

BRIDGE(b_CFDateFormatterCreateDateFromString)
{
    CFDateFormatterRef f = obj(c, 1);
    CFStringRef s = obj(c, 2);
    CFRange storage;
    CFRange *r = read_range(A(c, 3), &storage);
    CFDateRef d = f && s ? CFDateFormatterCreateDateFromString(ALLOC(0), f, s, r) : NULL;
    if (r) gw_range(A(c, 3), *r);
    RCF(c, d);
}

BRIDGE(b_CFDateFormatterGetAbsoluteTimeFromString)
{
    CFDateFormatterRef f = obj(c, 0);
    CFStringRef s = obj(c, 1);
    CFRange storage;
    CFRange *r = read_range(A(c, 2), &storage);
    CFAbsoluteTime at = 0;
    Boolean ok = f && s && CFDateFormatterGetAbsoluteTimeFromString(f, s, r, &at);
    if (r) gw_range(A(c, 2), *r);
    if (ok && A(c, 3)) memcpy(AP(c, 3), &at, 8);
    RBOOL(c, ok);
}

BRIDGE(b_CFDateFormatterSetProperty)
{
    CFDateFormatterRef f = obj(c, 0);
    CFStringRef key = obj(c, 1);
    if (f && key) CFDateFormatterSetProperty(f, key, CFA(c, 2));
}

BRIDGE(b_CFDateFormatterCopyProperty)
{
    CFDateFormatterRef f = obj(c, 0);
    CFStringRef key = obj(c, 1);
    RGIVE(c, plain_value(f && key ? CFDateFormatterCopyProperty(f, key) : NULL, ' '));
}

BRIDGE(b_CFDateFormatterCreateDateFormatFromTemplate)
{
    CFStringRef template = obj(c, 1);
    RGIVE(c, cf_plain_spaces(template ? CFDateFormatterCreateDateFormatFromTemplate(ALLOC(0), template, A(c, 2), obj(c, 3)) : NULL, ' '));
}

BRIDGE(b_CFUUIDGetTypeID) { R32(c, (uint32_t)CFUUIDGetTypeID()); }
BRIDGE(b_CFUUIDCreate) { RGIVE(c, CFUUIDCreate(ALLOC(0))); }

static CFUUIDBytes bytes_from_words(const uint32_t *w)
{
    CFUUIDBytes b;
    UInt8 *p = (UInt8 *)&b;
    for (int k = 0; k < 16; ++k) p[k] = (UInt8)w[k];
    return b;
}

BRIDGE(b_CFUUIDCreateWithBytes)
{
    CFUUIDBytes b = bytes_from_words(c->args + 1);
    RGIVE(c, CFUUIDCreateFromUUIDBytes(ALLOC(0), b));
}

BRIDGE(b_CFUUIDGetConstantUUIDWithBytes)
{
    const uint32_t *w = c->args + 1;
    CFUUIDRef u = CFUUIDGetConstantUUIDWithBytes(NULL, (UInt8)w[0], (UInt8)w[1], (UInt8)w[2], (UInt8)w[3], (UInt8)w[4],
                                                 (UInt8)w[5], (UInt8)w[6], (UInt8)w[7], (UInt8)w[8], (UInt8)w[9],
                                                 (UInt8)w[10], (UInt8)w[11], (UInt8)w[12], (UInt8)w[13], (UInt8)w[14],
                                                 (UInt8)w[15]);
    cf_make_immortal(u);
    RCF(c, u);
}

BRIDGE(b_CFUUIDCreateFromUUIDBytes)
{
    CFUUIDBytes b;
    memcpy(&b, c->args + 1, 16);
    RGIVE(c, CFUUIDCreateFromUUIDBytes(ALLOC(0), b));
}

BRIDGE(b_CFUUIDCreateFromString)
{
    CFStringRef s = obj(c, 1);
    RGIVE(c, s ? CFUUIDCreateFromString(ALLOC(0), s) : NULL);
}

BRIDGE(b_CFUUIDCreateString)
{
    CFUUIDRef u = obj(c, 1);
    RGIVE(c, u ? CFUUIDCreateString(ALLOC(0), u) : NULL);
}

BRIDGE(b_CFUUIDGetUUIDBytes)
{
    CFUUIDRef u = obj(c, 1);
    CFUUIDBytes b;
    memset(&b, 0, sizeof(b));
    if (u) b = CFUUIDGetUUIDBytes(u);
    if (A(c, 0)) memcpy(AP(c, 0), &b, 16);
    c->pop = 4;
    R32(c, A(c, 0));
}

static void store_error_string(uint32_t address, CFStringRef error)
{
    if (address) gw32(address, cf_give(error));
    else if (error) CFRelease(error);
}

static void store_error(uint32_t address, CFErrorRef error)
{
    if (address) gw32(address, s32_cf_to_guest(error));
    else if (error) CFRelease(error);
}

BRIDGE(b_CFPropertyListCreateFromXMLData)
{
    CFDataRef d = obj(c, 1);
    CFStringRef error = NULL;
    CFPropertyListRef p = d ? CFPropertyListCreateFromXMLData(ALLOC(0), d, A(c, 2), &error) : NULL;
    store_error_string(A(c, 3), error);
    RGIVE(c, p);
}

BRIDGE(b_CFPropertyListCreateXMLData)
{
    CFPropertyListRef p = cf_plist_of_objects(obj(c, 1));
    RGIVE(c, p ? CFPropertyListCreateXMLData(ALLOC(0), p) : NULL);
    if (p) CFRelease(p);
}

BRIDGE(b_CFPropertyListCreateDeepCopy)
{
    CFPropertyListRef p = cf_plist_of_objects(obj(c, 1));
    RGIVE(c, p ? CFPropertyListCreateDeepCopy(ALLOC(0), p, A(c, 2)) : NULL);
    if (p) CFRelease(p);
}

BRIDGE(b_CFPropertyListIsValid)
{
    CFPropertyListRef p = cf_plist_of_objects(obj(c, 0));
    RBOOL(c, p && CFPropertyListIsValid(p, (CFPropertyListFormat)A(c, 1)));
    if (p) CFRelease(p);
}

BRIDGE(b_CFPropertyListWriteToStream)
{
    CFPropertyListRef p = cf_plist_of_objects(obj(c, 0));
    CFWriteStreamRef s = obj(c, 1);
    CFStringRef error = NULL;
    CFIndex n = p && s ? CFPropertyListWriteToStream(p, s, (CFPropertyListFormat)A(c, 2), &error) : 0;
    store_error_string(A(c, 3), error);
    R32(c, cf_clamp_index(n));
    if (p) CFRelease(p);
}

BRIDGE(b_CFPropertyListCreateFromStream)
{
    CFReadStreamRef s = obj(c, 1);
    CFPropertyListFormat format = 0;
    CFStringRef error = NULL;
    CFPropertyListRef p = s ? CFPropertyListCreateFromStream(ALLOC(0), s, (int32_t)A(c, 2), A(c, 3), &format, &error) : NULL;
    if (A(c, 4)) gw32(A(c, 4), (uint32_t)format);
    store_error_string(A(c, 5), error);
    RGIVE(c, p);
}

BRIDGE(b_CFPropertyListCreateWithData)
{
    CFDataRef d = obj(c, 1);
    CFPropertyListFormat format = 0;
    CFErrorRef error = NULL;
    CFPropertyListRef p = d ? CFPropertyListCreateWithData(ALLOC(0), d, A(c, 2), &format, &error) : NULL;
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)format);
    store_error(A(c, 4), error);
    RGIVE(c, p);
}

BRIDGE(b_CFPropertyListCreateWithStream)
{
    CFReadStreamRef s = obj(c, 1);
    CFPropertyListFormat format = 0;
    CFErrorRef error = NULL;
    CFPropertyListRef p = s ? CFPropertyListCreateWithStream(ALLOC(0), s, (int32_t)A(c, 2), A(c, 3), &format, &error) : NULL;
    if (A(c, 4)) gw32(A(c, 4), (uint32_t)format);
    store_error(A(c, 5), error);
    RGIVE(c, p);
}

BRIDGE(b_CFPropertyListCreateData)
{
    CFPropertyListRef p = cf_plist_of_objects(obj(c, 1));
    CFErrorRef error = NULL;
    CFDataRef d = p ? CFPropertyListCreateData(ALLOC(0), p, (CFPropertyListFormat)A(c, 2), A(c, 3), &error) : NULL;
    store_error(A(c, 4), error);
    RCF(c, d);
    if (p) CFRelease(p);
}

BRIDGE(b_CFPropertyListWrite)
{
    CFPropertyListRef p = cf_plist_of_objects(obj(c, 0));
    CFWriteStreamRef s = obj(c, 1);
    CFErrorRef error = NULL;
    CFIndex n = p && s ? CFPropertyListWrite(p, s, (CFPropertyListFormat)A(c, 2), A(c, 3), &error) : 0;
    store_error(A(c, 4), error);
    R32(c, cf_clamp_index(n));
    if (p) CFRelease(p);
}

BRIDGE(b_CFErrorGetTypeID) { R32(c, (uint32_t)CFErrorGetTypeID()); }

BRIDGE(b_CFErrorCreate)
{
    CFStringRef domain = obj(c, 1);
    RGIVE(c, domain ? CFErrorCreate(ALLOC(0), domain, (int32_t)A(c, 2), CFA(c, 3)) : NULL);
}

BRIDGE(b_CFErrorCreateWithUserInfoKeysAndValues)
{
    CFStringRef domain = obj(c, 1);
    int32_t n = (int32_t)A(c, 5);
    if (!domain) {
        R32(c, 0);
        return;
    }
    const void **keys = n > 0 ? calloc((size_t)n, sizeof(*keys)) : NULL;
    const void **values = n > 0 ? calloc((size_t)n, sizeof(*values)) : NULL;
    for (int32_t k = 0; k < n; ++k) {
        keys[k] = s32_cf_from_guest(gr32(A(c, 3) + 4 * (uint32_t)k));
        values[k] = s32_cf_from_guest(gr32(A(c, 4) + 4 * (uint32_t)k));
    }
    RGIVE(c, CFErrorCreateWithUserInfoKeysAndValues(ALLOC(0), domain, (int32_t)A(c, 2), keys, values, n > 0 ? n : 0));
    free(keys);
    free(values);
}

BRIDGE(b_CFErrorGetDomain)
{
    CFErrorRef e = obj(c, 0);
    RCF(c, e ? CFErrorGetDomain(e) : NULL);
}

BRIDGE(b_CFErrorGetCode)
{
    CFErrorRef e = obj(c, 0);
    R32(c, e ? cf_clamp_index(CFErrorGetCode(e)) : 0);
}

BRIDGE(b_CFErrorCopyUserInfo)
{
    CFErrorRef e = obj(c, 0);
    RGIVE(c, e ? CFErrorCopyUserInfo(e) : NULL);
}

BRIDGE(b_CFErrorCopyDescription)
{
    CFErrorRef e = obj(c, 0);
    RGIVE(c, e ? CFErrorCopyDescription(e) : NULL);
}

BRIDGE(b_CFErrorCopyFailureReason)
{
    CFErrorRef e = obj(c, 0);
    RGIVE(c, e ? CFErrorCopyFailureReason(e) : NULL);
}

BRIDGE(b_CFErrorCopyRecoverySuggestion)
{
    CFErrorRef e = obj(c, 0);
    RGIVE(c, e ? CFErrorCopyRecoverySuggestion(e) : NULL);
}

static void log_alert(CFStringRef header, CFStringRef message)
{
    char h[512] = "", m[1024] = "";
    if (header) CFStringGetCString(header, h, sizeof(h), kCFStringEncodingUTF8);
    if (message) CFStringGetCString(message, m, sizeof(m), kCFStringEncodingUTF8);
    fflush(stdout);
    fprintf(stderr, "32silicon: alert \"%s\": %s\n", h, m);
    fflush(stderr);
}

BRIDGE(b_CFUserNotificationDisplayNotice)
{
    CFStringRef header = CFA(c, 6), message = CFA(c, 7);
    log_alert(header, message);
    SInt32 result = 0;
    if (!s32_headless())
        result = CFUserNotificationDisplayNotice(arg_double(c, 0), A(c, 2), CFA(c, 3), CFA(c, 4), CFA(c, 5), header, message,
                                                 CFA(c, 8));
    R32(c, (uint32_t)result);
}

#define CONST_OBJECT(sym) \
    static void init_##sym(uint32_t a) \
    { \
        cf_make_immortal(sym); \
        gw32(a, s32_cf_to_guest(sym)); \
    }
#define CONST_DEF(sym) BDATA("_" #sym, 4, init_##sym),

#define CONSTANTS(X) \
    X(kCFBooleanTrue) X(kCFBooleanFalse) X(kCFNumberPositiveInfinity) X(kCFNumberNegativeInfinity) X(kCFNumberNaN) \
    X(kCFLocaleIdentifier) X(kCFLocaleLanguageCode) X(kCFLocaleCountryCode) X(kCFLocaleScriptCode) \
    X(kCFLocaleVariantCode) X(kCFLocaleExemplarCharacterSet) X(kCFLocaleCalendarIdentifier) X(kCFLocaleCalendar) \
    X(kCFLocaleCollationIdentifier) X(kCFLocaleUsesMetricSystem) X(kCFLocaleMeasurementSystem) \
    X(kCFLocaleDecimalSeparator) X(kCFLocaleGroupingSeparator) X(kCFLocaleCurrencySymbol) X(kCFLocaleCurrencyCode) \
    X(kCFLocaleCurrentLocaleDidChangeNotification) X(kCFGregorianCalendar) \
    X(kCFNumberFormatterCurrencyCode) X(kCFNumberFormatterDecimalSeparator) \
    X(kCFNumberFormatterCurrencyDecimalSeparator) X(kCFNumberFormatterAlwaysShowDecimalSeparator) \
    X(kCFNumberFormatterGroupingSeparator) X(kCFNumberFormatterUseGroupingSeparator) \
    X(kCFNumberFormatterPercentSymbol) X(kCFNumberFormatterZeroSymbol) X(kCFNumberFormatterNaNSymbol) \
    X(kCFNumberFormatterInfinitySymbol) X(kCFNumberFormatterMinusSign) X(kCFNumberFormatterPlusSign) \
    X(kCFNumberFormatterCurrencySymbol) X(kCFNumberFormatterExponentSymbol) X(kCFNumberFormatterMinIntegerDigits) \
    X(kCFNumberFormatterMaxIntegerDigits) X(kCFNumberFormatterMinFractionDigits) \
    X(kCFNumberFormatterMaxFractionDigits) X(kCFNumberFormatterGroupingSize) \
    X(kCFNumberFormatterSecondaryGroupingSize) X(kCFNumberFormatterRoundingMode) \
    X(kCFNumberFormatterRoundingIncrement) X(kCFNumberFormatterFormatWidth) X(kCFNumberFormatterPaddingPosition) \
    X(kCFNumberFormatterPaddingCharacter) X(kCFNumberFormatterDefaultFormat) X(kCFNumberFormatterMultiplier) \
    X(kCFNumberFormatterPositivePrefix) X(kCFNumberFormatterPositiveSuffix) X(kCFNumberFormatterNegativePrefix) \
    X(kCFNumberFormatterNegativeSuffix) X(kCFNumberFormatterPerMillSymbol) \
    X(kCFNumberFormatterInternationalCurrencySymbol) X(kCFDateFormatterIsLenient) X(kCFDateFormatterTimeZone) \
    X(kCFDateFormatterCalendarName) X(kCFDateFormatterDefaultFormat) X(kCFDateFormatterTwoDigitStartDate) \
    X(kCFDateFormatterDefaultDate) X(kCFDateFormatterCalendar) X(kCFDateFormatterEraSymbols) \
    X(kCFDateFormatterMonthSymbols) X(kCFDateFormatterShortMonthSymbols) X(kCFDateFormatterWeekdaySymbols) \
    X(kCFDateFormatterShortWeekdaySymbols) X(kCFDateFormatterAMSymbol) X(kCFDateFormatterPMSymbol) \
    X(kCFErrorDomainPOSIX) X(kCFErrorDomainOSStatus) X(kCFErrorDomainMach) X(kCFErrorDomainCocoa) \
    X(kCFErrorLocalizedDescriptionKey) X(kCFErrorLocalizedFailureReasonKey) \
    X(kCFErrorLocalizedRecoverySuggestionKey) X(kCFErrorDescriptionKey) X(kCFErrorUnderlyingErrorKey) \
    X(kCFUserNotificationIconURLKey) X(kCFUserNotificationSoundURLKey) X(kCFUserNotificationLocalizationURLKey) \
    X(kCFUserNotificationAlertHeaderKey) X(kCFUserNotificationAlertMessageKey) \
    X(kCFUserNotificationDefaultButtonTitleKey) X(kCFUserNotificationAlternateButtonTitleKey) \
    X(kCFUserNotificationOtherButtonTitleKey) X(kCFTimeZoneSystemTimeZoneDidChangeNotification)

CONSTANTS(CONST_OBJECT)

static const struct bridge_def defs[] = {
    CONSTANTS(CONST_DEF)
    BFN("_CFNumberGetTypeID", b_CFNumberGetTypeID),
    BFN("_CFNumberCreate", b_CFNumberCreate),
    BFN("_CFNumberGetValue", b_CFNumberGetValue),
    BFN("_CFNumberGetType", b_CFNumberGetType),
    BFN("_CFNumberGetByteSize", b_CFNumberGetByteSize),
    BFN("_CFNumberIsFloatType", b_CFNumberIsFloatType),
    BFN("_CFNumberCompare", b_CFNumberCompare),
    BFN("_CFBooleanGetTypeID", b_CFBooleanGetTypeID),
    BFN("_CFBooleanGetValue", b_CFBooleanGetValue),
    BFN("_CFDataGetTypeID", b_CFDataGetTypeID),
    BFN("_CFDataCreate", b_CFDataCreate),
    BFN("_CFDataCreateWithBytesNoCopy", b_CFDataCreateWithBytesNoCopy),
    BFN("_CFDataCreateCopy", b_CFDataCreateCopy),
    BFN("_CFDataCreateMutable", b_CFDataCreateMutable),
    BFN("_CFDataCreateMutableCopy", b_CFDataCreateMutableCopy),
    BFN("_CFDataGetLength", b_CFDataGetLength),
    BFN("_CFDataGetBytePtr", b_CFDataGetBytePtr),
    BFN("_CFDataGetMutableBytePtr", b_CFDataGetMutableBytePtr),
    BFN("_CFDataGetBytes", b_CFDataGetBytes),
    BFN("_CFDataSetLength", b_CFDataSetLength),
    BFN("_CFDataIncreaseLength", b_CFDataIncreaseLength),
    BFN("_CFDataAppendBytes", b_CFDataAppendBytes),
    BFN("_CFDataReplaceBytes", b_CFDataReplaceBytes),
    BFN("_CFDataDeleteBytes", b_CFDataDeleteBytes),
    BFN("_CFDataFind", b_CFDataFind),
    BFN("_CFAbsoluteTimeGetCurrent", b_CFAbsoluteTimeGetCurrent),
    BFN("_CFDateGetTypeID", b_CFDateGetTypeID),
    BFN("_CFDateCreate", b_CFDateCreate),
    BFN("_CFDateGetAbsoluteTime", b_CFDateGetAbsoluteTime),
    BFN("_CFDateGetTimeIntervalSinceDate", b_CFDateGetTimeIntervalSinceDate),
    BFN("_CFDateCompare", b_CFDateCompare),
    BFN("_CFAbsoluteTimeGetGregorianDate", b_CFAbsoluteTimeGetGregorianDate),
    BFN("_CFGregorianDateGetAbsoluteTime", b_CFGregorianDateGetAbsoluteTime),
    BFN("_CFGregorianDateIsValid", b_CFGregorianDateIsValid),
    BFN("_CFAbsoluteTimeGetDayOfWeek", b_CFAbsoluteTimeGetDayOfWeek),
    BFN("_CFAbsoluteTimeGetDayOfYear", b_CFAbsoluteTimeGetDayOfYear),
    BFN("_CFAbsoluteTimeGetWeekOfYear", b_CFAbsoluteTimeGetWeekOfYear),
    BFN("_CFAbsoluteTimeAddGregorianUnits", b_CFAbsoluteTimeAddGregorianUnits),
    BFN("_CFAbsoluteTimeGetDifferenceAsGregorianUnits", b_CFAbsoluteTimeGetDifferenceAsGregorianUnits),
    BFN("_CFTimeZoneGetTypeID", b_CFTimeZoneGetTypeID),
    BFN("_CFTimeZoneCopyDefault", b_CFTimeZoneCopyDefault),
    BFN("_CFTimeZoneCopySystem", b_CFTimeZoneCopySystem),
    BFN("_CFTimeZoneResetSystem", b_CFTimeZoneResetSystem),
    BFN("_CFTimeZoneSetDefault", b_CFTimeZoneSetDefault),
    BFN("_CFTimeZoneCreateWithName", b_CFTimeZoneCreateWithName),
    BFN("_CFTimeZoneCreateWithTimeIntervalFromGMT", b_CFTimeZoneCreateWithTimeIntervalFromGMT),
    BFN("_CFTimeZoneGetName", b_CFTimeZoneGetName),
    BFN("_CFTimeZoneGetData", b_CFTimeZoneGetData),
    BFN("_CFTimeZoneGetSecondsFromGMT", b_CFTimeZoneGetSecondsFromGMT),
    BFN("_CFTimeZoneCopyAbbreviation", b_CFTimeZoneCopyAbbreviation),
    BFN("_CFTimeZoneIsDaylightSavingTime", b_CFTimeZoneIsDaylightSavingTime),
    BFN("_CFTimeZoneGetDaylightSavingTimeOffset", b_CFTimeZoneGetDaylightSavingTimeOffset),
    BFN("_CFTimeZoneGetNextDaylightSavingTimeTransition", b_CFTimeZoneGetNextDaylightSavingTimeTransition),
    BFN("_CFTimeZoneCopyKnownNames", b_CFTimeZoneCopyKnownNames),
    BFN("_CFTimeZoneCopyAbbreviationDictionary", b_CFTimeZoneCopyAbbreviationDictionary),
    BFN("_CFTimeZoneCopyLocalizedName", b_CFTimeZoneCopyLocalizedName),
    BFN("_CFLocaleGetTypeID", b_CFLocaleGetTypeID),
    BFN("_CFLocaleCopyCurrent", b_CFLocaleCopyCurrent),
    BFN("_CFLocaleGetSystem", b_CFLocaleGetSystem),
    BFN("_CFLocaleCreate", b_CFLocaleCreate),
    BFN("_CFLocaleCreateCopy", b_CFLocaleCreateCopy),
    BFN("_CFLocaleGetIdentifier", b_CFLocaleGetIdentifier),
    BFN("_CFLocaleGetValue", b_CFLocaleGetValue),
    BFN("_CFLocaleCopyDisplayNameForPropertyValue", b_CFLocaleCopyDisplayNameForPropertyValue),
    BFN("_CFLocaleCopyPreferredLanguages", b_CFLocaleCopyPreferredLanguages),
    BFN("_CFLocaleCopyAvailableLocaleIdentifiers", b_CFLocaleCopyAvailableLocaleIdentifiers),
    BFN("_CFLocaleCopyISOLanguageCodes", b_CFLocaleCopyISOLanguageCodes),
    BFN("_CFLocaleCopyISOCountryCodes", b_CFLocaleCopyISOCountryCodes),
    BFN("_CFLocaleCreateCanonicalLocaleIdentifierFromString", b_CFLocaleCreateCanonicalLocaleIdentifierFromString),
    BFN("_CFLocaleCreateCanonicalLanguageIdentifierFromString", b_CFLocaleCreateCanonicalLanguageIdentifierFromString),
    BFN("_CFNumberFormatterGetTypeID", b_CFNumberFormatterGetTypeID),
    BFN("_CFNumberFormatterCreate", b_CFNumberFormatterCreate),
    BFN("_CFNumberFormatterGetLocale", b_CFNumberFormatterGetLocale),
    BFN("_CFNumberFormatterGetStyle", b_CFNumberFormatterGetStyle),
    BFN("_CFNumberFormatterGetFormat", b_CFNumberFormatterGetFormat),
    BFN("_CFNumberFormatterSetFormat", b_CFNumberFormatterSetFormat),
    BFN("_CFNumberFormatterCreateStringWithNumber", b_CFNumberFormatterCreateStringWithNumber),
    BFN("_CFNumberFormatterCreateStringWithValue", b_CFNumberFormatterCreateStringWithValue),
    BFN("_CFNumberFormatterCreateNumberFromString", b_CFNumberFormatterCreateNumberFromString),
    BFN("_CFNumberFormatterGetValueFromString", b_CFNumberFormatterGetValueFromString),
    BFN("_CFNumberFormatterSetProperty", b_CFNumberFormatterSetProperty),
    BFN("_CFNumberFormatterCopyProperty", b_CFNumberFormatterCopyProperty),
    BFN("_CFDateFormatterGetTypeID", b_CFDateFormatterGetTypeID),
    BFN("_CFDateFormatterCreate", b_CFDateFormatterCreate),
    BFN("_CFDateFormatterGetFormat", b_CFDateFormatterGetFormat),
    BFN("_CFDateFormatterSetFormat", b_CFDateFormatterSetFormat),
    BFN("_CFDateFormatterGetLocale", b_CFDateFormatterGetLocale),
    BFN("_CFDateFormatterCreateStringWithDate", b_CFDateFormatterCreateStringWithDate),
    BFN("_CFDateFormatterCreateStringWithAbsoluteTime", b_CFDateFormatterCreateStringWithAbsoluteTime),
    BFN("_CFDateFormatterCreateDateFromString", b_CFDateFormatterCreateDateFromString),
    BFN("_CFDateFormatterGetAbsoluteTimeFromString", b_CFDateFormatterGetAbsoluteTimeFromString),
    BFN("_CFDateFormatterSetProperty", b_CFDateFormatterSetProperty),
    BFN("_CFDateFormatterCopyProperty", b_CFDateFormatterCopyProperty),
    BFN("_CFDateFormatterCreateDateFormatFromTemplate", b_CFDateFormatterCreateDateFormatFromTemplate),
    BFN("_CFUUIDGetTypeID", b_CFUUIDGetTypeID),
    BFN("_CFUUIDCreate", b_CFUUIDCreate),
    BFN("_CFUUIDCreateWithBytes", b_CFUUIDCreateWithBytes),
    BFN("_CFUUIDGetConstantUUIDWithBytes", b_CFUUIDGetConstantUUIDWithBytes),
    BFN("_CFUUIDCreateFromUUIDBytes", b_CFUUIDCreateFromUUIDBytes),
    BFN("_CFUUIDCreateFromString", b_CFUUIDCreateFromString),
    BFN("_CFUUIDCreateString", b_CFUUIDCreateString),
    BFN("_CFUUIDGetUUIDBytes", b_CFUUIDGetUUIDBytes),
    BFN("_CFPropertyListCreateFromXMLData", b_CFPropertyListCreateFromXMLData),
    BFN("_CFPropertyListCreateXMLData", b_CFPropertyListCreateXMLData),
    BFN("_CFPropertyListCreateDeepCopy", b_CFPropertyListCreateDeepCopy),
    BFN("_CFPropertyListIsValid", b_CFPropertyListIsValid),
    BFN("_CFPropertyListWriteToStream", b_CFPropertyListWriteToStream),
    BFN("_CFPropertyListCreateFromStream", b_CFPropertyListCreateFromStream),
    BFN("_CFPropertyListCreateWithData", b_CFPropertyListCreateWithData),
    BFN("_CFPropertyListCreateWithStream", b_CFPropertyListCreateWithStream),
    BFN("_CFPropertyListCreateData", b_CFPropertyListCreateData),
    BFN("_CFPropertyListWrite", b_CFPropertyListWrite),
    BFN("_CFErrorGetTypeID", b_CFErrorGetTypeID),
    BFN("_CFErrorCreate", b_CFErrorCreate),
    BFN("_CFErrorCreateWithUserInfoKeysAndValues", b_CFErrorCreateWithUserInfoKeysAndValues),
    BFN("_CFErrorGetDomain", b_CFErrorGetDomain),
    BFN("_CFErrorGetCode", b_CFErrorGetCode),
    BFN("_CFErrorCopyUserInfo", b_CFErrorCopyUserInfo),
    BFN("_CFErrorCopyDescription", b_CFErrorCopyDescription),
    BFN("_CFErrorCopyFailureReason", b_CFErrorCopyFailureReason),
    BFN("_CFErrorCopyRecoverySuggestion", b_CFErrorCopyRecoverySuggestion),
    BFN("_CFUserNotificationDisplayNotice", b_CFUserNotificationDisplayNotice),
};

void cf_types_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
