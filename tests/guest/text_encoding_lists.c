// sdk: 10.6
// Text encodings: names, scripts, lists of conversions and sniffers, converters with a path, flushing.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wformat"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static const TextEncoding encodings[] = {kTextEncodingMacRoman, kTextEncodingMacJapanese, kTextEncodingMacCyrillic, kTextEncodingUnicodeDefault, 0x0600, 0x0201,
                                         0x0500, 0x0A01, 0x0820, 0x0103, 0x08000100, 0x0A02, 0xFF, 0x12345, kTextEncodingMacHFS};
#define COUNT (sizeof(encodings) / sizeof(encodings[0]))

static UInt32 sum(const void *p, unsigned long n)
{
    UInt32 s = 5381;
    for (unsigned long k = 0; k < n; ++k)
        s = s * 33 + ((const UInt8 *)p)[k];
    return s;
}

static void uni(const UniChar *s, UniCharCount n)
{
    printf("'");
    for (UniCharCount k = 0; k < n; ++k)
        if (s[k] < 127 && s[k] >= 32)
            printf("%c", s[k]);
        else
            printf("<%x>", s[k]);
    printf("'");
}

static void names(void)
{
    for (unsigned k = 0; k < COUNT; ++k) {
        TextEncoding e = encodings[k];
        ByteCount length = 999;
        RegionCode region = -7;
        TextEncoding actual = 99;
        UInt8 text[256] = "";
        int err = GetTextEncodingName(e, kTextEncodingFullName, verUS, kTextEncodingMacRoman, 255, &length, &region, &actual, text);
        printf("%05lx base %lx variant %lx format %lx resolve %lx", e, GetTextEncodingBase(e), GetTextEncodingVariant(e), GetTextEncodingFormat(e),
               ResolveDefaultTextEncoding(e));
        printf(" name %d %d %lx '%.*s'", err, region, err ? 0 : actual, err ? 0 : (int)length, text);
        length = 999;
        err = GetTextEncodingName(e, kTextEncodingBaseName, verUS, kTextEncodingMacRoman, 4, &length, NULL, NULL, text);
        printf(" short %d %ld", err, err ? -1 : (long)length);
        ScriptCode script = -7;
        LangCode language = -7;
        err = GetScriptInfoFromTextEncoding(e, &script, &language);
        printf(" script %d %d %d", err, script, language);
        TextEncoding best = 0x77, other = 0x77;
        err = NearestMacTextEncodings(e, &best, &other);
        printf(" nearest %d %lx %lx\n", err, best, other);
    }
    static const short scripts[][3] = {{smRoman, langEnglish, verUS}, {smJapanese, langJapanese, verJapan}, {smJapanese, kTextLanguageDontCare, kTextRegionDontCare},
                                       {kTextScriptDontCare, langTurkish, kTextRegionDontCare}, {smRoman, langIcelandic, kTextRegionDontCare}, {smRoman, langCroatian, kTextRegionDontCare},
                                       {kTextScriptDontCare, kTextLanguageDontCare, verGreece}, {smCyrillic, langUkrainian, verUkraine}, {200, 0, 0},
                                       {kTextScriptDontCare, kTextLanguageDontCare, kTextRegionDontCare}, {smRoman, langRomanian, kTextRegionDontCare}, {smArabic, langFarsi, kTextRegionDontCare}};
    for (unsigned k = 0; k < 12; ++k) {
        TextEncoding e = 0x77, u = 0x77, s = 0x77;
        int err = GetTextEncodingFromScriptInfo(scripts[k][0], scripts[k][1], scripts[k][2], &e);
        printf("script info %d,%d,%d: %d %lx", scripts[k][0], scripts[k][1], scripts[k][2], err, e);
        err = UpgradeScriptInfoToTextEncoding(scripts[k][0], scripts[k][1], scripts[k][2], NULL, &u);
        printf(" upgrade %d %lx", err, u);
        err = UpgradeScriptInfoToTextEncoding(scripts[k][0], scripts[k][1], scripts[k][2], (ConstStr255Param) "\6Symbol", &s);
        printf(" for Symbol %d %lx\n", err, s);
    }
    for (unsigned k = 0; k < COUNT; ++k) {
        Str255 text = "";
        int err = TECGetTextEncodingInternetName(encodings[k], text);
        printf("internet name of %lx %d '%.*s'", encodings[k], err, err ? 0 : text[0], text + 1);
        for (int usage = 0; usage < 3; ++usage) {
            CFStringRef name = NULL;
            SInt32 mib = -7;
            char c[64] = "";
            err = TECCopyTextEncodingInternetNameAndMIB(encodings[k], usage, &name, &mib);
            if (name)
                CFStringGetCString(name, c, 64, kCFStringEncodingUTF8);
            printf(" %d %d '%s' %ld", usage, err, c, mib);
        }
        printf("\n");
    }
    static const char *const internet[] = {"utf-8", "ISO-8859-1", "shift_jis", "X-MAC-ROMAN", "macintosh", "windows-1251", "nothing", "", "us-ascii"};
    for (unsigned k = 0; k < 9; ++k) {
        Str255 p;
        TextEncoding e = 0x77, f = 0x77;
        p[0] = strlen(internet[k]);
        memcpy(p + 1, internet[k], p[0]);
        CFStringRef name = CFStringCreateWithCString(NULL, internet[k], kCFStringEncodingASCII);
        int err = TECGetTextEncodingFromInternetName(&e, p);
        printf("'%s' %d %lx", internet[k], err, e);
        err = TECGetTextEncodingFromInternetNameOrMIB(&f, kTECInternetNameDefaultUsageMask, name, 0);
        printf(" %d %lx\n", err, f);
        CFRelease(name);
    }
    TextEncoding f = 0x77;
    int err = TECGetTextEncodingFromInternetNameOrMIB(&f, kTECInternetNameDefaultUsageMask, NULL, 106);
    printf("mib 106 %d %lx\n", err, f);
}

