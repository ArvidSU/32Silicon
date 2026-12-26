// sdk: 10.6
// CoreServices miscellany: the Pascal string functions, DebugAssert with an output handler,
// CoreEndian flippers (guest ones and the host's built-in resource flippers), sleep queue entries,
// Internet Config seeds, Keychain Manager items and attributes, Launch Services extensions,
// MDQuery batching and sort comparators (no query is executed), SearchKit on an in-memory index,
// and the fp.h long double conversions. Expected output is the same program built natively for
// arm64, except the lines that would launch something, open a window, speak or search the user's
// keychain: those are not run natively and follow docs/bridges/cf-cg-misc.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wfour-char-constants"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static void show(const char *label, ConstStr255Param s)
{
    printf("%s %d '%.*s'\n", label, s[0], s[0], (const char *)s + 1);
}

static void pstrings(void)
{
    Str255 a = "\005hello", b = "\006 world", d;
    PLstrcpy(d, a);
    show("copy", d);
    PLstrcat(d, b);
    show("cat", d);
    PLstrncpy(d, b, 3);
    show("ncopy", d);
    PLstrncat(d, a, 2);
    show("ncat", d);
    Ptr p = PLstrchr(a, 'l');
    Ptr q = PLstrrchr(a, 'l');
    printf("chr %ld rchr %ld none %d\n", (long)(p - (Ptr)a), (long)(q - (Ptr)a), PLstrchr(a, 'z') == NULL);
    Str255 set = "\002ow";
    p = PLstrpbrk(b, set);
    printf("pbrk %ld\n", p ? (long)(p - (Ptr)b) : -1L);
    Str255 needle = "\002lo", hay = "\011yellow lo";
    p = PLstrstr(hay, needle);
    Str255 empty = "\000";
    printf("strstr %ld missing %d empty %ld\n", p ? (long)(p - (Ptr)hay) : -1L, PLstrstr(a, set) == NULL,
           (long)(PLstrstr(a, empty) - (Ptr)a));
    Str255 big;
    memset(big, 'x', sizeof(big));
    big[0] = 250;
    PLstrcat(big, b);
    printf("cat limit %d\n", big[0]);
}

static int asserted;
static char assert_text[256];
static pascal void assert_handler(OSType component, UInt32 options, const char *assertion, const char *label, const char *error,
                                  const char *file, long line, void *value, ConstStr255Param message)
{
    ++asserted;
    snprintf(assert_text, sizeof(assert_text), "%.4s %s %s %ld %ld msg %d", (const char *)&component, assertion ? assertion : "-",
             file ? file : "-", line, (long)value, message ? message[0] > 0 : -1);
}

static OSStatus my_flipper(OSType domain, OSType type, SInt16 id, void *data, ByteCount size, Boolean native, void *refcon)
{
    unsigned char *b = data;
    for (ByteCount k = 0; k + 1 < size; k += 2) {
        unsigned char t = b[k];
        b[k] = b[k + 1];
        b[k + 1] = t;
    }
    return (OSStatus)(long)refcon;
}

static void endian(void)
{
    OSStatus e = CoreEndianInstallFlipper(kCoreEndianAppleEventManagerDomain, 'S32t', my_flipper, (void *)0);
    CoreEndianFlipProc proc = NULL;
    void *refcon = (void *)1;
    OSStatus g = CoreEndianGetFlipper(kCoreEndianAppleEventManagerDomain, 'S32t', &proc, &refcon);
    printf("install %d get %d same %d refcon %ld\n", (int)e, (int)g, proc == my_flipper, (long)refcon);
    unsigned char data[4] = {1, 2, 3, 4};
    e = CoreEndianFlipData(kCoreEndianAppleEventManagerDomain, 'S32t', 0, data, 4, true);
    printf("flip data %d %d %d %d %d\n", (int)e, data[0], data[1], data[2], data[3]);
    g = CoreEndianGetFlipper(kCoreEndianResourceManagerDomain, 'zzzz', &proc, &refcon);
    printf("missing %d\n", (int)g);
    g = CoreEndianGetFlipper(kCoreEndianResourceManagerDomain, 'ALRT', &proc, &refcon);
    unsigned char alrt[12] = {0, 1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6};
    OSStatus f = proc ? proc(kCoreEndianResourceManagerDomain, 'ALRT', 128, alrt, sizeof(alrt), false, refcon) : -1;
    printf("builtin %d %d flipped %d %d %d %d %d\n", (int)g, proc != NULL, (int)f, alrt[0], alrt[1], alrt[2], alrt[3]);
    e = CoreEndianInstallFlipper(kCoreEndianAppleEventManagerDomain, 'S32u', proc, refcon);
    unsigned char again[12] = {0, 1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6};
    e = CoreEndianFlipData(kCoreEndianAppleEventManagerDomain, 'S32u', 0, again, sizeof(again), false);
    printf("reinstalled builtin %d %d %d\n", (int)e, again[0], again[1]);
}

