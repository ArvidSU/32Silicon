// sdk: 10.6
// Editing a profile's elements: by index, in parts, by reference, sized, removed; descriptions and localized strings; clones,
// counts, digests and locations; profiles made from a description; a colour world's lookup table and its CMM; float bitmaps.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "colorsync_check.h"

static const char *tag(UInt32 v)
{
    static char text[4][5];
    static int turn;
    char *t = text[turn++ & 3];
    for (int k = 0; k < 4; ++k) t[k] = (char)(v >> (24 - 8 * k));
    return t;
}
static const char *text(CFStringRef s)
{
    static char out[3][200];
    static int turn;
    char *t = out[turn++ % 3];
    strcpy(t, "NULL");
    if (s) CFStringGetCString(s, t, 200, kCFStringEncodingUTF8);
    return t;
}
static CMProfileRef open_profile(const char *name)
{
    unsigned long size = 0;
    CMProfileLocation loc;
    memset(&loc, 0, sizeof(loc));
    loc.locType = cmPtrBasedProfile;
    loc.u.ptrLoc.p = (Ptr)cs_profile(name, 'S32t', 'mod1', 2.2, &size);
    CMProfileRef prof = NULL;
    CMOpenProfile(&prof, &loc);
    return prof;
}
static void elements(const char *label, CMProfileRef prof)
{
    UInt32 n = 0;
    CMCountProfileElements(prof, &n);
    printf("%s: %d", label, (int)n);
    for (UInt32 k = 1; k <= n; ++k) {
        OSType t = 0;
        UInt32 size = 0;
        Boolean refs = 9;
        CMError err = CMGetIndProfileElementInfo(prof, k, &t, &size, &refs);
        if (err) printf(" %d", (int)err);
        else printf(" %s/%d%s", tag(t), (int)size, refs ? "r" : "");
    }
    printf("\n");
}
static void modified(CMProfileRef prof)
{
    Boolean m = 9;
    CMError err = CMProfileModified(prof, &m);
    printf(" modified %d %d", (int)err, m);
}
static void floats(const char *label, CMError err, const float *f, int n)
{
    printf(" %s %d", label, (int)err);
    for (int k = 0; !err && k < n; ++k) printf(" %.3g", f[k]);
}

