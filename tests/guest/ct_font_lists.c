// sdk: 10.6
// Finding fonts: descriptors, collections, lists of families and files, and fonts a program registers.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "small_font.h"

static void text(const char *label, CFStringRef s)
{
    char buffer[200] = "NULL";
    if (s) CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf(" %s '%s'", label, buffer);
}
static int has(CFArrayRef a, CFStringRef s) { return a ? CFArrayContainsValue(a, CFRangeMake(0, CFArrayGetCount(a)), s) : -1; }
static void descriptor(const char *label, CTFontDescriptorRef d)
{
    printf("%s:", label);
    if (!d) {
        printf(" NULL\n");
        return;
    }
    text("name", CTFontDescriptorCopyAttribute(d, kCTFontNameAttribute));
    text("family", CTFontDescriptorCopyAttribute(d, kCTFontFamilyNameAttribute));
    text("style", CTFontDescriptorCopyAttribute(d, kCTFontStyleNameAttribute));
    CFStringRef language = NULL;
    text("display", CTFontDescriptorCopyLocalizedAttribute(d, kCTFontDisplayNameAttribute, &language));
    CFDictionaryRef traits = CTFontDescriptorCopyAttribute(d, kCTFontTraitsAttribute);
    CFNumberRef n = traits ? CFDictionaryGetValue(traits, kCTFontSymbolicTrait) : NULL;
    int symbolic = -1;
    if (n) CFNumberGetValue(n, kCFNumberIntType, &symbolic);
    printf(" traits %x\n", symbolic & 0xffff);
}
static CTFontDescriptorRef wanted(const CFStringRef *keys, const CFTypeRef *values, int n)
{
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void **)keys, values, n, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef made = CTFontDescriptorCreateWithAttributes(d);
    CFRelease(d);
    return made;
}
static void found(const char *label)
{
    CTFontRef f = CTFontCreateWithName(CFSTR("SmallBoxes"), 10, NULL);
    CFStringRef name = CTFontCopyPostScriptName(f);
    printf("%s: by name %d in the families %d in the names %d\n", label, CFEqual(name, CFSTR("SmallBoxes")), has(CTFontManagerCopyAvailableFontFamilyNames(), CFSTR("Small Boxes")), has(CTFontManagerCopyAvailablePostScriptNames(), CFSTR("SmallBoxes")));
}
static void error(const char *label, bool ok, CFErrorRef e)
{
    printf("%s %d", label, ok);
    if (e) {
        text("domain", CFErrorGetDomain(e));
        printf(" code %d", (int)CFErrorGetCode(e));
    }
    printf("\n");
}