static void list(const char *name, OSStatus counted, ItemCount count, OSStatus got, const TextEncoding *found, ItemCount actual)
{
    printf("%s %d %lu, %d %lu:", name, (int)counted, count, (int)got, actual);
    for (ItemCount k = 0; k < actual && k < 6; ++k)
        printf(" %lx", found[k]);
    printf("\n");
}

static void lists(void)
{
    TextEncoding found[400];
    ItemCount count = 777, actual = 777;
    int err = TECCountDestinationTextEncodings(kTextEncodingMacRoman, &count);
    int got = TECGetDestinationTextEncodings(kTextEncodingMacRoman, found, 400, &actual);
    printf("destinations of MacRoman %d %d, %d same %d\n", err, count > 20, got, count == actual);
    count = actual = 777;
    err = TECCountDestinationTextEncodings(0x12345, &count);
    got = TECGetDestinationTextEncodings(0x12345, found, 400, &actual);
    printf("destinations of nothing %d %lu, %d %lu\n", err, count, got, actual);
    static TECConversionInfo info[1000];
    count = actual = 777;
    err = TECCountDirectTextEncodingConversions(&count);
    got = TECGetDirectTextEncodingConversions(info, 1000, &actual);
    printf("direct conversions %d many %d, %d same %d\n", err, count > 50, got, count == actual);
    int plausible = 0;
    for (ItemCount k = 0; k < actual && k < 1000; ++k)
        plausible += info[k].sourceEncoding == kTextEncodingMacRoman;
    printf("from MacRoman %d\n", plausible > 0);
    count = 777;
    err = TECCountSubTextEncodings(0x0820, &count);
    got = TECGetSubTextEncodings(0x0820, found, 400, &actual);
    list("sub encodings of iso-2022-jp", err, count, got, found, actual);
    count = 777;
    err = TECCountSubTextEncodings(kTextEncodingMacRoman, &count);
    got = TECGetSubTextEncodings(kTextEncodingMacRoman, found, 400, &actual);
    list("sub encodings of MacRoman", err, count, got, found, actual);
    static const RegionCode regions[] = {verUS, verJapan, verRussia, 999};
    for (int k = 0; k < 4; ++k) {
        printf("region %d ", regions[k]);
        count = 777, actual = 777;
        err = TECCountWebTextEncodings(regions[k], &count);
        got = TECGetWebTextEncodings(regions[k], found, 400, &actual);
        list("web", err, count, got, found, actual);
        printf("region %d ", regions[k]);
        count = 777, actual = 777;
        err = TECCountMailTextEncodings(regions[k], &count);
        got = TECGetMailTextEncodings(regions[k], found, 400, &actual);
        list("mail", err, count, got, found, actual);
    }
    count = actual = 777;
    err = TECCountAvailableSniffers(&count);
    got = TECGetAvailableSniffers(found, 400, &actual);
    printf("sniffers %d %d, %d same %d\n", err, count > 5, got, count == actual);
    actual = 777;
    printf("room for two %d", (int)TECGetAvailableSniffers(found, 2, &actual));
    printf(" %lu\n", actual);
}