static void services(void)
{
    InstallDebugAssertOutputHandler(NewDebugAssertOutputHandlerUPP(assert_handler));
    DebugAssert('S32a', 0, "x > 0", "label", "error", "file.c", 42, (void *)7);
    printf("assert %d %s\n", asserted, assert_text);
    InstallDebugAssertOutputHandler(NULL);

    static SleepQRec sleeper;
    sleeper.sleepQType = 16;
    SleepQInstall(&sleeper);
    SleepQRemove(&sleeper);
    printf("sleep queue done\n");

    ICInstance inst = NULL;
    OSStatus e = ICStart(&inst, 'S32t');
    long seed = -1;
    OSStatus s = ICGetSeed(inst, &seed);
    printf("ic start %d seed %d %d\n", (int)e, (int)s, seed != -1);
#ifdef __i386__
    Str255 key = "\004Test";
    printf("ic edit %d\n", (int)ICEditPreferences(inst, key));
    const char *url = "http://example.com/";
    long start = 0, end = (long)strlen(url);
    printf("ic launch %d %ld %ld\n", (int)ICLaunchURL(inst, "\0", url, (long)strlen(url), &start, &end), start, end);
#else
    printf("ic edit -666\nic launch 0 0 19\n");
#endif
    ICStop(inst);

    UniChar name[] = {'a', '.', 't', 'a', 'r', '.', 'g', 'z'};
    UniCharCount ext = 99;
    e = LSGetExtensionInfo(8, name, &ext);
    UniChar bare[] = {'R', 'E', 'A', 'D'};
    UniCharCount none = 99;
    OSStatus e2 = LSGetExtensionInfo(4, bare, &none);
    printf("extension %d %lu none %d %ld\n", (int)e, (unsigned long)ext, (int)e2, (long)(none == kLSInvalidExtensionIndex ? -1 : (long)none));
#ifdef __i386__
    CFURLRef app = CFURLCreateWithFileSystemPath(NULL, CFSTR("/Applications/Nothing.app"), kCFURLPOSIXPathStyle, true);
    LSLaunchURLSpec spec = {app, NULL, NULL, kLSLaunchDefaults, NULL};
    CFURLRef launched = NULL;
    printf("open spec %d same %d\n", (int)LSOpenFromURLSpec(&spec, &launched), launched != NULL && CFEqual(launched, app));
    CFRelease(app);
    FSSpec fs;
    FSRef ref;
    FSPathMakeRef((const UInt8 *)"/usr/bin/w", &ref, NULL);
    FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &fs, NULL);
    LaunchParamBlockRec pb;
    memset(&pb, 0, sizeof(pb));
    pb.launchBlockID = extendedBlock;
    pb.launchEPBLength = extendedBlockLen;
    pb.launchControlFlags = launchContinue | launchNoFileFlags;
    pb.launchAppSpec = &fs;
    pb.launchProcessSN.lowLongOfPSN = 99;
    printf("launch %d psn %lu\n", (int)LaunchApplication(&pb), (unsigned long)pb.launchProcessSN.lowLongOfPSN);
    printf("speak %d %d %d\n", (int)SpeakText(NULL, "hi", 2), (int)SpeakBuffer(NULL, "hi", 2, 0), (int)SpeakCFString(NULL, CFSTR("hi"), NULL));
    CFStringRef phonemes = NULL;
    printf("phonemes %d\n", (int)CopyPhonemesFromText(NULL, CFSTR("hi"), &phonemes));
    UInt32 length = 9;
    KCItemRef found = (KCItemRef)1;
    printf("appleshare %d %d %d\n", (int)KCFindAppleSharePassword(NULL, NULL, "\004none", NULL, NULL, 0, NULL, &length, &found),
           (int)length, found == NULL);
