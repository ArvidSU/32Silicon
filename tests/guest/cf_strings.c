#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static void show(const char *label, CFStringRef s)
{
    char buffer[512];
    if (!s) {
        printf("%s: (null)\n", label);
        return;
    }
    if (!CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8)) strcpy(buffer, "<unconvertible>");
    printf("%s: [%s] len=%ld\n", label, buffer, (long)CFStringGetLength(s));
}

static CFStringRef format(CFStringRef f, ...)
{
    va_list args;
    va_start(args, f);
    CFStringRef s = CFStringCreateWithFormatAndArguments(NULL, NULL, f, args);
    va_end(args);
    return s;
}

static void constants(void)
{
    CFStringRef a = CFSTR("hello constant");
    CFStringRef b = CFSTR("café ☃");
    show("constant", a);
    show("unicode constant", b);
    printf("same constant twice: %d\n", CFSTR("hello constant") == a);
    printf("retain returns same: %d\n", CFRetain(a) == a);
    CFRelease(a);
    CFRelease(a);
    show("still alive after extra releases", a);
    const char *p = CFStringGetCStringPtr(a, kCFStringEncodingMacRoman);
    printf("constant cstring ptr: %s\n", p ? p : "(null)");
    printf("type is string: %d\n", CFGetTypeID(a) == CFStringGetTypeID());
    printf("retain count large: %d\n", CFGetRetainCount(a) > 1000);
    CFStringRef copy = CFStringCreateWithCString(NULL, "hello constant", kCFStringEncodingASCII);
    printf("equal to copy: %d hash equal: %d\n", CFEqual(a, copy), CFHash(a) == CFHash(copy));
    printf("compare: %ld %ld %ld\n", (long)CFStringCompare(a, copy, 0), (long)CFStringCompare(CFSTR("abc"), CFSTR("ABD"), kCFCompareCaseInsensitive),
           (long)CFStringCompare(CFSTR("b"), CFSTR("a"), 0));
    CFRelease(copy);
}

static void creation(void)
{
    CFStringRef s = CFStringCreateWithCString(NULL, "created from C", kCFStringEncodingUTF8);
    show("cstring", s);
    printf("retain count: %ld\n", (long)CFGetRetainCount(s));
    CFRetain(s);
    printf("retain count after retain: %ld\n", (long)CFGetRetainCount(s));
    CFRelease(s);
    const char *p = CFStringGetCStringPtr(s, kCFStringEncodingMacRoman);
    printf("cstring ptr matches or null: %d\n", p == NULL || strcmp(p, "created from C") == 0);
    CFRelease(s);

    unsigned char pstr[] = "\x06pascal";
    s = CFStringCreateWithPascalString(NULL, pstr, kCFStringEncodingMacRoman);
    show("pascal", s);
    unsigned char out[32];
    printf("get pascal: %d %d %.*s\n", CFStringGetPascalString(s, out, sizeof(out), kCFStringEncodingMacRoman), out[0], out[0], out + 1);
    CFRelease(s);

    UniChar chars[] = {'u', 'n', 'i', 0x00e9};
    s = CFStringCreateWithCharacters(NULL, chars, 4);
    show("unichars", s);
    UniChar back[4] = {0};
    CFStringGetCharacters(s, CFRangeMake(1, 3), back);
    printf("characters: %x %x %x at 3: %x\n", back[0], back[1], back[2], CFStringGetCharacterAtIndex(s, 3));
    UInt8 bytes[16];
    CFIndex used = 0;
    CFIndex converted = CFStringGetBytes(s, CFRangeMake(0, 4), kCFStringEncodingUTF8, 0, false, bytes, sizeof(bytes), &used);
    printf("bytes: converted %ld used %ld last %02x %02x\n", (long)converted, (long)used, bytes[used - 2], bytes[used - 1]);
    CFRelease(s);

    s = CFStringCreateWithBytes(NULL, (const UInt8 *)"bytes!", 5, kCFStringEncodingASCII, false);
    show("bytes", s);
    CFStringRef sub = CFStringCreateWithSubstring(NULL, s, CFRangeMake(1, 3));
    show("substring", sub);
    CFRelease(sub);
    CFRelease(s);

    char *buffer = strdup("no copy please");
    s = CFStringCreateWithCStringNoCopy(NULL, buffer, kCFStringEncodingASCII, kCFAllocatorMalloc);
    show("nocopy", s);
    CFRelease(s);

    s = CFStringCreateWithFileSystemRepresentation(NULL, "/tmp/some file");
    char path[64];
    printf("fsrep: %d %s\n", CFStringGetFileSystemRepresentation(s, path, sizeof(path)), path);
    CFRelease(s);
}

