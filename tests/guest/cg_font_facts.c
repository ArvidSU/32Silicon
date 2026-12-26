// sdk: 10.6
// What Core Graphics and Core Text say about a font whose every number is known.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include "small_font.h"

static void text(const char *label, CFStringRef s)
{
    char buffer[200] = "NULL";
    if (s) CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf(" %s '%s'", label, buffer);
}
static double near0(double v) { return fabs(v) < 0.0005 ? 0 : v; }
static void rect(const char *label, CGRect r) { printf(" %s %.2f %.2f %.2f %.2f", label, near0(r.origin.x), near0(r.origin.y), near0(r.size.width), near0(r.size.height)); }

int main(void)
{
    CFDataRef file = small_font("Small Boxes");
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(file);
    CGFontRef font = CGFontCreateWithDataProvider(provider);
    CGDataProviderRelease(provider);
    printf("font %d type %d retained %d glyphs %d units %d ascent %d descent %d leading %d cap %d stem %.0f slant %.0f", font != NULL, font && CFGetTypeID(font) == CGFontGetTypeID(), CGFontRetain(font) == font, (int)CGFontGetNumberOfGlyphs(font),
           CGFontGetUnitsPerEm(font), CGFontGetAscent(font), CGFontGetDescent(font), CGFontGetLeading(font), CGFontGetCapHeight(font), CGFontGetStemV(font), CGFontGetItalicAngle(font));
    CGFontRelease(font);
    rect("box", CGFontGetFontBBox(font));
    text("name", CGFontCopyPostScriptName(font));
    text("full", CGFontCopyFullName(font));
    printf("\n");
    CGGlyph glyphs[] = {0, 1, 2, 27, 28, 45, 54, 55};
    int advances[8];
    CGRect boxes[8];
    printf("advances %d", CGFontGetGlyphAdvances(font, glyphs, 8, advances));
    for (int k = 0; k < 8; ++k) printf(" %d", advances[k]);
    printf("\nboxes %d", CGFontGetGlyphBBoxes(font, glyphs, 8, boxes));
    for (int k = 0; k < 8; ++k) rect("", boxes[k]);
    printf("\nnames");
    for (int k = 0; k < 8; ++k) text("", CGFontCopyGlyphNameForGlyph(font, glyphs[k]));
    printf(" back %d %d %d\n", CGFontGetGlyphWithGlyphName(font, CFSTR("A")), CGFontGetGlyphWithGlyphName(font, CFSTR("hyphen")), CGFontGetGlyphWithGlyphName(font, CFSTR("nothing")));
    CFArrayRef tags = CGFontCopyTableTags(font), axes = CGFontCopyVariationAxes(font);
    CFDictionaryRef variations = CGFontCopyVariations(font);
    CFDataRef head = CGFontCopyTableForTag(font, 'head');
    printf("tables %d head %d missing %d axes %d variations %d", (int)CFArrayGetCount(tags), (int)CFDataGetLength(head), CGFontCopyTableForTag(font, 'GPOS') != NULL, axes != NULL, variations != NULL);
    CGFontRef varied = CGFontCreateCopyWithVariations(font, NULL);
    printf(" varied %d", varied != NULL);
    printf(" subsets %d %d %d\n", CGFontCanCreatePostScriptSubset(font, kCGFontPostScriptFormatType1), CGFontCanCreatePostScriptSubset(font, kCGFontPostScriptFormatType3), CGFontCanCreatePostScriptSubset(font, kCGFontPostScriptFormatType42));
    CGGlyph encoding[256] = {0};
    for (int k = 0; k < 26; ++k) encoding[65 + k] = (CGGlyph)(2 + k);
    CFDataRef subset = CGFontCreatePostScriptSubset(font, CFSTR("ABCDEF+Small"), kCGFontPostScriptFormatType3, glyphs, 8, encoding), list = CGFontCreatePostScriptEncoding(font, encoding);
    printf("subset %d encoding %d\n", subset && CFDataGetLength(subset) > 100, list && CFDataGetLength(list) > 20);

    CGAffineTransform slanted = CGAffineTransformMake(1, 0, 0.5, 1, 0, 0);
    for (int way = 0; way < 3; ++way) {
        CTFontRef ct = CTFontCreateWithGraphicsFont(font, way ? 20 : 12, way == 2 ? &slanted : NULL, NULL);
        CGAffineTransform m = CTFontGetMatrix(ct);
        printf("core text %d size %.1f matrix %.1f %.1f %.1f %.1f ascent %.2f descent %.2f leading %.2f units %u glyphs %d underline %.2f %.2f slant %.2f cap %.2f", CFGetTypeID(ct) == CTFontGetTypeID(), CTFontGetSize(ct), m.a, m.b, m.c, m.d, CTFontGetAscent(ct),
               CTFontGetDescent(ct), CTFontGetLeading(ct), CTFontGetUnitsPerEm(ct), (int)CTFontGetGlyphCount(ct), CTFontGetUnderlinePosition(ct), CTFontGetUnderlineThickness(ct), CTFontGetSlantAngle(ct), CTFontGetCapHeight(ct));
        rect("box", CTFontGetBoundingBox(ct));
        printf("\n traits %x encoding %d", (unsigned)CTFontGetSymbolicTraits(ct), (int)CTFontGetStringEncoding(ct));
        CGSize each[8];
        CGRect around[8];
        double total = CTFontGetAdvancesForGlyphs(ct, kCTFontDefaultOrientation, glyphs, each, 8);
        printf(" advances %.2f:", total);
        for (int k = 0; k < 8; ++k) printf(" %.2f,%.2f", each[k].width, near0(each[k].height));
        CTFontGetBoundingRectsForGlyphs(ct, kCTFontDefaultOrientation, glyphs, around, 8);
        printf(" A around %d", around[2].origin.x > -1 && around[2].origin.x <= 1 && around[2].size.height >= 8.3 && around[2].size.height < 15.1);
        CGPathRef path = CTFontCreatePathForGlyph(ct, 2, NULL);
        rect("path", CGPathGetBoundingBox(path));
        CGPathRef nothing = CTFontCreatePathForGlyph(ct, 1, NULL);
        printf(" of a space %d\n", nothing != NULL);
        CFRelease(ct);
    }
    CTFontRef ct = CTFontCreateWithGraphicsFont(font, 10, NULL, NULL);
    text("PostScript", CTFontCopyPostScriptName(ct));
    text("family", CTFontCopyFamilyName(ct));
    text("full", CTFontCopyFullName(ct));
    text("display", CTFontCopyDisplayName(ct));
    printf("\n");
    static const CFStringRef *names[] = {&kCTFontCopyrightNameKey, &kCTFontFamilyNameKey, &kCTFontSubFamilyNameKey, &kCTFontStyleNameKey, &kCTFontUniqueNameKey, &kCTFontFullNameKey, &kCTFontVersionNameKey, &kCTFontPostScriptNameKey, &kCTFontTrademarkNameKey};
    for (int k = 0; k < 9; ++k) {
        text("name", *names[k]);
        text("", CTFontCopyName(ct, *names[k]));
        CFStringRef language = NULL;
        text("localized", CTFontCopyLocalizedName(ct, *names[k], &language));
        printf("\n");
    }
    UniChar characters[] = {'A', 'z', ' ', 0xe9, '-'};
    CGGlyph found[5];
    printf("glyphs all %d:", CTFontGetGlyphsForCharacters(ct, characters, found, 5));
    for (int k = 0; k < 5; ++k) printf(" %d", found[k]);
    printf(" by name %d %d\n", CTFontGetGlyphWithName(ct, CFSTR("B")), CTFontGetGlyphWithName(ct, CFSTR("nothing")));
    CFCharacterSetRef set = CTFontCopyCharacterSet(ct);
    printf("set %d %d %d", CFCharacterSetIsCharacterMember(set, 'Q'), CFCharacterSetIsCharacterMember(set, '1'), CFCharacterSetIsCharacterMember(set, 0xe9));
    CFDictionaryRef traits = CTFontCopyTraits(ct);
    CFNumberRef width = CFDictionaryGetValue(traits, kCTFontWidthTrait), slant = CFDictionaryGetValue(traits, kCTFontSlantTrait);
    double values[3] = {-9, -9, -9};
    if (width) CFNumberGetValue(width, kCFNumberDoubleType, values + 1);
    if (slant) CFNumberGetValue(slant, kCFNumberDoubleType, values + 2);
    printf(" width %.2f slant %.2f", values[1], values[2]);
    CFDataRef table = CTFontCopyTable(ct, kCTFontTableHead, 0);
    CFArrayRef all = CTFontCopyAvailableTables(ct, 0), features = CTFontCopyFeatures(ct), settings = CTFontCopyFeatureSettings(ct), axis = CTFontCopyVariationAxes(ct);
    CFDictionaryRef variation = CTFontCopyVariation(ct);
    printf(" head %d tables %d features %d settings %d axes %d variation %d\n", table ? (int)CFDataGetLength(table) : -1, all ? (int)CFArrayGetCount(all) : -1, features != NULL, settings != NULL, axis != NULL, variation != NULL);
    CGFontRef back = CTFontCopyGraphicsFont(ct, NULL);
    text("graphics font", CGFontCopyPostScriptName(back));
    CTFontRef bigger = CTFontCreateCopyWithAttributes(ct, 30, NULL, NULL);
    printf(" bigger %.1f same size %.1f", CTFontGetSize(bigger), CTFontGetSize(CTFontCreateCopyWithAttributes(ct, 0, NULL, NULL)));
    CTFontRef bold = CTFontCreateCopyWithSymbolicTraits(ct, 0, NULL, kCTFontBoldTrait, kCTFontBoldTrait);
    printf(" bold %d\n", bold != NULL);
    CTFontDescriptorRef descriptor = CTFontCopyFontDescriptor(ct);
    printf("descriptor type %d", CFGetTypeID(descriptor) == CTFontDescriptorGetTypeID());
    text("name", CTFontDescriptorCopyAttribute(descriptor, kCTFontNameAttribute));
    text("family", CTFontCopyAttribute(ct, kCTFontFamilyNameAttribute));
    text("style", CTFontCopyAttribute(ct, kCTFontStyleNameAttribute));
    double size = -1;
    CFNumberRef stored = CTFontDescriptorCopyAttribute(descriptor, kCTFontSizeAttribute);
    if (stored) CFNumberGetValue(stored, kCFNumberDoubleType, &size);
    CFDictionaryRef attributes = CTFontDescriptorCopyAttributes(descriptor);
    printf(" size %.1f attributes %d %d", size, attributes && CFDictionaryContainsKey(attributes, kCTFontNameAttribute), attributes && CFDictionaryContainsKey(attributes, kCTFontSizeAttribute));
    text("nothing", CTFontDescriptorCopyAttribute(descriptor, CFSTR("no such attribute")));
    printf("\n");
    return 0;
}