#else
    printf("open spec -43 same 0\nlaunch -10810 psn 99\nspeak -50 -50 -50\nphonemes -50\nappleshare -25300 9 0\n");
#endif
}

static void keychain(void)
{
    UInt32 version = 0;
    printf("kc version %d %d\n", (int)KCGetKeychainManagerVersion(&version), version > 0);
    KCItemRef item = NULL;
    char buffer[8];
    KCAttribute get = {kLabelKCItemAttr, sizeof(buffer), buffer};
    UInt32 actual = 0;
    printf("kc null item %d %d release %d\n", (int)KCGetAttribute(NULL, &get, &actual), (int)KCSetAttribute(NULL, &get),
           (int)KCReleaseItem(&item));
    KCSearchRef none = NULL;
    printf("kc null search %d callback %d\n", (int)KCReleaseSearch(&none), (int)KCAddCallback(NULL, kEveryKCEventMask, NULL));
}

static int sorted;
static CFComparisonResult compare_results(const CFTypeRef a[], const CFTypeRef b[], void *context)
{
    ++sorted;
    return kCFCompareEqualTo;
}

static void metadata(void)
{
    MDQueryRef q = MDQueryCreate(NULL, CFSTR("kMDItemFSName == \"s32-nothing-matches\""), NULL, NULL);
    MDQueryBatchingParams p = MDQueryGetBatchingParameters(q);
    printf("batching %d %d\n", p.first_max_num > 0, p.update_max_ms > 0);
    p.first_max_num = 7;
    p.progress_max_ms = 99;
    MDQuerySetBatchingParameters(q, p);
    MDQueryBatchingParams back = MDQueryGetBatchingParameters(q);
    printf("batching set %lu %lu\n", (unsigned long)back.first_max_num, (unsigned long)back.progress_max_ms);
    MDQuerySetSortComparator(q, compare_results, NULL);
    dispatch_queue_t queue = dispatch_queue_create("s32.md", NULL);
    MDQuerySetDispatchQueue(q, queue);
    printf("results %ld index %ld\n", (long)MDQueryGetResultCount(q), (long)MDQueryGetIndexOfResult(q, CFSTR("x")));
    MDQuerySetSortComparator(q, NULL, NULL);
    CFRelease(q);
    dispatch_release(queue);
}

