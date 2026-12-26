// sdk: 10.6
// The Unicode Converter's text-to-Unicode and run calls, mapping queries, truncation and run
// fallbacks; the Text Encoding Converter's multiple-encoding output, sniffing and TECGetInfo; text
// breaks, type selection with a list callback, and the locale list. Expected output is the same
// program built natively for arm64.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static void hex16(const char *label, const UniChar *u, unsigned long n)
{
    printf("%s", label);
    for (unsigned long k = 0; k < n; ++k) printf(" %04x", u[k]);
    printf("\n");
}

static void text_to_unicode(void)
{
    TextToUnicodeInfo info = NULL;
    OSStatus err = CreateTextToUnicodeInfoByEncoding(kTextEncodingMacRoman, &info);
    const char *text = "caf\x8e ok";
    ByteOffset offsets[2] = {0, 3}, out_offsets[2] = {99, 99};
    ItemCount out_count = 0;
    ByteCount read = 0, length = 0;
    UniChar u[32];
    err = ConvertFromTextToUnicode(info, strlen(text), text, kUnicodeUseFallbacksMask, 2, offsets, &out_count, out_offsets,
                                   sizeof(u), &read, &length, u);
    printf("text to unicode %d read %lu length %lu offsets %lu: %lu %lu\n", (int)err, (unsigned long)read,
           (unsigned long)length, (unsigned long)out_count, (unsigned long)out_offsets[0], (unsigned long)out_offsets[1]);
    hex16("unicode", u, length / 2);
    Str255 p = "\x06R\x8esum\x8e";
    err = ConvertFromPStringToUnicode(info, p, sizeof(u), &length, u);
    printf("pstring %d %lu\n", (int)err, (unsigned long)length);
    hex16("pstring unicode", u, length / 2);
    ByteCount truncated = 0;
    err = TruncateForTextToUnicode(info, 8, "abcdefgh", 5, &truncated);
    printf("truncate text %d %lu\n", (int)err, (unsigned long)truncated);
    UnicodeMapping map = {kTextEncodingUnicodeDefault, CreateTextEncoding(kTextEncodingMacJapanese, 0, 0), kUnicodeUseLatestMapping};
    err = ChangeTextToUnicodeInfo(info, &map);
    const char sjis[] = "\x93\xfa\x96\x7b";
    err = ConvertFromTextToUnicode(info, 4, sjis, 0, 0, NULL, NULL, NULL, sizeof(u), &read, &length, u);
    printf("changed %d read %lu\n", (int)err, (unsigned long)read);
    hex16("japanese", u, length / 2);
    printf("reset %d\n", (int)ResetTextToUnicodeInfo(info));
    printf("dispose %d null %d\n", (int)DisposeTextToUnicodeInfo(&info), info == NULL);
    TextToUnicodeInfo second = NULL;
    UnicodeMapping roman = {kTextEncodingUnicodeDefault, kTextEncodingMacRoman, kUnicodeUseLatestMapping};
    err = CreateTextToUnicodeInfo(&roman, &second);
    printf("create by mapping %d %d\n", (int)err, second != NULL);
    DisposeTextToUnicodeInfo(&second);
}

static int fallback_calls;
static OSStatus fallback(UniChar *src, ByteCount srcLen, ByteCount *srcConv, TextPtr dest, ByteCount destLen, ByteCount *destConv,
                         LogicalAddress info, ConstUnicodeMappingPtr mapping)
{
    ++fallback_calls;
    if (destLen < 1) return kTECOutputBufferFullStatus;
    dest[0] = *(char *)info;
    *srcConv = 2;
    *destConv = 1;
    return noErr;
}

