// sdk: 10.6
#include "cf_show.h"

#include <stdlib.h>
#include <wchar.h>

static const char *range(CFRange r)
{
    static char ring[8][40];
    static int turn;
    char *out = ring[turn++ & 7];
    if (r.location == kCFNotFound) strcpy(out, "none");
    else snprintf(out, 40, "%ld+%ld", (long)r.location, (long)r.length);
    return out;
}

static CFDictionaryRef one(const char *key, const char *value)
{
    const void *k = str(key), *v = str(value);
    return CFDictionaryCreate(NULL, &k, &v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void runs(const char *what, CFAttributedStringRef s)
{
    printf("%s: '%s'", what, show(CFAttributedStringGetString(s)));
    for (CFIndex at = 0; at < CFAttributedStringGetLength(s);) {
        CFRange r;
        CFDictionaryRef d = CFAttributedStringGetAttributes(s, at, &r);
        printf(" %s%s", range(r), show(d));
        at = r.location + r.length;
    }
    printf("\n");
}

static void attributed(void)
{
    CFMutableAttributedStringRef m = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(m, CFRangeMake(0, 0), CFSTR("The quick brown fox"));
    CFAttributedStringBeginEditing(m);
    CFAttributedStringSetAttribute(m, CFRangeMake(4, 5), CFSTR("speed"), CFSTR("fast"));
    CFAttributedStringSetAttribute(m, CFRangeMake(8, 7), CFSTR("colour"), CFSTR("brown"));
    CFAttributedStringSetAttribute(m, CFRangeMake(10, 9), CFSTR("speed"), CFSTR("fast"));
    CFAttributedStringEndEditing(m);
    runs("built", m);
    CFRange r = {-5, -5};
    CFTypeRef value = CFAttributedStringGetAttribute(m, 5, CFSTR("speed"), &r);
    printf("speed at 5 %s %s", show(value), range(r));
    value = CFAttributedStringGetAttributeAndLongestEffectiveRange(m, 5, CFSTR("speed"), CFRangeMake(0, 19), &r);
    printf(" longest %s %s", show(value), range(r));
    value = CFAttributedStringGetAttributeAndLongestEffectiveRange(m, 12, CFSTR("speed"), CFRangeMake(11, 5), &r);
    printf(" within 11+5 %s %s", show(value), range(r));
    value = CFAttributedStringGetAttributeAndLongestEffectiveRange(m, 1, CFSTR("speed"), CFRangeMake(0, 19), &r);
    printf(" absent %s %s\n", show(value), range(r));
    CFDictionaryRef d = CFAttributedStringGetAttributesAndLongestEffectiveRange(m, 12, CFRangeMake(0, 14), &r);
    printf("all at 12 %s %s\n", show(d), range(r));
    CFAttributedStringRef part = CFAttributedStringCreateWithSubstring(NULL, m, CFRangeMake(4, 11));
    runs("part", part);
    CFMutableAttributedStringRef copy = CFAttributedStringCreateMutableCopy(NULL, 0, m);
    CFAttributedStringRemoveAttribute(copy, CFRangeMake(0, 10), CFSTR("speed"));
    runs("removed", copy);
    CFAttributedStringSetAttributes(copy, CFRangeMake(0, 9), one("size", "big"), false);
    runs("set some", copy);
    CFAttributedStringSetAttributes(copy, CFRangeMake(6, 9), one("size", "small"), true);
    runs("set only", copy);
    CFAttributedStringReplaceAttributedString(copy, CFRangeMake(0, 3), part);
    runs("replaced", copy);
    CFMutableStringRef text = CFAttributedStringGetMutableString(m);
    if (text) {
        CFStringInsert(text, 6, CFSTR("XX"));
        runs("through its string", m);
        CFStringDelete(text, CFRangeMake(0, 5));
        runs("deleted", m);
    } else {
        printf("no mutable string\n");
    }
    CFAttributedStringRef same = CFAttributedStringCreateCopy(NULL, m);
    printf("copy equal %d length %ld\n", CFEqual(same, m), CFAttributedStringGetLength(same));
}

static void characters(const char *what, CFCharacterSetRef set)
{
    printf("%s:", what);
    for (UniChar c = 1; c < 0x250; ++c)
        if (CFCharacterSetIsCharacterMember(set, c) && (c > 0x7f || c < 0x20 || c == '\\')) printf(" %x", c);
        else if (CFCharacterSetIsCharacterMember(set, c)) printf(" %c", c);
    printf("\n");
}

static void sets(void)
{
    CFCharacterSetRef set = CFCharacterSetCreateWithCharactersInRange(NULL, CFRangeMake('f', 6));
    CFCharacterSetRef text = CFCharacterSetCreateWithCharactersInString(NULL, str("game\xc3\xa9 \xe2\x82\xac"));
    characters("range", set);
    characters("string", text);
    CFMutableCharacterSetRef m = CFCharacterSetCreateMutableCopy(NULL, text);
    CFCharacterSetAddCharactersInRange(m, CFRangeMake('0', 10));
    CFCharacterSetRemoveCharactersInString(m, CFSTR("a59"));
    characters("changed", m);
    printf("superset of string %d string of it %d euro %d\n", CFCharacterSetIsSupersetOfSet(m, text), CFCharacterSetIsSupersetOfSet(text, m), CFCharacterSetIsCharacterMember(m, 0x20ac));
    CFCharacterSetIntersect(m, set);
    characters("intersected", m);
    CFCharacterSetRef inverted = CFCharacterSetCreateInvertedSet(NULL, text);
    printf("inverted g %d b %d long %d\n", CFCharacterSetIsCharacterMember(inverted, 'g'), CFCharacterSetIsCharacterMember(inverted, 'b'),
           CFCharacterSetIsLongCharacterMember(inverted, 0x1f600));
    CFCharacterSetRef copy = CFCharacterSetCreateCopy(NULL, text);
    CFDataRef bitmap = CFCharacterSetCreateBitmapRepresentation(NULL, copy);
    CFCharacterSetRef back = CFCharacterSetCreateWithBitmapRepresentation(NULL, bitmap);
    printf("bitmap %ld bytes same %d", CFDataGetLength(bitmap), CFEqual(back, text));
    UInt8 small[] = {0, 0, 0, 0, 0, 0, 0xff, 0x03};
    characters(" from 8 bytes", CFCharacterSetCreateWithBitmapRepresentation(NULL, CFDataCreate(NULL, small, 8)));
}

static void found(const char *what, CFArrayRef results)
{
    printf("%s:", what);
    if (!results) printf(" nothing");
    for (CFIndex k = 0; results && k < CFArrayGetCount(results); ++k) printf(" %s", range(*(const CFRange *)CFArrayGetValueAtIndex(results, k)));
    printf("\n");
}

static void strings(void)
{
    CFMutableStringRef m = CFStringCreateMutable(NULL, 0);
    CFStringAppendPascalString(m, (const UInt8 *)"\005pasca", kCFStringEncodingMacRoman);
    CFStringAppendPascalString(m, (const UInt8 *)"\002l\x8e", kCFStringEncodingMacRoman);
    printf("pascal '%s'\n", show(m));
    CFLocaleRef german = CFLocaleCreate(NULL, CFSTR("de_DE")), swedish = CFLocaleCreate(NULL, CFSTR("sv_SE")), turkish = CFLocaleCreate(NULL, CFSTR("tr_TR"));
    CFStringRef o = str("\xc3\xb6"), z = CFSTR("z");
    printf("o umlaut and z: german %ld swedish %ld", (long)CFStringCompareWithOptionsAndLocale(o, z, CFRangeMake(0, 1), kCFCompareLocalized, german),
           (long)CFStringCompareWithOptionsAndLocale(o, z, CFRangeMake(0, 1), kCFCompareLocalized, swedish));
    printf(" width %ld accent %ld number %ld part %ld\n",
           (long)CFStringCompareWithOptionsAndLocale(str("\xef\xbc\xa1"), CFSTR("a"), CFRangeMake(0, 1), kCFCompareWidthInsensitive | kCFCompareCaseInsensitive, NULL),
           (long)CFStringCompareWithOptionsAndLocale(o, CFSTR("o"), CFRangeMake(0, 1), kCFCompareDiacriticInsensitive, NULL),
           (long)CFStringCompareWithOptionsAndLocale(CFSTR("file 10"), CFSTR("file 9"), CFRangeMake(0, 7), kCFCompareNumerically, NULL),
           (long)CFStringCompareWithOptionsAndLocale(CFSTR("xxabc"), CFSTR("abc"), CFRangeMake(2, 3), 0, NULL));
    CFStringRef text = str("Zelda, zelda and Z\xc3\xa9lda. ZELDA");
    CFRange all = CFRangeMake(0, CFStringGetLength(text));
    found("find", CFStringCreateArrayWithFindResults(NULL, text, CFSTR("zelda"), all, 0));
    found("find any case", CFStringCreateArrayWithFindResults(NULL, text, CFSTR("zelda"), all, kCFCompareCaseInsensitive));
    found("find any accent", CFStringCreateArrayWithFindResults(NULL, text, CFSTR("zelda"), all, kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive));
    found("find backwards", CFStringCreateArrayWithFindResults(NULL, text, CFSTR("zelda"), all, kCFCompareCaseInsensitive | kCFCompareBackwards));
    found("find none", CFStringCreateArrayWithFindResults(NULL, text, CFSTR("mario"), all, 0));
    CFRange r = {-7, -7};
    Boolean ok = CFStringFindWithOptionsAndLocale(text, CFSTR("ZELDA"), all, kCFCompareBackwards | kCFCompareCaseInsensitive, NULL, &r);
    printf("last %d %s", ok, range(r));
    ok = CFStringFindWithOptionsAndLocale(text, CFSTR("zelda"), all, kCFCompareAnchored, NULL, &r);
    printf(" anchored %d", ok);
    ok = CFStringFindWithOptionsAndLocale(CFSTR("TITLE"), CFSTR("i"), CFRangeMake(0, 5), kCFCompareCaseInsensitive, turkish, &r);
    printf(" turkish i %d", ok);
    ok = CFStringFindWithOptionsAndLocale(CFSTR("TITLE"), CFSTR("i"), CFRangeMake(0, 5), kCFCompareCaseInsensitive, german, &r);
    printf(" german i %d %s\n", ok, range(r));
    const CFOptionFlags folds[] = {kCFCompareCaseInsensitive, kCFCompareDiacriticInsensitive, kCFCompareWidthInsensitive, 0};
    for (int k = 0; k < 4; ++k) {
        CFMutableStringRef f = CFStringCreateMutableCopy(NULL, 0, str("\xc3\x89t\xc3\xa9 STRASSE Stra\xc3\x9f" "e \xef\xbc\xa1\xef\xbc\xa2 I"));
        CFStringFold(f, folds[k], NULL);
        printf("fold %ld '%s'", (long)folds[k], show(f));
        f = CFStringCreateMutableCopy(NULL, 0, CFSTR("TITLE"));
        CFStringFold(f, folds[k], turkish);
        printf(" turkish '%s'\n", show(f));
    }
    UniChar buffer[20] = {'a', 'b', 'c'};
    CFMutableStringRef external = CFStringCreateMutableWithExternalCharactersNoCopy(NULL, buffer, 3, 20, kCFAllocatorNull);
    CFStringAppend(external, CFSTR("def"));
    printf("external '%s' buffer %c%c%c%c pointer same %d", show(external), buffer[2], buffer[3], buffer[4], buffer[5], CFStringGetCharactersPtr(external) == buffer);
    UniChar other[] = {'n', 'e', 'w', '!'};
    CFStringSetExternalCharactersNoCopy(external, other, 4, 4);
    printf(" other '%s' length %ld", show(external), CFStringGetLength(external));
    buffer[0] = 'Q';
    other[0] = 'N';
    CFStringSetExternalCharactersNoCopy(external, other, 4, 4);
    printf(" changed '%s'\n", show(external));
    CFStringRef lines = CFSTR("one\ntwo\r\nthree\rfour");
    for (CFIndex at = 0; at < 20; at += 5) {
        CFIndex begin, end, contents;
        CFStringGetParagraphBounds(lines, CFRangeMake(at, 2), &begin, &end, &contents);
        printf("%sparagraph at %ld: %ld %ld %ld", at ? "; " : "", (long)at, (long)begin, (long)end, (long)contents);
    }
    printf("\n");
    CFStringRef composed = str("ae\xcc\x81\xcc\xa3x\xf0\x9f\x98\x80\r\n");
    printf("composed:");
    for (CFIndex k = 0; k < CFStringGetLength(composed); ++k) printf(" %s", range(CFStringGetRangeOfComposedCharactersAtIndex(composed, k)));
    printf("\n");
    CFMutableStringRef padded = CFStringCreateMutableCopy(NULL, 0, CFSTR("--==--title--==--"));
    CFStringTrim(padded, CFSTR("--"));
    printf("trimmed '%s'", show(padded));
    CFStringTrim(padded, CFSTR("title"));
    printf(" '%s'", show(padded));
    padded = CFStringCreateMutableCopy(NULL, 0, CFSTR("ababab"));
    CFStringTrim(padded, CFSTR("ab"));
    printf(" all '%s'\n", show(padded));
}

static void encodings(void)
{
    const CFStringEncoding list[] = {kCFStringEncodingMacRoman, kCFStringEncodingWindowsLatin1, kCFStringEncodingISOLatin1, kCFStringEncodingUTF8, kCFStringEncodingASCII,
        kCFStringEncodingUnicode, kCFStringEncodingNonLossyASCII, kCFStringEncodingUTF16BE, kCFStringEncodingUTF32LE, kCFStringEncodingMacJapanese, kCFStringEncodingShiftJIS,
        kCFStringEncodingDOSJapanese, kCFStringEncodingEUC_KR, kCFStringEncodingBig5, kCFStringEncodingGB_18030_2000, kCFStringEncodingWindowsCyrillic, kCFStringEncodingKOI8_R,
        kCFStringEncodingISOLatin9, kCFStringEncodingNextStepLatin, kCFStringEncodingMacCentralEurRoman, kCFStringEncodingMacSymbol, 0xfff0};
    for (unsigned k = 0; k < sizeof(list) / sizeof(*list); ++k)
        printf("encoding %x available %d name '%s' mac %x iana %s ns %lx windows %d\n", (unsigned)list[k], CFStringIsEncodingAvailable(list[k]), show(CFStringGetNameOfEncoding(list[k])),
               (unsigned)CFStringGetMostCompatibleMacStringEncoding(list[k]), show(CFStringConvertEncodingToIANACharSetName(list[k])),
               (unsigned long)CFStringConvertEncodingToNSStringEncoding(list[k]), (int)CFStringConvertEncodingToWindowsCodepage(list[k]));
    const CFStringEncoding *all = CFStringGetListOfAvailableEncodings();
    int count = 0, roman = 0, utf8 = 0, ended = 0;
    for (; count < 500; ++count) {
        if (all[count] == kCFStringEncodingInvalidId) { ended = 1; break; }
        roman += all[count] == kCFStringEncodingMacRoman;
        utf8 += all[count] == kCFStringEncodingUTF8;
    }
    printf("list ends %d over 50 %d roman %d utf-8 %d\n", ended, count > 50, roman, utf8);
    CFStringRef plain = CFStringCreateWithCString(NULL, "plain text made here", kCFStringEncodingASCII), wide = str("\xe2\x82\xac \xe3\x81\x82");
    printf("fastest ascii %x wide %x smallest ascii %x wide %x\n", (unsigned)CFStringGetFastestEncoding(plain), (unsigned)CFStringGetFastestEncoding(wide),
           (unsigned)CFStringGetSmallestEncoding(plain), (unsigned)CFStringGetSmallestEncoding(wide));
    const char *texts[] = {"", "abc", "caf\xc3\xa9", "\xc5\x93uf", "\xce\xb1\xce\xb2", "caf\xc3\xa9 \xce\xb1", "\xd0\x96", "\xe2\x82\xac", "\xc2\xa4", "\xe3\x81\x82", "\xf0\x9f\x98\x80"};
    for (int k = 0; k < 11; ++k) {
        CFStringRef s = str(texts[k]), m = CFStringCreateMutableCopy(NULL, 0, s);
        UniChar characters[8];
        CFIndex n = CFStringGetLength(s);
        CFStringGetCharacters(s, CFRangeMake(0, n), characters);
        CFStringRef u = CFStringCreateWithCharacters(NULL, characters, n);
        printf("%s'%s' %x %x mutable %x %x from characters %x %x", k ? "; " : "", texts[k], (unsigned)CFStringGetSmallestEncoding(s), (unsigned)CFStringGetFastestEncoding(s),
               (unsigned)CFStringGetSmallestEncoding(m), (unsigned)CFStringGetFastestEncoding(m), (unsigned)CFStringGetSmallestEncoding(u), (unsigned)CFStringGetFastestEncoding(u));
    }
    CFStringRef latin = CFStringCreateWithCString(NULL, "caf\xe9", kCFStringEncodingWindowsLatin1), roman8 = CFStringCreateWithCString(NULL, "caf\x8e", kCFStringEncodingMacRoman);
    printf("; from windows latin %x %x from mac roman %x constant %x %x\n", (unsigned)CFStringGetSmallestEncoding(latin), (unsigned)CFStringGetFastestEncoding(latin),
           (unsigned)CFStringGetSmallestEncoding(roman8), (unsigned)CFStringGetSmallestEncoding(CFSTR("abc")),
           (unsigned)CFStringGetFastestEncoding(CFSTR("abc")));
    const UniChar *unichars = CFStringGetCharactersPtr(wide);
    printf("characters of ascii %d of wide %x", CFStringGetCharactersPtr(plain) != NULL, unichars ? unichars[0] : 0);
    ConstStringPtr p = CFStringGetPascalStringPtr(plain, kCFStringEncodingMacRoman);
    printf(" pascal %d%.*s", p ? p[0] : -1, p ? p[0] : 0, p ? (const char *)p + 1 : "");
    p = CFStringGetPascalStringPtr(wide, kCFStringEncodingMacRoman);
    printf(" of wide %d\n", p != NULL);
}

static void tokens(void)
{
    CFStringRef text = CFSTR("The fox can't jump 3.5 times. It ran away! Why?");
    const CFOptionFlags units[] = {kCFStringTokenizerUnitWord, kCFStringTokenizerUnitSentence, kCFStringTokenizerUnitParagraph, kCFStringTokenizerUnitWordBoundary};
    CFLocaleRef english = CFLocaleCreate(NULL, CFSTR("en"));
    for (int k = 0; k < 4; ++k) {
        CFStringTokenizerRef t = CFStringTokenizerCreate(NULL, text, CFRangeMake(0, CFStringGetLength(text)), units[k], english);
        printf("unit %ld:", (long)units[k]);
        CFStringTokenizerTokenType type;
        while ((type = CFStringTokenizerAdvanceToNextToken(t))) printf(" %s", range(CFStringTokenizerGetCurrentTokenRange(t)));
        printf("\n");
        CFRelease(t);
    }
    CFStringTokenizerRef t = CFStringTokenizerCreate(NULL, text, CFRangeMake(0, CFStringGetLength(text)), kCFStringTokenizerUnitWord, english);
    CFStringTokenizerTokenType type = CFStringTokenizerGoToTokenAtIndex(t, 10);
    printf("at 10: %lx %s", (long)type, range(CFStringTokenizerGetCurrentTokenRange(t)));
    type = CFStringTokenizerGoToTokenAtIndex(t, 3);
    printf(" at 3: %lx %s", (long)type, range(CFStringTokenizerGetCurrentTokenRange(t)));
    CFStringTokenizerSetString(t, CFSTR("brand new words"), CFRangeMake(6, 9));
    type = CFStringTokenizerAdvanceToNextToken(t);
    printf(" new string: %lx %s", (long)type, range(CFStringTokenizerGetCurrentTokenRange(t)));
    printf(" latin %s\n", show(CFStringTokenizerCopyCurrentTokenAttribute(t, kCFStringTokenizerAttributeLatinTranscription)));
    CFStringRef samples[] = {CFSTR("This is an ordinary sentence in the English language, nothing more."), CFSTR("Dies ist ein ganz normaler Satz in deutscher Sprache, nicht mehr und nicht weniger."),
        str("Ceci est une phrase tout \xc3\xa0 fait ordinaire en fran\xc3\xa7" "ais, rien de plus."), str("\xe3\x81\x93\xe3\x82\x8c\xe3\x81\xaf\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e\xe3\x81\xae\xe6\x96\x87\xe7\xab\xa0\xe3\x81\xa7\xe3\x81\x99\xe3\x80\x82"), CFSTR("12 34"), CFSTR(""), CFSTR("a"), CFSTR("?! --")};
    for (int k = 0; k < 8; ++k)
        printf("%slanguage %s", k ? " " : "", show(CFStringTokenizerCopyBestStringLanguage(samples[k], CFRangeMake(0, CFStringGetLength(samples[k])))));
    CFStringRef japanese = str("\xe6\x9d\xb1\xe4\xba\xac");
    t = CFStringTokenizerCreate(NULL, japanese, CFRangeMake(0, 2), kCFStringTokenizerUnitWord | kCFStringTokenizerAttributeLatinTranscription, CFLocaleCreate(NULL, CFSTR("ja")));
    CFStringTokenizerAdvanceToNextToken(t);
    printf("\ntokyo %s\n", show(CFStringTokenizerCopyCurrentTokenAttribute(t, kCFStringTokenizerAttributeLatinTranscription)));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    attributed();
    sets();
    strings();
    encodings();
    tokens();
    return 0;
}