static void convert(void)
{
    static const TextEncoding path[] = {kTextEncodingMacRoman, 0x08000100, 0x0820};
    TECObjectRef converter = NULL;
    UInt8 out[128];
    ByteCount used = 77, made = 77;
    int err = TECCreateConverterFromPath(&converter, path, 2);
    printf("create from path %d %d\n", err, converter != NULL);
    printf("options %d", (int)TECSetBasicOptions(converter, kTECDisableFallbacksMask));
    err = TECConvertText(converter, (ConstTextPtr) "caf\x8e \xa5", 6, &used, out, sizeof(out), &made);
    printf(" convert %d %lu %lu %08lx", err, used, made, sum(out, made));
    err = TECFlushText(converter, out, sizeof(out), &made);
    printf(" flush %d %lu", err, made);
    printf(" clear %d dispose %d\n", (int)TECClearConverterContextInfo(converter), (int)TECDisposeConverter(converter));
    err = TECCreateConverter(&converter, 0x08000100, 0x0820);
    printf("to iso-2022-jp %d", err);
    err = TECConvertText(converter, (ConstTextPtr) "a\xe6\x97\xa5\xe6\x9c\xac", 7, &used, out, sizeof(out), &made);
    printf(" convert %d %lu %lu %08lx", err, used, made, sum(out, made));
    err = TECFlushText(converter, out, sizeof(out), &made);
    printf(" flush %d %lu %08lx\n", err, made, sum(out, made));
    TECDisposeConverter(converter);
    converter = NULL;
    err = TECCreateConverterFromPath(&converter, path, 0);
    printf("empty path %d", err);
    static const TextEncoding bad[] = {kTextEncodingMacRoman, 0x12345};
    printf(" impossible path %d\n", (int)TECCreateConverterFromPath(&converter, bad, 2));

    UnicodeToTextInfo to = NULL;
    CreateUnicodeToTextInfoByEncoding(kTextEncodingMacRoman, &to);
    static const UniChar text[] = {'c', 'a', 'f', 0xe9, ' ', 0x65e5, 0x2022};
    Str255 p = {9, 9, 9};
    err = ConvertFromUnicodeToPString(to, 8, text, p);
    printf("to a Pascal string %d %d %08lx", err, p[0], sum(p, p[0] + 1));
    err = ConvertFromUnicodeToPString(to, sizeof(text), text, p);
    printf(", with a missing character %d %d %08lx", err, p[0], sum(p, p[0] + 1));
    static UniChar longer[300];
    for (int k = 0; k < 300; ++k)
        longer[k] = 'a';
    err = ConvertFromUnicodeToPString(to, sizeof(longer), longer, p);
    printf(", too long %d %d\n", err, p[0]);
    DisposeUnicodeToTextInfo(&to);

    TextEncoding possible[] = {kTextEncodingMacRoman, 0x08000100, 0x0A01};
    TECSnifferObjectRef sniffer = NULL;
    ItemCount errors[3] = {7, 7, 7}, features[3] = {7, 7, 7};
    printf("sniffer %d", (int)TECCreateSniffer(&sniffer, possible, 3));
    printf(" clear %d", (int)TECClearSnifferContextInfo(sniffer));
    err = TECSniffTextEncoding(sniffer, (ConstTextPtr) "caf\xc3\xa9 caf\xc3\xa9", 11, possible, 3, errors, 3, features, 3);
    printf(" sniff %d first %lx", err, possible[0]);
    printf(" clear %d dispose %d\n", (int)TECClearSnifferContextInfo(sniffer), (int)TECDisposeSniffer(sniffer));

    static const char *const mixed = "a\x82\xa0\x41";
    static const char *const korean = "\xb0\x41\xb0\x20\xb0\xb0\xb0";
    printf("byte types");
    for (int k = 0; k < 4; ++k)
        printf(" %d/%d", CharacterByteType((Ptr)mixed, k, smJapanese), CharacterByteType((Ptr)mixed, k, smRoman));
    printf(" korean");
    for (int k = 0; k < 7; ++k)
        printf(" %d/%d/%d", CharacterByteType((Ptr)korean, k, smKorean), CharacterByteType((Ptr)korean, k, smSimpChinese), CharacterByteType((Ptr)korean, k, smTradChinese));
    printf("\nfont scripts %d %d %d\n", FontToScript(0), FontToScript(1), FontToScript(20));
}