static void searching(void)
{
    CFStringRef s = CFSTR("The quick brown fox jumps over the lazy dog");
    CFRange r = CFStringFind(s, CFSTR("fox"), 0);
    printf("find fox: %ld %ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("cat"), 0);
    printf("find cat: %ld %ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("THE"), kCFCompareCaseInsensitive | kCFCompareBackwards);
    printf("find THE backwards: %ld\n", (long)r.location);
    CFRange found;
    Boolean ok = CFStringFindWithOptions(s, CFSTR("o"), CFRangeMake(20, 23), 0, &found);
    printf("find o from 20: %d %ld\n", ok, (long)found.location);
    printf("prefix/suffix: %d %d %d\n", CFStringHasPrefix(s, CFSTR("The")), CFStringHasSuffix(s, CFSTR("dog")),
           CFStringHasSuffix(s, CFSTR("cat")));
    CFArrayRef parts = CFStringCreateArrayBySeparatingStrings(NULL, CFSTR("a,b,,c"), CFSTR(","));
    printf("split count: %ld\n", (long)CFArrayGetCount(parts));
    for (CFIndex k = 0; k < CFArrayGetCount(parts); ++k) show("  part", CFArrayGetValueAtIndex(parts, k));
    CFStringRef joined = CFStringCreateByCombiningStrings(NULL, parts, CFSTR("+"));
    show("joined", joined);
    CFRelease(joined);
    CFRelease(parts);
    printf("int value: %d double value: %.3f\n", (int)CFStringGetIntValue(CFSTR("  -42abc")), CFStringGetDoubleValue(CFSTR("3.25")));
    CFIndex begin, end, contents;
    CFStringGetLineBounds(CFSTR("one\ntwo\nthree"), CFRangeMake(5, 1), &begin, &end, &contents);
    printf("line bounds: %ld %ld %ld\n", (long)begin, (long)end, (long)contents);
    CFCharacterSetRef digits = CFCharacterSetGetPredefined(kCFCharacterSetDecimalDigit);
    ok = CFStringFindCharacterFromSet(CFSTR("abc123"), digits, CFRangeMake(0, 6), 0, &found);
    printf("first digit: %d %ld member 7: %d member x: %d\n", ok, (long)found.location, CFCharacterSetIsCharacterMember(digits, '7'),
           CFCharacterSetIsCharacterMember(digits, 'x'));
}

static void mutation(void)
{
    CFMutableStringRef m = CFStringCreateMutable(NULL, 0);
    CFStringAppend(m, CFSTR("Hello"));
    CFStringAppendCString(m, ", world", kCFStringEncodingASCII);
    UniChar bang = '!';
    CFStringAppendCharacters(m, &bang, 1);
    show("appended", m);
    CFStringInsert(m, 0, CFSTR(">> "));
    CFStringReplace(m, CFRangeMake(3, 5), CFSTR("Goodbye"));
    show("replaced", m);
    CFStringDelete(m, CFRangeMake(0, 3));
    show("deleted", m);
    CFIndex n = CFStringFindAndReplace(m, CFSTR("o"), CFSTR("0"), CFRangeMake(0, CFStringGetLength(m)), 0);
    printf("replacements: %ld\n", (long)n);
    show("find and replace", m);
    CFStringUppercase(m, NULL);
    show("upper", m);
    CFStringLowercase(m, NULL);
    show("lower", m);
    CFStringReplaceAll(m, CFSTR("   padded  "));
    CFStringTrimWhitespace(m);
    show("trimmed", m);
    CFStringPad(m, CFSTR("."), 10, 0);
    show("padded", m);
    CFStringAppendFormat(m, NULL, CFSTR("[%d-%s]"), 7, "seven");
    show("append format", m);
    const char *p = CFStringGetCStringPtr(m, kCFStringEncodingASCII);
    char expected[64];
    CFStringGetCString(m, expected, sizeof(expected), kCFStringEncodingASCII);
    printf("mutable cstring ptr ok: %d\n", p == NULL || strcmp(p, expected) == 0);
    CFStringRef copy = CFStringCreateCopy(NULL, m);
    CFStringAppend(m, CFSTR("more"));
    show("copy unaffected", copy);
    CFMutableStringRef mc = CFStringCreateMutableCopy(NULL, 0, copy);
    CFStringCapitalize(mc, NULL);
    show("capitalized", mc);
    CFRelease(mc);
    CFRelease(copy);
    CFRelease(m);
}

static void formatting(void)
{
    CFNumberRef n;
    int forty_two = 42;
    n = CFNumberCreate(NULL, kCFNumberIntType, &forty_two);
    CFStringRef s = CFStringCreateWithFormat(NULL, NULL, CFSTR("int %d, neg %i, hex %x/%X, oct %o, unsigned %u"), 42, -7, 255, 255, 8, 4000000000u);
    show("format ints", s);
    CFRelease(s);
    s = CFStringCreateWithFormat(NULL, NULL, CFSTR("double %f %.2f %8.3f|%-8.1f|%e %g"), 3.14159, 2.5, 1.0 / 3.0, 9.75, 12345.678, 0.0001);
    show("format doubles", s);
    CFRelease(s);
    s = CFStringCreateWithFormat(NULL, NULL, CFSTR("long long %lld %llu %qd, long %ld %lu"), -1234567890123LL, 18446744073709551615ULL, 99LL, -5L, 6UL);
    show("format long", s);
    CFRelease(s);
    s = CFStringCreateWithFormat(NULL, NULL, CFSTR("str [%s] [%10s] [%-6s] [%.3s] char %c pct %%"), "abc", "right", "left", "truncate", 'Z');
    show("format strings", s);
    CFRelease(s);
    s = CFStringCreateWithFormat(NULL, NULL, CFSTR("object %@ number %@ null %@"), CFSTR("str"), n, NULL);
    show("format objects", s);
    CFRelease(s);
    s = CFStringCreateWithFormat(NULL, NULL, CFSTR("%2$@ before %1$d, then %3$.1f"), 5, CFSTR("second"), 1.25);
    show("format positional", s);
    CFRelease(s);
    s = CFStringCreateWithFormat(NULL, NULL, CFSTR("star [%*d] [%-*d] [%.*f] short %hd char %hhd"), 6, 42, 4, 7, 2, 3.14159, (short)-3, (signed char)300);
    show("format star", s);
    CFRelease(s);
    static const UniChar wide[] = {'w', 'i', 'd', 'e', 0};
    s = CFStringCreateWithFormat(NULL, NULL, CFSTR("unichars %S unichar %C café"), wide, (UniChar)0x263a);
    show("format unicode", s);
    CFRelease(s);
    s = format(CFSTR("via va_list %d %@ %.1f"), 1, CFSTR("two"), 3.0);
    show("format va_list", s);
    CFRelease(s);
    CFRelease(n);
}

static void encodings(void)
{
    printf("system encoding is MacRoman: %d\n", CFStringGetSystemEncoding() == kCFStringEncodingMacRoman);
    printf("max size utf8 for 10: %ld\n", (long)CFStringGetMaximumSizeForEncoding(10, kCFStringEncodingUTF8));
    printf("windows codepage 1252 -> %x -> %u\n", (unsigned)CFStringConvertWindowsCodepageToEncoding(1252),
           (unsigned)CFStringConvertEncodingToWindowsCodepage(kCFStringEncodingWindowsLatin1));
    show("IANA name utf8", CFStringConvertEncodingToIANACharSetName(kCFStringEncodingUTF8));
    printf("IANA iso-8859-1: %x\n", (unsigned)CFStringConvertIANACharSetNameToEncoding(CFSTR("iso-8859-1")));
    CFStringRef s = CFStringCreateWithCString(NULL, "caf\xc3\xa9", kCFStringEncodingUTF8);
    printf("smallest encoding macroman: %d\n", CFStringGetSmallestEncoding(s) == kCFStringEncodingMacRoman);
    char latin[16];
    printf("to latin1: %d %02x\n", CFStringGetCString(s, latin, sizeof(latin), kCFStringEncodingISOLatin1), (unsigned char)latin[3]);
    printf("to ascii fails: %d\n", CFStringGetCString(s, latin, sizeof(latin), kCFStringEncodingASCII));
    CFDataRef external = CFStringCreateExternalRepresentation(NULL, s, kCFStringEncodingUTF8, 0);
    printf("external length: %ld\n", (long)CFDataGetLength(external));
    CFStringRef back = CFStringCreateFromExternalRepresentation(NULL, external, kCFStringEncodingUTF8);
    printf("round trip equal: %d\n", CFEqual(back, s));
    CFRelease(back);
    CFRelease(external);
    CFRelease(s);
}

int main(void)
{
    constants();
    creation();
    searching();
    mutation();
    formatting();
    encodings();
    return 0;
}