static void runs(void)
{
    UniChar text[] = {'a', 0x00e9, 0x65e5, 'b'};
    TextEncoding encodings[] = {kTextEncodingMacRoman, CreateTextEncoding(kTextEncodingMacJapanese, 0, 0)};
    UnicodeToTextRunInfo info = NULL;
    OSStatus err = CreateUnicodeToTextRunInfoByEncoding(2, encodings, &info);
    char out[32];
    ByteCount read = 0, length = 0;
    TextEncodingRun runs[4];
    memset(runs, 0, sizeof(runs));
    ItemCount run_count = 0;
    ByteOffset offsets[1] = {4}, out_offsets[1] = {0};
    ItemCount offset_count = 0;
    err = ConvertFromUnicodeToTextRun(info, sizeof(text), text, kUnicodeTextRunMask, 1, offsets, &offset_count, out_offsets,
                                      sizeof(out), &read, &length, out, 4, &run_count, runs);
    printf("text run %d read %lu length %lu runs %lu offset %lu\n", (int)err, (unsigned long)read, (unsigned long)length,
           (unsigned long)run_count, (unsigned long)(offset_count ? out_offsets[0] : 99));
    for (ItemCount k = 0; k < run_count && k < 4; ++k)
        printf("run %lu at %lu encoding %08x\n", (unsigned long)k, (unsigned long)runs[k].offset, (unsigned)runs[k].textEncoding);
    printf("reset run %d\n", (int)ResetUnicodeToTextRunInfo(info));
    DisposeUnicodeToTextRunInfo(&info);

    ScriptCode scripts[] = {smRoman, smJapanese};
    err = CreateUnicodeToTextRunInfoByScriptCode(2, scripts, &info);
    ScriptCodeRun sruns[4];
    memset(sruns, 0, sizeof(sruns));
    err = ConvertFromUnicodeToScriptCodeRun(info, sizeof(text), text, kUnicodeTextRunMask, 0, NULL, NULL, NULL, sizeof(out), &read,
                                            &length, out, 4, &run_count, sruns);
    printf("script run %d length %lu runs %lu\n", (int)err, (unsigned long)length, (unsigned long)run_count);
    for (ItemCount k = 0; k < run_count && k < 4; ++k)
        printf("script %lu at %lu script %d\n", (unsigned long)k, (unsigned long)sruns[k].offset, sruns[k].script);
    DisposeUnicodeToTextRunInfo(&info);

    UnicodeMapping maps[1] = {{kTextEncodingUnicodeDefault, kTextEncodingMacRoman, kUnicodeUseLatestMapping}};
    err = CreateUnicodeToTextRunInfo(1, maps, &info);
    static char replacement = '#';
    err = SetFallbackUnicodeToTextRun(info, NewUnicodeToTextFallbackUPP(fallback), kUnicodeFallbackCustomOnly, &replacement);
    printf("fallback set %d\n", (int)err);
    err = ConvertFromUnicodeToTextRun(info, sizeof(text), text, kUnicodeUseFallbacksMask, 0, NULL, NULL, NULL, sizeof(out), &read,
                                      &length, out, 4, &run_count, runs);
    printf("fallback %d length %lu calls %d bytes", (int)err, (unsigned long)length, fallback_calls);
    for (ByteCount k = 0; k < length && k < sizeof(out); ++k) printf(" %02x", (unsigned char)out[k]);
    printf("\n");
    DisposeUnicodeToTextRunInfo(&info);

    ItemCount n = 0;
    UnicodeMapping find = {kTextEncodingUnicodeDefault, kTextEncodingMacRoman, kUnicodeUseLatestMapping};
    err = CountUnicodeMappings((1 << kUnicodeMatchOtherBaseBit), &find, &n);
    UnicodeMapping got[8];
    ItemCount actual = 0;
    OSStatus q = QueryUnicodeMappings((1 << kUnicodeMatchOtherBaseBit), &find, 8, &actual, got);
    printf("mappings %d %d query %d %d same %d\n", (int)err, n > 0, (int)q, actual == n || actual == 8,
           actual > 0 && GetTextEncodingBase(got[0].otherEncoding) == kTextEncodingMacRoman);

    UnicodeToTextInfo u2t = NULL;
    CreateUnicodeToTextInfoByEncoding(kTextEncodingMacRoman, &u2t);
    ByteCount truncated = 0;
    UniChar pair[] = {'x', 0xd83d, 0xde00, 'y'};
    err = TruncateForUnicodeToText(u2t, sizeof(pair), pair, 0, 4, &truncated);
    printf("truncate unicode %d %lu\n", (int)err, (unsigned long)truncated);
    DisposeUnicodeToTextInfo(&u2t);
}