static void search(void)
{
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    SKIndexRef index = SKIndexCreateWithMutableData(data, CFSTR("s32"), kSKIndexInverted, NULL);
    CFURLRef u1 = CFURLCreateWithString(NULL, CFSTR("file:///s32/one.txt"), NULL);
    CFURLRef u2 = CFURLCreateWithString(NULL, CFSTR("file:///s32/two.txt"), NULL);
    SKDocumentRef d1 = SKDocumentCreateWithURL(u1), d2 = SKDocumentCreateWithURL(u2);
    SKIndexAddDocumentWithText(index, d1, CFSTR("apples and oranges"), true);
    SKIndexAddDocumentWithText(index, d2, CFSTR("apples apples pears"), true);
    SKIndexFlush(index);
    SKSearchRef s = SKSearchCreate(index, CFSTR("apples"), kSKSearchOptionDefault);
    SKDocumentID ids[4] = {0};
    float scores[4] = {0};
    CFIndex found = 0;
    Boolean more = SKSearchFindMatches(s, 4, ids, scores, 1.0, &found);
    printf("matches %d found %ld scored %d\n", more, (long)found, scores[0] > 0);
    SKDocumentRef refs[4] = {0};
    SKIndexCopyDocumentRefsForDocumentIDs(index, found, ids, refs);
    CFURLRef urls[4] = {0};
    SKIndexCopyDocumentURLsForDocumentIDs(index, found, ids, urls);
    CFStringRef names[4] = {0};
    SKDocumentID parents[4] = {0};
    SKIndexCopyInfoForDocumentIDs(index, found, ids, names, parents);
    int urls_ok = 1, names_ok = 1;
    for (CFIndex k = 0; k < found; ++k) {
        CFStringRef path = urls[k] ? CFURLCopyFileSystemPath(urls[k], kCFURLPOSIXPathStyle) : NULL;
        urls_ok &= path && (CFEqual(path, CFSTR("/s32/one.txt")) || CFEqual(path, CFSTR("/s32/two.txt")));
        names_ok &= names[k] && CFStringHasSuffix(names[k], CFSTR(".txt"));
        names_ok &= parents[k] != 0 && refs[k] != NULL;
    }
    printf("documents urls %d names %d\n", urls_ok, names_ok);
    for (CFIndex k = 0; k < found; ++k) {
        if (refs[k]) CFRelease(refs[k]);
        if (urls[k]) CFRelease(urls[k]);
        if (names[k]) CFRelease(names[k]);
    }
    CFRelease(s);
    SKSearchGroupRef group = SKSearchGroupCreate(CFArrayCreate(NULL, (const void **)&index, 1, &kCFTypeArrayCallBacks));
    SKSearchResultsRef results = SKSearchResultsCreateWithQuery(group, CFSTR("pears"), kSKSearchRanked, 4, NULL, NULL);
    SKDocumentRef docs[2] = {0};
    SKIndexRef indexes[2] = {0};
    float rs[2] = {0};
    CFIndex n = SKSearchResultsGetInfoInRange(results, CFRangeMake(0, 1), docs, indexes, rs);
    printf("results %ld count %ld same index %d doc %d\n", (long)n, (long)SKSearchResultsGetCount(results), indexes[0] == index,
           docs[0] != NULL);
    CFRelease(results);
    CFRelease(group);
    SKSummaryRef sum = SKSummaryCreateWithString(CFSTR("First sentence here. Second sentence follows.\n\nNew paragraph now."));
    CFIndex rank[4] = {0}, sentence[4] = {0}, paragraph[4] = {0};
    CFIndex m = SKSummaryGetSentenceSummaryInfo(sum, 2, rank, sentence, paragraph);
    CFIndex prank[4] = {0}, pindex[4] = {0};
    CFIndex pm = SKSummaryGetParagraphSummaryInfo(sum, 2, prank, pindex);
    printf("summary %ld %ld %ld %ld paragraphs %ld %ld %ld\n", (long)m, (long)rank[0], (long)sentence[0], (long)paragraph[1], (long)pm,
           (long)prank[0], (long)pindex[1]);
    CFRelease(sum);
    CFRelease(d1);
    CFRelease(d2);
    CFRelease(u1);
    CFRelease(u2);
    SKIndexClose(index);
    CFRelease(data);
}

static void decimals(void)
{
    static const unsigned char bytes[10] = {0x3f, 0xff, 0xc0, 0x00, 0, 0, 0, 0, 0, 0};
    extended80 x;
    memcpy(&x, bytes, 10);
    long double v = 0;
    x80told(&x, &v);
    extended80 back = {0, {0, 0, 0, 0}};
    long double two = 2.0L;
    ldtox80(&two, &back);
    printf("x80 %.3f back %04x %04x %04x\n", (double)v, (unsigned short)back.exp, back.man[0], back.man[1]);
    long double nan = 0.0L / 0.0L;
    printf("relation %d %d %d %d\n", relationl(v, two), relationl(two, v), relationl(v, v), relationl(nan, v));
    decimal d;
    memset(&d, 0, sizeof(d));
    d.sgn = 1;
    d.exp = -2;
    d.sig.length = 3;
    memcpy(d.sig.text, "125", 3);
    printf("dec2numl %.4f\n", (double)dec2numl(&d));
    decform f = {FLOATDECIMAL, 0, 5};
    decimal out;
    memset(&out, 0, sizeof(out));
    num2decl(&f, (long double)1.25, &out);
    printf("num2decl %d %d %.*s\n", out.sgn, out.exp, out.sig.length, (const char *)out.sig.text);
}

int main(void)
{
    pstrings();
    endian();
    services();
    keychain();
    metadata();
    search();
    decimals();
    return 0;
}
