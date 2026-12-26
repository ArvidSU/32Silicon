#include <CoreFoundation/CoreFoundation.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *text(CFTypeRef value)
{
    static char ring[8][600];
    static int turn;
    char *out = ring[turn++ & 7];
    if (!value) return "(null)";
    CFStringRef s = CFGetTypeID(value) == CFStringGetTypeID() ? CFRetain(value) : CFCopyDescription(value);
    if (!CFStringGetCString(s, out, 600, kCFStringEncodingUTF8)) strcpy(out, "(too long)");
    CFRelease(s);
    return out;
}

static CFStringRef vformat(CFMutableStringRef into, CFStringRef format, ...)
{
    va_list list;
    va_start(list, format);
    if (into) CFStringAppendFormatAndArguments(into, NULL, format, list);
    CFStringRef made = into ? NULL : CFStringCreateWithFormatAndArguments(NULL, NULL, format, list);
    va_end(list);
    return made;
}

static int freed;
static void *own_allocate(CFIndex size, CFOptionFlags hint, void *info) { (void)hint; (void)info; return malloc((size_t)size); }
static void own_free(void *pointer, void *info) { ++freed; *(int *)info += 1; free(pointer); }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    CFMutableStringRef m = CFStringCreateMutable(NULL, 0);
    vformat(m, CFSTR("%d %@ %.2f %s %lld|"), 5, CFSTR("obj"), 1.25, "c", 1234567890123LL);
    printf("append %s made %s\n", text(m), text(vformat(NULL, CFSTR("%3$d %1$@ %2$05d"), CFSTR("first"), 42, 7)));
    static const CFStringRef *const ids[] = {&kCFStringTransformStripCombiningMarks, &kCFStringTransformToLatin, &kCFStringTransformFullwidthHalfwidth,
        &kCFStringTransformLatinKatakana, &kCFStringTransformLatinHiragana, &kCFStringTransformHiraganaKatakana, &kCFStringTransformMandarinLatin,
        &kCFStringTransformLatinHangul, &kCFStringTransformLatinCyrillic, &kCFStringTransformLatinGreek, &kCFStringTransformToXMLHex,
        &kCFStringTransformToUnicodeName, &kCFStringTransformStripDiacritics};
    static const char *const inputs[] = {"\xc3\xa9t\xc3\xa9", "\xd0\x9f\xd1\x80\xd0\xb8", "\xef\xbc\xa1\xef\xbc\xa2", "sakura", "sakura", "\xe3\x81\x82\xe3\x81\x84",
        "\xe4\xb8\xad\xe5\x9b\xbd", "hangug", "Moskva", "alpha", "a\xc3\xa9", "\xc3\xa9", "\xc3\xa9\xc3\xb1"};
    for (int k = 0; k < 13; ++k) {
        CFMutableStringRef s = CFStringCreateMutable(NULL, 0);
        CFStringAppendCString(s, inputs[k], kCFStringEncodingUTF8);
        CFRange range = {0, CFStringGetLength(s)};
        Boolean ok = CFStringTransform(s, &range, *ids[k], false);
        printf("transform %d %d %s %ld,%ld\n", k, ok, text(s), range.location, range.length);
    }
    CFMutableStringRef back = CFStringCreateMutableCopy(NULL, 0, CFSTR("sakura"));
    CFStringTransform(back, NULL, kCFStringTransformLatinHiragana, false);
    printf("reverse %d %s", CFStringTransform(back, NULL, kCFStringTransformLatinHiragana, true), text(back));
    printf(" unknown %d\n", CFStringTransform(back, NULL, CFSTR("no such transform"), false));
    static const CFStringNormalizationForm forms[] = {kCFStringNormalizationFormD, kCFStringNormalizationFormKD, kCFStringNormalizationFormC, kCFStringNormalizationFormKC};
    for (int k = 0; k < 4; ++k) {
        CFMutableStringRef s = CFStringCreateMutable(NULL, 0);
        CFStringAppendCString(s, "\xc3\xa9\xef\xac\x81" "e\xcc\x81", kCFStringEncodingUTF8);
        CFStringNormalize(s, forms[k]);
        printf("normal %d:", (int)forms[k]);
        for (CFIndex i = 0; i < CFStringGetLength(s); ++i) printf(" %04x", CFStringGetCharacterAtIndex(s, i));
        printf("\n");
    }
    static const CFOptionFlags options[] = {0, kCFCompareCaseInsensitive, kCFCompareNumerically, kCFCompareNonliteral, kCFCompareDiacriticInsensitive, kCFCompareWidthInsensitive};
    static const char *const pairs[][2] = {{"abc", "ABC"}, {"file10", "file9"}, {"\xc3\xa9", "e\xcc\x81"}, {"caf\xc3\xa9", "cafe"}, {"\xef\xbc\xa1", "A"}, {"abc", "abcd"}};
    for (int p = 0; p < 6; ++p) {
        CFStringRef a = CFStringCreateWithCString(NULL, pairs[p][0], kCFStringEncodingUTF8), b = CFStringCreateWithCString(NULL, pairs[p][1], kCFStringEncodingUTF8);
        printf("compare %d:", p);
        for (int o = 0; o < 6; ++o) printf(" %d", (int)CFStringCompareWithOptions(a, b, CFRangeMake(0, CFStringGetLength(a)), options[o]));
        printf(" part %d\n", (int)CFStringCompareWithOptions(a, b, CFRangeMake(0, 1), kCFCompareCaseInsensitive));
    }
    static const CFStringEncoding encodings[] = {kCFStringEncodingMacRoman, kCFStringEncodingWindowsLatin1, kCFStringEncodingISOLatin1, kCFStringEncodingNextStepLatin,
        kCFStringEncodingASCII, kCFStringEncodingUTF8, kCFStringEncodingUTF16, kCFStringEncodingUTF16LE, kCFStringEncodingShiftJIS, kCFStringEncodingEUC_JP,
        kCFStringEncodingBig5, kCFStringEncodingKOI8_R, kCFStringEncodingGB_18030_2000, kCFStringEncodingWindowsCyrillic};
    for (int k = 0; k < 14; ++k) {
        unsigned long ns = CFStringConvertEncodingToNSStringEncoding(encodings[k]);
        printf("encoding %x ns %lx back %x windows %u name %s\n", (unsigned)encodings[k], ns, (unsigned)CFStringConvertNSStringEncodingToEncoding(ns),
               (unsigned)CFStringConvertEncodingToWindowsCodepage(encodings[k]), text(CFStringConvertEncodingToIANACharSetName(encodings[k])));
    }
    printf("unknown encoding ns %lx cf %x\n", CFStringConvertEncodingToNSStringEncoding(0x7777), (unsigned)CFStringConvertNSStringEncodingToEncoding(99));
    int info = 0;
    CFAllocatorContext context = {0, &info, NULL, NULL, NULL, own_allocate, NULL, own_free, NULL};
    CFAllocatorRef own = CFAllocatorCreate(NULL, &context);
    char *bytes = strdup("some bytes that are not copied");
    CFStringRef s = CFStringCreateWithBytesNoCopy(NULL, (UInt8 *)bytes, 30, kCFStringEncodingASCII, false, own);
    printf("no copy %s", text(s));
    CFRelease(s);
    printf(" freed %d info %d\n", freed, info);
    UniChar *wide = malloc(8);
    memcpy(wide, u"wide", 8);
    s = CFStringCreateWithCharactersNoCopy(NULL, wide, 4, own);
    printf("wide %s", text(s));
    CFRelease(s);
    printf(" freed %d\n", freed);
    unsigned char counted[] = "\006pascal";
    s = CFStringCreateWithPascalStringNoCopy(NULL, counted, kCFStringEncodingMacRoman, kCFAllocatorNull);
    printf("pascal %s length %ld\n", text(s), CFStringGetLength(s));
    printf("file system size %ld for 6, utf8 %ld, roman %ld\n", CFStringGetMaximumSizeOfFileSystemRepresentation(s),
           CFStringGetMaximumSizeForEncoding(6, kCFStringEncodingUTF8), CFStringGetMaximumSizeForEncoding(6, kCFStringEncodingMacRoman));

    CFMutableStringRef wideName = CFStringCreateMutable(NULL, 0);
    CFStringAppendCString(wideName, "\xe4\xb8\xad\xc3\xa9", kCFStringEncodingUTF8);
    printf("file system size %ld for none, %ld for two wide\n", CFStringGetMaximumSizeOfFileSystemRepresentation(CFSTR("")),
           CFStringGetMaximumSizeOfFileSystemRepresentation(wideName));
    CFMutableCharacterSetRef set = CFCharacterSetCreateMutable(NULL);
    CFCharacterSetAddCharactersInRange(set, CFRangeMake('a', 5));
    CFCharacterSetAddCharactersInString(set, CFSTR("xyz"));
    CFCharacterSetAddCharactersInRange(set, CFRangeMake(0x10400, 4));
    printf("set %d %d %d %d", CFCharacterSetIsCharacterMember(set, 'a'), CFCharacterSetIsCharacterMember(set, 'f'), CFCharacterSetIsCharacterMember(set, 'y'),
           CFCharacterSetIsCharacterMember(set, 'A'));
    printf(" long %d %d plane %d %d", CFCharacterSetIsLongCharacterMember(set, 0x10401), CFCharacterSetIsLongCharacterMember(set, 0x10404),
           CFCharacterSetHasMemberInPlane(set, 1), CFCharacterSetHasMemberInPlane(set, 2));
    CFCharacterSetUnion(set, CFCharacterSetGetPredefined(kCFCharacterSetDecimalDigit));
    CFCharacterSetRemoveCharactersInRange(set, CFRangeMake('b', 1));
    printf(" union %d removed %d", CFCharacterSetIsCharacterMember(set, '7'), CFCharacterSetIsCharacterMember(set, 'b'));
    CFCharacterSetInvert(set);
    printf(" inverted %d %d bitmap %ld\n", CFCharacterSetIsCharacterMember(set, 'a'), CFCharacterSetIsCharacterMember(set, 'q'),
           CFDataGetLength(CFCharacterSetCreateBitmapRepresentation(NULL, set)));

    static const char *const languages[] = {"English", "zh_TW", "pt_BR", "French", "EN_us", "no", "Simplified Chinese", "xx-YY", "de-DE.UTF-8", "sr@latin"};
    for (int k = 0; k < 10; ++k) {
        CFStringRef l = CFStringCreateWithCString(NULL, languages[k], kCFStringEncodingUTF8);
        printf("%s: language %s", languages[k], text(CFLocaleCreateCanonicalLanguageIdentifierFromString(NULL, l)));
        printf(" locale %s\n", text(CFLocaleCreateCanonicalLocaleIdentifierFromString(NULL, l)));
    }
    CFLocaleRef us = CFLocaleCreate(NULL, CFSTR("en_US")), de = CFLocaleCreate(NULL, CFSTR("de_DE"));
    printf("country %s %s", text(CFLocaleGetValue(us, kCFLocaleCountryCode)), text(CFLocaleGetValue(de, kCFLocaleCountryCode)));
    printf(" currency %s %s metric %d %d\n", text(CFLocaleGetValue(us, kCFLocaleCurrencyCode)), text(CFLocaleGetValue(de, kCFLocaleCurrencyCode)),
           CFLocaleGetValue(us, kCFLocaleUsesMetricSystem) == kCFBooleanTrue, CFLocaleGetValue(de, kCFLocaleUsesMetricSystem) == kCFBooleanTrue);
    printf("current %d\n", CFGetTypeID(CFLocaleCopyCurrent()) == CFLocaleGetTypeID());

    static const CFNumberFormatterStyle styles[] = {kCFNumberFormatterNoStyle, kCFNumberFormatterDecimalStyle, kCFNumberFormatterCurrencyStyle,
        kCFNumberFormatterPercentStyle, kCFNumberFormatterScientificStyle, kCFNumberFormatterSpellOutStyle};
    double value = 1234.567;
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberDoubleType, &value);
    for (int k = 0; k < 6; ++k) {
        CFNumberFormatterRef f = CFNumberFormatterCreate(NULL, us, styles[k]), g = CFNumberFormatterCreate(NULL, de, styles[k]);
        printf("style %d %s", k, text(CFNumberFormatterCreateStringWithNumber(NULL, f, number)));
        printf(" | %s format %s\n", text(CFNumberFormatterCreateStringWithNumber(NULL, g, number)), text(CFNumberFormatterGetFormat(f)));
    }
    CFNumberFormatterRef f = CFNumberFormatterCreate(NULL, us, kCFNumberFormatterDecimalStyle);
    int one = 1, zero = 0;
    CFNumberFormatterSetProperty(f, kCFNumberFormatterMaxFractionDigits, CFNumberCreate(NULL, kCFNumberIntType, &one));
    printf("one digit %s", text(CFNumberFormatterCreateStringWithNumber(NULL, f, number)));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterMaxFractionDigits, CFNumberCreate(NULL, kCFNumberIntType, &zero));
    CFNumberFormatterSetProperty(f, kCFNumberFormatterUseGroupingSeparator, kCFBooleanFalse);
    printf(" none %s", text(CFNumberFormatterCreateStringWithNumber(NULL, f, number)));
    f = CFNumberFormatterCreate(NULL, us, kCFNumberFormatterCurrencyStyle);
    CFNumberFormatterSetProperty(f, kCFNumberFormatterCurrencyCode, CFSTR("EUR"));
    printf(" euro %s", text(CFNumberFormatterCreateStringWithNumber(NULL, f, number)));
    CFNumberFormatterSetFormat(f, CFSTR("000000.0"));
    printf(" own %s", text(CFNumberFormatterCreateStringWithNumber(NULL, f, number)));
    double parsed = 0;
    CFRange range = {0, 8};
    f = CFNumberFormatterCreate(NULL, de, kCFNumberFormatterDecimalStyle);
    printf(" parse %d", CFNumberFormatterGetValueFromString(f, CFSTR("1.234,56xy"), &range, kCFNumberDoubleType, &parsed));
    printf(" %g range %ld,%ld\n", parsed, range.location, range.length);

    CFTimeZoneRef utc = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, 0);
    static const CFDateFormatterStyle kinds[] = {kCFDateFormatterNoStyle, kCFDateFormatterShortStyle, kCFDateFormatterMediumStyle, kCFDateFormatterLongStyle, kCFDateFormatterFullStyle};
    CFDateRef date = CFDateCreate(NULL, 300000000.5);
    for (int k = 1; k < 5; ++k) {
        CFDateFormatterRef d = CFDateFormatterCreate(NULL, us, kinds[k], kCFDateFormatterNoStyle), t = CFDateFormatterCreate(NULL, de, kinds[k], kinds[k == 1 ? 1 : 0]);
        CFDateFormatterSetProperty(d, kCFDateFormatterTimeZone, utc);
        CFDateFormatterSetProperty(t, kCFDateFormatterTimeZone, utc);
        printf("date %d %s", k, text(CFDateFormatterCreateStringWithDate(NULL, d, date)));
        printf(" | %s\n", text(CFDateFormatterCreateStringWithDate(NULL, t, date)));
    }
    CFDateFormatterRef d = CFDateFormatterCreate(NULL, us, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);
    CFDateFormatterSetProperty(d, kCFDateFormatterTimeZone, utc);
    CFDateFormatterSetFormat(d, CFSTR("yyyy-MM-dd'T'HH:mm:ss.SSS EEE w D"));
    printf("own date %s", text(CFDateFormatterCreateStringWithDate(NULL, d, date)));
    CFDateFormatterSetFormat(d, CFSTR("yyyy-MM-dd HH:mm"));
    CFAbsoluteTime time = 0;
    range = CFRangeMake(0, 16);
    printf(" parsed %d", CFDateFormatterGetAbsoluteTimeFromString(d, CFSTR("2010-07-05 05:20"), &range, &time));
    printf(" %.0f", time);
    printf(" bad %d\n", CFDateFormatterGetAbsoluteTimeFromString(d, CFSTR("yesterday"), NULL, &time));
    CFTimeZoneRef system = CFTimeZoneCopySystem();
    printf("zone %d date type %d\n", system && CFGetTypeID(system) == CFTimeZoneGetTypeID(), CFGetTypeID(date) == CFDateGetTypeID());
    static const char *const constant = "constant";
    CFStringRef made = __CFStringMakeConstantString(constant);
    printf("constant %s same %d count %ld\n", text(made), made == __CFStringMakeConstantString("constant"), CFGetRetainCount(made));
    return 0;
}