static void tec(void)
{
    TECObjectRef converter = NULL;
    TextEncoding outputs[] = {kTextEncodingMacRoman, CreateTextEncoding(kTextEncodingMacJapanese, 0, 0)};
    OSStatus err = TECCreateOneToManyConverter(&converter, CreateTextEncoding(kTextEncodingUnicodeDefault, 0, kUnicode16BitFormat), 2,
                                               outputs);
    UniChar text[] = {'h', 'i', 0x65e5};
    TextEncodingRun runs[4];
    memset(runs, 0, sizeof(runs));
    ItemCount n = 0;
    ByteCount in = 0, out = 0;
    unsigned char buffer[32];
    err = TECConvertTextToMultipleEncodings(converter, (ConstTextPtr)text, sizeof(text), &in, buffer, sizeof(buffer), &out, runs, 4, &n);
    printf("multiple %d in %lu out %lu runs %lu\n", (int)err, (unsigned long)in, (unsigned long)out, (unsigned long)n);
    for (ItemCount k = 0; k < n && k < 4; ++k)
        printf("multiple run %lu at %lu %08x\n", (unsigned long)k, (unsigned long)runs[k].offset, (unsigned)runs[k].textEncoding);
    ByteCount flushed = 99;
    n = 99;
    err = TECFlushMultipleEncodings(converter, buffer, sizeof(buffer), &flushed, runs, 4, &n);
    printf("flush %d out %lu runs %lu\n", (int)err, (unsigned long)flushed, (unsigned long)n);
    TECDisposeConverter(converter);

    TECSnifferObjectRef sniffer = NULL;
    TextEncoding tests[] = {kTextEncodingMacRoman, CreateTextEncoding(kTextEncodingMacJapanese, 0, 0)};
    err = TECCreateSniffer(&sniffer, tests, 2);
    ItemCount errs[2] = {99, 99}, features[2] = {99, 99};
    const char *sample = "\x93\xfa\x96\x7b\x8c\xea";
    err = TECSniffTextEncoding(sniffer, (ConstTextPtr)sample, 6, tests, 2, errs, 2, features, 2);
    printf("sniff %d first %08x errors %lu %lu features %lu %lu\n", (int)err, (unsigned)tests[0], (unsigned long)errs[0],
           (unsigned long)errs[1], (unsigned long)features[0], (unsigned long)features[1]);
    TECDisposeSniffer(sniffer);

    TECInfoHandle info = NULL;
    err = TECGetInfo(&info);
    printf("info %d handle %d format %d size %ld\n", (int)err, info != NULL, info ? (*info)->format : -1,
           info ? (long)GetHandleSize((Handle)info) : -1L);
    if (info) DisposeHandle((Handle)info);
}

static CFStringRef names[] = {CFSTR("apple"), CFSTR("banana"), CFSTR("cherry"), CFSTR("date")};
static int lookups;
static Boolean lookup(UInt32 index, void *list, void *refcon, CFStringRef *out, UCTypeSelectOptions *options)
{
    ++lookups;
    if (index >= 4 || list != names || refcon != (void *)names[1]) return false;
    *out = ((CFStringRef *)list)[index];
    *options = kUCTSOptionsDataIsOrderedMask;
    return true;
}

static void utilities(void)
{
    TextBreakLocatorRef locator = NULL;
    OSStatus err = UCCreateTextBreakLocator(NULL, 0, kUCTextBreakWordMask, &locator);
    UniChar text[] = {'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd'};
    UniCharArrayOffset offset = 99;
    err = UCFindTextBreak(locator, kUCTextBreakWordMask, kUCTextBreakLeadingEdgeMask, text, 11, 0, &offset);
    printf("break %d %lu\n", (int)err, (unsigned long)offset);
    err = UCFindTextBreak(locator, kUCTextBreakWordMask, kUCTextBreakLeadingEdgeMask | kUCTextBreakIterateMask, text, 11, offset,
                          &offset);
    printf("next break %d %lu\n", (int)err, (unsigned long)offset);
    UCDisposeTextBreakLocator(&locator);

    UCTypeSelectRef ref = NULL;
    err = UCTypeSelectCreateSelector(NULL, 0, kUCCollateStandardOptions, &ref);
    Boolean updated = false;
    UCTypeSelectAddKeyToSelector(ref, CFSTR("ch"), 0, &updated);
    UInt32 closest = 99;
    err = UCTypeSelectFindItem(ref, 4, names, (void *)names[1], NewIndexToUCStringUPP(lookup), &closest);
    printf("type select %d closest %u looked %d\n", (int)err, (unsigned)closest, lookups > 0);
    closest = 99;
    err = UCTypeSelectWalkList(ref, CFSTR("banana"), kUCTSDirectionNext, 4, names, (void *)names[1], NewIndexToUCStringUPP(lookup),
                               &closest);
    printf("walk %d closest %u\n", (int)err, (unsigned)closest);
    UCTypeSelectReleaseSelector(&ref);

    ItemCount count = 0;
    err = LocaleOperationCountLocales(kUnicodeCollationClass, &count);
    LocaleAndVariant list[4];
    memset(list, 0, sizeof(list));
    ItemCount actual = 0;
    OSStatus g = LocaleOperationGetLocales(kUnicodeCollationClass, 4, &actual, list);
    printf("locales %d %d get %d %d first %d\n", (int)err, count > 0, (int)g, actual == (count < 4 ? count : 4),
           actual == 0 || list[0].locale != NULL);
}

int main(void)
{
    text_to_unicode();
    runs();
    tec();
    utilities();
    return 0;
}