static void locales(void)
{
    static const char *const strings[] = {"en_US", "ja_JP", "de", "fr_CA", "zz_ZZ", "", "zh-Hant", "pt_BR"};
    LocaleRef english = NULL;
    LocaleRefFromLocaleString("en_US", &english);
    for (unsigned k = 0; k < 8; ++k) {
        LocaleRef l = NULL;
        LangCode lang = -7;
        RegionCode region = -7;
        char part[64] = "";
        UniChar name[128];
        UniCharCount length = 0;
        int err = LocaleRefFromLocaleString(strings[k], &l);
        printf("locale '%s' %d", strings[k], err);
        err = LocaleStringToLangAndRegionCodes(strings[k], &lang, &region);
        printf(" codes %d %d %d", err, lang, region);
        err = LocaleRefGetPartString(l, kLocaleAllPartsMask, sizeof(part), part);
        printf(" all %d '%s'", err, part);
        part[0] = 0;
        err = LocaleRefGetPartString(l, kLocaleLanguageMask, sizeof(part), part);
        printf(" language %d '%s'", err, part);
        part[0] = 0;
        err = LocaleRefGetPartString(l, kLocaleRegionMask, sizeof(part), part);
        printf(" region %d '%s'", err, part);
        err = LocaleGetName(l, 0, kLocaleNameMask, english, 128, &length, name);
        printf(" name %d ", err);
        uni(name, err ? 0 : length);
        printf("\n");
    }
    static const short codes[][2] = {{langEnglish, verUS}, {langJapanese, verJapan}, {langGerman, kTextRegionDontCare}, {kTextLanguageDontCare, verFrance}, {kTextLanguageDontCare, kTextRegionDontCare}, {999, 999}};
    for (int k = 0; k < 6; ++k) {
        LocaleRef l = NULL;
        char part[64] = "";
        int err = LocaleRefFromLangOrRegionCode(codes[k][0], codes[k][1], &l);
        printf("codes %d %d: %d", codes[k][0], codes[k][1], err);
        err = err ? 0 : LocaleRefGetPartString(l, kLocaleAllPartsMask, sizeof(part), part);
        printf(" %d '%s'\n", err, part);
    }
    char small[3] = "zz";
    printf("short buffer %d", (int)LocaleRefGetPartString(english, kLocaleAllPartsMask, 3, small));
    ItemCount count = 777;
    int err = LocaleCountNames(english, 0, kLocaleNameMask, &count);
    printf(" names %d some %d", err, count > 0);
    UniChar name[128];
    UniCharCount length = 0;
    LocaleRef shown = NULL;
    err = LocaleGetIndName(english, 0, kLocaleNameMask, 0, 128, &length, name, &shown);
    printf(" first %d some %d", err, length > 0);
    err = LocaleGetIndName(english, 0, kLocaleNameMask, 9999, 128, &length, name, &shown);
    printf(" past the end %d\n", err);
    count = 777;
    err = LocaleOperationCountNames(kUnicodeCollationClass, &count);
    printf("operation names %d some %d", err, count > 0);
    err = LocaleOperationGetName(kUnicodeCollationClass, english, 128, &length, name);
    printf(" in English %d ", err);
    uni(name, err ? 0 : length);
    err = LocaleOperationGetIndName(kUnicodeCollationClass, 0, 128, &length, name, &shown);
    printf(" first %d some %d\n", err, length > 0);
}

int main(void)
{
    names();
    lists();
    convert();
    locales();
    return 0;
}