int main(void)
{
    CMProfileRef prof = open_profile("Elements");
    UInt32 version = 0;
    CMError err = CMGetColorSyncVersion(&version);
    printf("version %d %x\n", (int)err, (unsigned)version);
    long refs = -1;
    CMGetProfileRefCount(prof, &refs);
    printf("refs %ld clone %d", refs, (int)CMCloneProfileRef(prof));
    CMGetProfileRefCount(prof, &refs);
    printf(" %ld close %d", refs, (int)CMCloseProfile(prof));
    CMGetProfileRefCount(prof, &refs);
    printf(" %ld", refs);
    modified(prof);
    CMProfileLocation at;
    memset(&at, 0, sizeof(at));
    err = CMGetProfileLocation(prof, &at);
    printf(" location %d %d\n", (int)err, at.locType);
    CMProfileMD5 md5, md5_again;
    memset(md5, 0, sizeof(md5));
    err = CMGetProfileMD5(prof, md5);
    printf("md5 %d", (int)err);
    for (int k = 0; k < 16; ++k) printf("%s%02x", k ? "" : " ", md5[k]);
    printf("\n");
    elements("elements", prof);

    OSType t = 0;
    UInt32 size = 0;
    Boolean by_reference = 9;
    printf("index 0 %d", (int)CMGetIndProfileElementInfo(prof, 0, &t, &size, &by_reference));
    printf(" 99 %d", (int)CMGetIndProfileElementInfo(prof, 99, &t, &size, &by_reference));
    unsigned char bytes[256];
    memset(bytes, 0, sizeof(bytes));
    size = sizeof(bytes);
    err = CMGetIndProfileElement(prof, 1, &size, bytes);
    printf(" first %d %d %.4s", (int)err, (int)size, bytes);
    size = 8;
    err = CMGetPartialProfileElement(prof, 'wtpt', 8, &size, bytes);
    printf(" part %d %d %02x%02x%02x%02x", (int)err, (int)size, bytes[0], bytes[1], bytes[2], bytes[3]);
    size = 100;
    err = CMGetPartialProfileElement(prof, 'wtpt', 8, &size, bytes);
    printf(" too much %d %d", (int)err, (int)size);
    size = 4;
    err = CMGetPartialProfileElement(prof, 'zzzz', 0, &size, bytes);
    printf(" missing %d\n", (int)err);

    printf("set %d", (int)CMSetProfileElement(prof, 'tst1', 12, "text\0\0\0\0abc"));
    modified(prof);
    printf(" size %d", (int)CMSetProfileElementSize(prof, 'tst1', 20));
    printf(" part %d", (int)CMSetPartialProfileElement(prof, 'tst1', 12, 4, "wxyz"));
    printf(" beyond %d", (int)CMSetPartialProfileElement(prof, 'tst1', 18, 8, "too long"));
    printf(" new %d", (int)CMSetProfileElementSize(prof, 'tst2', 8));
    size = sizeof(bytes);
    memset(bytes, 0x55, sizeof(bytes));
    err = CMGetProfileElement(prof, 'tst1', &size, bytes);
    printf(" now %d %d", (int)err, (int)size);
    for (int k = 0; k < 16; ++k) printf("%s%02x", k ? "" : " ", bytes[k]);
    printf("\nreference %d", (int)CMSetProfileElementReference(prof, 'tst1', 'tst3'));
    printf(" to nothing %d", (int)CMSetProfileElementReference(prof, 'none', 'tst4'));
    size = sizeof(bytes);
    err = CMGetProfileElement(prof, 'tst3', &size, bytes);
    printf(" get %d %d\n", (int)err, (int)size);
    elements("changed", prof);
    printf("remove %d", (int)CMRemoveProfileElement(prof, 'tst1'));
    printf(" again %d", (int)CMRemoveProfileElement(prof, 'tst1'));
    size = sizeof(bytes);
    printf(" the other %d\n", (int)CMGetProfileElement(prof, 'tst3', &size, bytes));
    CMRemoveProfileElement(prof, 'tst2');
    CMRemoveProfileElement(prof, 'tst3');
    elements("restored", prof);

    CMAppleProfileHeader h;
    CMGetProfileHeader(prof, &h);
    h.cm2.deviceManufacturer = 'S32x';
    h.cm2.renderingIntent = cmSaturation;
    printf("header %d", (int)CMSetProfileHeader(prof, &h));
    memset(&h, 0, sizeof(h));
    CMGetProfileHeader(prof, &h);
    printf(" %s %d", tag(h.cm2.deviceManufacturer), (int)h.cm2.renderingIntent);
    err = CMGetProfileMD5(prof, md5_again);
    printf(" md5 %d changed %d\n", (int)err, memcmp(md5, md5_again, 16) != 0);

    CFStringRef s = NULL, locale = NULL;
    err = CMCopyProfileDescriptionString(prof, &s);
    printf("description %d %s", (int)err, text(s));
    char ascii[64] = "";
    Str255 mac = "";
    ScriptCode script = 99;
    UniChar wide[64];
    UInt32 n = sizeof(ascii);
    UniCharCount units = 64;
    err = CMGetProfileDescriptions(prof, ascii, &n, mac, &script, wide, &units);
    printf(" all %d %s %d mac %d script %d units %d\n", (int)err, ascii, (int)n, mac[0], script, (int)units);
    static const UniChar greek[] = {0x391, 0x392, 0x393, 0};
    printf("set %d", (int)CMSetProfileDescriptions(prof, "New name", 9, "\pMac name", smRoman, greek, 4));
    n = sizeof(ascii), units = 64, script = 99;
    memset(wide, 0, sizeof(wide));
    err = CMGetProfileDescriptions(prof, ascii, &n, mac, &script, wide, &units);
    printf(" all %d %s %d mac %.*s script %d units %d %x %x", (int)err, ascii, (int)n, mac[0], mac + 1, script, (int)units, wide[0], wide[2]);
    s = NULL;
    err = CMCopyProfileDescriptionString(prof, &s);
    printf(" string %d %s\n", (int)err, text(s));

    const void *keys[] = {CFSTR("enUS"), CFSTR("deDE")}, *values[] = {CFSTR("A colour"), CFSTR("Eine Farbe")};
    CFDictionaryRef d = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks), back = NULL;
    printf("localized %d", (int)CMSetProfileLocalizedStringDictionary(prof, 'dscm', d));
    err = CMCopyProfileLocalizedStringDictionary(prof, 'dscm', &back);
    printf(" dictionary %d %d", (int)err, back ? (int)CFDictionaryGetCount(back) : -1);
    printf(" %s", back ? text(CFDictionaryGetValue(back, CFSTR("en_US"))) : "");
    s = NULL;
    err = CMCopyProfileLocalizedString(prof, 'dscm', CFSTR("deDE"), &locale, &s);
    printf(" german %d %s %s", (int)err, text(locale), text(s));
    s = NULL, locale = NULL;
    err = CMCopyProfileLocalizedString(prof, 'dscm', CFSTR("frFR"), &locale, &s);
    printf(" french %d %d", (int)err, s != NULL);
    err = CMCopyProfileLocalizedString(prof, 'zzzz', NULL, NULL, &s);
    printf(" missing %d\n", (int)err);

    CMProfileRef made = NULL;
    CMProfileLocation none;
    memset(&none, 0, sizeof(none));
    none.locType = cmNoProfileBase;
    err = CMNewProfile(&made, &none);
    printf("new %d", (int)err);

    float gamma = 1.8f, numbers[] = {0.64f, 0.33f, 0.3f, 0.6f, 0.15f, 0.06f, 0.3127f, 0.329f};
    static CFStringRef const names[] = {CFSTR("phosphorRx"), CFSTR("phosphorRy"), CFSTR("phosphorGx"), CFSTR("phosphorGy"), CFSTR("phosphorBx"), CFSTR("phosphorBy"), CFSTR("whitePointx"), CFSTR("whitePointy")};
    CFMutableDictionaryRef spec = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(spec, CFSTR("profileType"), CFSTR("displayRGB"));
    CFDictionarySetValue(spec, CFSTR("targetGamma"), CFNumberCreate(NULL, kCFNumberFloatType, &gamma));
    CFDictionarySetValue(spec, CFSTR("gammaR"), CFNumberCreate(NULL, kCFNumberFloatType, &gamma));
    CFDictionarySetValue(spec, CFSTR("gammaG"), CFNumberCreate(NULL, kCFNumberFloatType, &gamma));
    CFDictionarySetValue(spec, CFSTR("gammaB"), CFNumberCreate(NULL, kCFNumberFloatType, &gamma));
    CFDictionarySetValue(spec, CFSTR("gamma"), CFNumberCreate(NULL, kCFNumberFloatType, &gamma));
    for (int k = 0; k < 8; ++k) CFDictionarySetValue(spec, names[k], CFNumberCreate(NULL, kCFNumberFloatType, &numbers[k]));
    CFDictionarySetValue(spec, CFSTR("description"), CFSTR("Made here"));
    err = CMMakeProfile(made, spec);
    printf(" make %d", (int)err);
    s = NULL;
    err = CMCopyProfileDescriptionString(made, &s);
    printf(" named %d %s\n", (int)err, text(s));
    memset(&h, 0, sizeof(h));
    CMGetProfileHeader(made, &h);
    printf("class %s space %s pcs %s\n", tag(h.cm2.profileClass), tag(h.cm2.dataColorSpace), tag(h.cm2.profileConnectionSpace));
    static const OSType points[] = {'rXYZ', 'gXYZ', 'bXYZ', 'wtpt', 'rTRC'};
    for (int k = 0; k < 5; ++k) {
        size = sizeof(bytes);
        memset(bytes, 0, sizeof(bytes));
        err = CMGetProfileElement(made, points[k], &size, bytes);
        printf(" %s %d", tag(points[k]), (int)err);
        if (k < 4) for (int c = 0; c < 3; ++c) printf(" %.2f", (int)CFSwapInt32BigToHost(*(UInt32 *)(bytes + 8 + 4 * c)) / 65536.0);
    }
    CFMutableDictionaryRef empty = CFDictionaryCreateMutable(NULL, 0, NULL, NULL);
    printf(" from nothing %d\n", (int)CMMakeProfile(made, empty));

    CMProfileRef other = open_profile("Other");
    CMWorldRef world = NULL;
    err = NCWNewColorWorld(&world, other, other);
    printf("world %d cmm %s", (int)err, tag(CWGetCMMSignature(world)));
    unsigned char wide_table[4 * 27];
    err = CWFillLookupTexture(world, 3, cmTextureRGBtoRGBX8, sizeof(wide_table), wide_table);
    printf(" table %d", (int)err);
    if (!err) for (int k = 0; k < 27; k += 13) printf(" (%d %d %d)", wide_table[4 * k], wide_table[4 * k + 1], wide_table[4 * k + 2]);
    printf(" too small %d\n", (int)CWFillLookupTexture(world, 3, cmTextureRGBtoRGBX8, 20, wide_table));

    float in[6] = {0.2f, 0.4f, 0.6f, 1, 0.5f, 0}, out[6] = {0};
    CMFloatBitmap a = CMFloatBitmapMakeChunky(in, 1, 2, cmRGBData), b = CMFloatBitmapMakeChunky(out, 1, 2, cmHSVData);
    printf("bitmap version %d height %d width %d strides %d %d space %s flags %d planes %d %d\n", (int)a.version, (int)a.height, (int)a.width, (int)a.rowStride, (int)a.colStride, tag(a.space), (int)a.flags, (int)(a.buffers[1] - in), (int)(a.buffers[2] - in));
    err = CMConvertRGBFloatBitmap(&a, &b);
    floats("hsv", err, out, 6);
    b.space = cmHLSData;
    err = CMConvertRGBFloatBitmap(&a, &b);
    floats("hls", err, out, 6);
    printf("\n");
    a.space = cmXYZData, b.space = cmLabData;
    err = CMConvertXYZFloatBitmap(&a, kCMIlluminantD50, &b, kCMIlluminantD50, cmBradfordChromaticAdaptation);
    floats("lab", err, out, 6);
    b.space = cmYxyData;
    err = CMConvertXYZFloatBitmap(&a, kCMIlluminantD50, &b, kCMIlluminantD50, cmBradfordChromaticAdaptation);
    floats("yxy", err, out, 6);
    b.space = cmXYZData;
    err = CMConvertXYZFloatBitmap(&a, kCMIlluminantD50, &b, kCMIlluminantD65, cmBradfordChromaticAdaptation);
    floats("to d65", err, out, 6);
    a.space = b.space = cmRGBData;
    err = CMMatchFloatBitmap(world, &a, &b);
    printf("\n");
    floats("same profile", err, out, 6);
    printf("\n");
    CWDisposeColorWorld(world);
    printf("close %d %d %d\n", (int)CMCloseProfile(made), (int)CMCloseProfile(other), (int)CMCloseProfile(prof));
    return 0;
}