int main(void)
{
    CTFontDescriptorRef d = CTFontDescriptorCreateWithNameAndSize(CFSTR("Helvetica-Bold"), 14);
    descriptor("by name", d);
    CFSetRef must = CFSetCreate(NULL, (const void *[]){kCTFontNameAttribute}, 1, &kCFTypeSetCallBacks);
    descriptor("matched", CTFontDescriptorCreateMatchingFontDescriptor(d, must));
    CFStringRef family = CFSTR("Courier");
    d = wanted(&kCTFontFamilyNameAttribute, (const CFTypeRef *)&family, 1);
    CFSetRef same = CFSetCreate(NULL, (const void *[]){kCTFontFamilyNameAttribute}, 1, &kCFTypeSetCallBacks);
    CFArrayRef all = CTFontDescriptorCreateMatchingFontDescriptors(d, same);
    printf("couriers %d\n", all ? (int)CFArrayGetCount(all) : -1);
    for (CFIndex k = 0; all && k < CFArrayGetCount(all); ++k) {
        CFStringRef n = CTFontDescriptorCopyAttribute(CFArrayGetValueAtIndex(all, k), kCTFontNameAttribute);
        if (CFEqual(n, CFSTR("Courier-Bold"))) descriptor("one of them", CFArrayGetValueAtIndex(all, k));
    }
    CTFontCollectionRef c = CTFontCollectionCreateWithFontDescriptors(CFArrayCreate(NULL, (const void **)&d, 1, &kCFTypeArrayCallBacks), NULL);
    all = CTFontCollectionCreateMatchingFontDescriptors(c);
    printf("collection type %d has %d", CFGetTypeID(c) == CTFontCollectionGetTypeID(), all ? (int)CFArrayGetCount(all) : -1);
    CTFontDescriptorRef times = CTFontDescriptorCreateWithNameAndSize(CFSTR("Times-Roman"), 0);
    c = CTFontCollectionCreateCopyWithFontDescriptors(c, CFArrayCreate(NULL, (const void **)&times, 1, &kCFTypeArrayCallBacks), NULL);
    all = CTFontCollectionCreateMatchingFontDescriptors(c);
    printf(" more %d", all ? CFArrayGetCount(all) > 3 : -1);
    c = CTFontCollectionCreateFromAvailableFonts(NULL);
    all = CTFontCollectionCreateMatchingFontDescriptors(c);
    printf(" available %d\n", all ? CFArrayGetCount(all) > 50 : -1);
    printf("families have Helvetica %d Courier %d Times %d nothing %d", has(CTFontManagerCopyAvailableFontFamilyNames(), CFSTR("Helvetica")), has(CTFontManagerCopyAvailableFontFamilyNames(), CFSTR("Courier")), has(CTFontManagerCopyAvailableFontFamilyNames(), CFSTR("Times")), has(CTFontManagerCopyAvailableFontFamilyNames(), CFSTR("no such family")));
    printf(" names have Helvetica-Bold %d files %d\n", has(CTFontManagerCopyAvailablePostScriptNames(), CFSTR("Helvetica-Bold")), CFArrayGetCount(CTFontManagerCopyAvailableFontURLs()) > 20);

    CTFontRef f = CTFontCreateWithNameAndOptions(CFSTR("Helvetica"), 12, NULL, kCTFontOptionsPreventAutoActivation);
    text("with options", CTFontCopyPostScriptName(f));
    CTFontRef other = CTFontCreateCopyWithFamily(f, 0, NULL, CFSTR("Courier"));
    text("another family", other ? CTFontCopyPostScriptName(other) : NULL);
    other = CTFontCreateCopyWithSymbolicTraits(f, 0, NULL, kCTFontBoldTrait | kCTFontItalicTrait, kCTFontBoldTrait | kCTFontItalicTrait);
    text("bold italic", other ? CTFontCopyPostScriptName(other) : NULL);
    UniChar japanese = 0x3042;
    other = CTFontCreateForString(f, CFStringCreateWithCharacters(NULL, &japanese, 1), CFRangeMake(0, 1));
    CGGlyph glyph = 0;
    printf(" for japanese another %d has it %d\n", !CFEqual(CTFontCopyPostScriptName(other), CFSTR("Helvetica")), CTFontGetGlyphsForCharacters(other, &japanese, &glyph, 1));
    d = CTFontDescriptorCreateWithNameAndSize(CFSTR("Times-Roman"), 18);
    f = CTFontCreateWithFontDescriptorAndOptions(d, 0, NULL, kCTFontOptionsDefault);
    text("from a descriptor", CTFontCopyPostScriptName(f));
    printf(" size %.1f given a size %.1f\n", CTFontGetSize(f), CTFontGetSize(CTFontCreateWithFontDescriptor(d, 9, NULL)));
    d = CTFontDescriptorCreateCopyWithFeature(d, CFNumberCreate(NULL, kCFNumberIntType, &(int){1}), CFNumberCreate(NULL, kCFNumberIntType, &(int){2}));
    CFArrayRef features = CTFontDescriptorCopyAttribute(d, kCTFontFeatureSettingsAttribute);
    printf("features %d", features ? (int)CFArrayGetCount(features) : -1);
    d = CTFontDescriptorCreateCopyWithVariation(d, CFNumberCreate(NULL, kCFNumberIntType, &(int){'wght'}), 1.5);
    CFDictionaryRef variation = CTFontDescriptorCopyAttribute(d, kCTFontVariationAttribute);
    printf(" variation %d", variation ? (int)CFDictionaryGetCount(variation) : -1);
    CFArrayRef languages = CTFontCopySupportedLanguages(f);
    printf(" languages en %d fr %d\n", has(languages, CFSTR("en")), has(languages, CFSTR("fr")));

    char path[100];
    snprintf(path, sizeof(path), "/tmp/ct_font_lists.%d.ttf", (int)getpid());
    CFDataRef file = small_font("Small Boxes");
    FILE *out = fopen(path, "wb");
    fwrite(CFDataGetBytePtr(file), 1, (size_t)CFDataGetLength(file), out);
    fclose(out);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (UInt8 *)path, (CFIndex)strlen(path), false);
    printf("supported %d scope %d automatic %d\n", CTFontManagerIsSupportedFont(url), CTFontManagerGetScopeForURL(url), CTFontManagerGetAutoActivationSetting(NULL));
    all = CTFontManagerCreateFontDescriptorsFromURL(url);
    printf("in the file %d\n", all ? (int)CFArrayGetCount(all) : -1);
    if (all && CFArrayGetCount(all)) {
        descriptor("first", CFArrayGetValueAtIndex(all, 0));
        f = CTFontCreateWithFontDescriptor(CFArrayGetValueAtIndex(all, 0), 10, NULL);
        text("font", CTFontCopyPostScriptName(f));
        printf(" ascent %.2f\n", CTFontGetAscent(f));
    }
    found("before");
    CFErrorRef e = NULL;
    bool ok = CTFontManagerRegisterFontsForURL(url, kCTFontManagerScopeProcess, &e);
    error("register", ok, e);
    found("registered");
    printf("scope %d\n", CTFontManagerGetScopeForURL(url));
    e = NULL;
    ok = CTFontManagerRegisterFontsForURL(url, kCTFontManagerScopeProcess, &e);
    error("again", ok, e);
    e = NULL;
    ok = CTFontManagerUnregisterFontsForURL(url, kCTFontManagerScopeProcess, &e);
    error("unregister", ok, e);
    found("unregistered");
    e = NULL;
    ok = CTFontManagerUnregisterFontsForURL(url, kCTFontManagerScopeProcess, &e);
    error("again", ok, e);
    CFArrayRef errors = NULL, urls = CFArrayCreate(NULL, (const void **)&url, 1, &kCFTypeArrayCallBacks);
    printf("a list %d", CTFontManagerRegisterFontsForURLs(urls, kCTFontManagerScopeProcess, &errors));
    printf(" errors %d", errors ? (int)CFArrayGetCount(errors) : -1);
    printf(" off %d\n", CTFontManagerUnregisterFontsForURLs(urls, kCTFontManagerScopeProcess, NULL));
    unlink(path);
    e = NULL;
    ok = CTFontManagerRegisterFontsForURL(url, kCTFontManagerScopeProcess, &e);
    error("a missing file", ok, e);
    all = CTFontManagerCreateFontDescriptorsFromURL(url);
    printf("descriptors of a missing file %d supported %d\n", all ? (int)CFArrayGetCount(all) : -1, CTFontManagerIsSupportedFont(url));
    return 0;
}
