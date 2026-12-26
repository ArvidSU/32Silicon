// sdk: 10.6
// Core Text fonts, descriptors, runs and typesetters, and Core Graphics fonts.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static double near0(double v) { return fabs(v) < 0.005 ? 0 : v; }

static void text(const char *label, CFStringRef s)
{
    char out[256] = "(null)";
    if (s) CFStringGetCString(s, out, sizeof(out), kCFStringEncodingUTF8);
    printf("%s %s\n", label, out);
}

static void name(const char *label, CTFontRef font)
{
    CFStringRef s = font ? CTFontCopyPostScriptName(font) : NULL;
    text(label, s);
    if (s) CFRelease(s);
}

static void count_points(void *info, const CGPathElement *e)
{
    ((int *)info)[e->type]++;
}

static void fonts(void)
{
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 20, NULL);
    name("name", font);
    CFStringRef full = CTFontCopyFullName(font), family = CTFontCopyFamilyName(font);
    text("full name", full);
    text("family", family);
    CFRelease(full);
    CFRelease(family);
    printf("size %g glyphs enough %d leading %d ascent %d descent %d units %d\n", CTFontGetSize(font), CTFontGetGlyphCount(font) > 500, CTFontGetLeading(font) >= 0,
           CTFontGetAscent(font) > 14 && CTFontGetAscent(font) < 20, CTFontGetDescent(font) > 3 && CTFontGetDescent(font) < 7, (int)CTFontGetUnitsPerEm(font));
    CTFontRef bold = CTFontCreateCopyWithSymbolicTraits(font, 0, NULL, kCTFontBoldTrait, kCTFontBoldTrait),
              italic = CTFontCreateCopyWithSymbolicTraits(font, 30, NULL, kCTFontItalicTrait, kCTFontItalicTrait),
              fixed = CTFontCreateCopyWithSymbolicTraits(font, 0, NULL, kCTFontMonoSpaceTrait, kCTFontMonoSpaceTrait);
    name("bold", bold);
    name("italic", italic);
    printf("fixed %d\n", fixed != NULL);
    printf("traits %x bold %x italic %x size %g %g\n", (unsigned)(CTFontGetSymbolicTraits(font) & 0xfff), (unsigned)(CTFontGetSymbolicTraits(bold) & 0xfff),
           (unsigned)(CTFontGetSymbolicTraits(italic) & 0xfff), CTFontGetSize(bold), CTFontGetSize(italic));
    CTFontRef plain = CTFontCreateCopyWithSymbolicTraits(bold, 0, NULL, 0, kCTFontBoldTrait);
    name("plain again", plain);
    if (plain) CFRelease(plain);
    if (bold) CFRelease(bold);
    if (italic) CFRelease(italic);
    if (fixed) CFRelease(fixed);

    CGFloat eighteen = 18;
    CFNumberRef size = CFNumberCreate(NULL, kCFNumberCGFloatType, &eighteen);
    const void *keys[] = {kCTFontNameAttribute, kCTFontSizeAttribute}, *values[] = {CFSTR("Times-Roman"), size};
    CFDictionaryRef wanted = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef described = CTFontDescriptorCreateWithAttributes(wanted);
    CTFontRef times = CTFontCreateWithFontDescriptor(described, 0, NULL), larger = CTFontCreateWithFontDescriptor(described, 40, NULL);
    name("described", times);
    printf("size %g given size %g\n", CTFontGetSize(times), CTFontGetSize(larger));
    CFRelease(larger);
    CTFontDescriptorRef back = CTFontCopyFontDescriptor(times);
    CFStringRef said = CTFontDescriptorCopyAttribute(back, kCTFontNameAttribute);
    CFNumberRef said_size = CTFontDescriptorCopyAttribute(back, kCTFontSizeAttribute);
    double points = 0;
    if (said_size) CFNumberGetValue(said_size, kCFNumberDoubleType, &points);
    text("descriptor of the font", said);
    printf("descriptor size %g\n", points);
    if (said) CFRelease(said);
    if (said_size) CFRelease(said_size);
    CFRelease(back);

    CGFloat nine = 9;
    CFNumberRef small = CFNumberCreate(NULL, kCFNumberCGFloatType, &nine);
    const void *only_size[] = {kCTFontSizeAttribute}, *nine_value[] = {small};
    CFDictionaryRef change = CFDictionaryCreate(NULL, only_size, nine_value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef changed = CTFontDescriptorCreateCopyWithAttributes(described, change);
    CTFontRef tiny = CTFontCreateWithFontDescriptor(changed, 0, NULL);
    name("changed descriptor", tiny);
    printf("size %g\n", CTFontGetSize(tiny));
    CTFontRef other = CTFontCreateCopyWithAttributes(font, 0, NULL, changed);
    name("copy with attributes", other);
    printf("size %g\n", CTFontGetSize(other));
    CTFontRef grown = CTFontCreateCopyWithAttributes(font, 33, NULL, NULL);
    name("copy in a size", grown);
    printf("size %g\n", CTFontGetSize(grown));
    int one = 1, zero = 0;
    CFNumberRef type = CFNumberCreate(NULL, kCFNumberIntType, &one), selector = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CTFontDescriptorRef feature = CTFontDescriptorCreateCopyWithFeature(described, type, selector);
    CFArrayRef settings = CTFontDescriptorCopyAttribute(feature, kCTFontFeatureSettingsAttribute);
    printf("feature %d settings %d\n", feature != NULL, settings ? (int)CFArrayGetCount(settings) : 0);
    if (settings) CFRelease(settings);
    CFRelease(feature);
    CFRelease(type);
    CFRelease(selector);
    CFRelease(grown);
    CFRelease(other);
    CFRelease(tiny);
    CFRelease(changed);
    CFRelease(change);
    CFRelease(small);
    CFRelease(described);
    CFRelease(wanted);
    CFRelease(size);

    CTFontRef system = CTFontCreateUIFontForLanguage(kCTFontSystemFontType, 0, NULL), fixed_ui = CTFontCreateUIFontForLanguage(kCTFontUserFixedPitchFontType, 14, NULL);
    printf("system %d size %g fixed %d size %g fixed pitch %d\n", system != NULL, CTFontGetSize(system), fixed_ui != NULL, CTFontGetSize(fixed_ui),
           (CTFontGetSymbolicTraits(fixed_ui) & kCTFontMonoSpaceTrait) != 0);
    CFRelease(system);
    CFRelease(fixed_ui);

    UniChar letters[3] = {'H', 'o', '.'};
    CGGlyph glyphs[3] = {0, 0, 0};
    printf("glyphs %d", CTFontGetGlyphsForCharacters(font, letters, glyphs, 3));
    printf(" different %d\n", glyphs[0] && glyphs[1] && glyphs[0] != glyphs[1]);
    CGPathRef h = CTFontCreatePathForGlyph(font, glyphs[0], NULL), o = CTFontCreatePathForGlyph(font, glyphs[1], NULL);
    int parts[5] = {0, 0, 0, 0, 0};
    CGPathApply(h, parts, count_points);
    CGRect box = CGPathGetBoundingBox(h);
    printf("H moves %d lines %d curves %d tall %d wide %d\n", parts[0], parts[1], parts[2] + parts[3], box.size.height > 13 && box.size.height < 16, box.size.width > 10 && box.size.width < 14);
    memset(parts, 0, sizeof(parts));
    CGPathApply(o, parts, count_points);
    printf("o moves %d curved %d\n", parts[0], parts[2] + parts[3] > 8);
    CGAffineTransform twice = CGAffineTransformMakeScale(2, 2);
    CGPathRef big = CTFontCreatePathForGlyph(font, glyphs[0], &twice);
    printf("doubled %d\n", fabs(CGPathGetBoundingBox(big).size.height - 2 * box.size.height) < 0.01);
    CGPathRelease(big);
    CGPathRelease(h);
    CGPathRelease(o);
    CGSize moves[3];
    memset(moves, 0x7f, sizeof(moves));
    CTFontGetVerticalTranslationsForGlyphs(font, glyphs, moves, 3);
    printf("vertical %d %d %d down %d\n", moves[0].width < -5 && moves[0].width > -9, moves[1].width < -4 && moves[1].width > -7, moves[2].width < -1 && moves[2].width > -5,
           moves[0].height < -10 && moves[0].height > -22);
    CGSize steps[3];
    double all = CTFontGetAdvancesForGlyphs(font, kCTFontHorizontalOrientation, glyphs, steps, 3);
    printf("advances add up %d H %.2f o %.2f\n", fabs(all - steps[0].width - steps[1].width - steps[2].width) < 0.01, steps[0].width, steps[1].width);
    CFRelease(times);
    CFRelease(font);
    printf("version %d\n", CTGetCoreTextVersion() >= kCTVersionNumber10_5);
}

static void lines(void)
{
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 20, NULL), bold = CTFontCreateWithName(CFSTR("Helvetica-Bold"), 20, NULL);
    CFMutableAttributedStringRef s = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(s, CFRangeMake(0, 0), CFSTR("one two three"));
    CFAttributedStringSetAttribute(s, CFRangeMake(0, 13), kCTFontAttributeName, font);
    CFAttributedStringSetAttribute(s, CFRangeMake(4, 3), kCTFontAttributeName, bold);
    CTLineRef line = CTLineCreateWithAttributedString(s);
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    printf("runs %d glyphs %d\n", (int)CFArrayGetCount(runs), (int)CTLineGetGlyphCount(line));
    for (CFIndex k = 0; k < CFArrayGetCount(runs); ++k) {
        CTRunRef run = CFArrayGetValueAtIndex(runs, k);
        CFRange range = CTRunGetStringRange(run);
        CFDictionaryRef look = CTRunGetAttributes(run);
        CGFloat ascent, descent, leading;
        double width = CTRunGetTypographicBounds(run, CFRangeMake(0, 0), &ascent, &descent, &leading);
        CGPoint first = {-1, -1};
        CTRunGetPositions(run, CFRangeMake(0, 1), &first);
        CFIndex index = -1;
        CTRunGetStringIndices(run, CFRangeMake(0, 1), &index);
        printf("run %d at %d length %d count %d width %d first %d index %d bold %d\n", (int)k, (int)range.location, (int)range.length, (int)CTRunGetGlyphCount(run), width > 30 && width < 60,
               first.x >= 0 && first.x < 90, (int)index, look && CFEqual(CFDictionaryGetValue(look, kCTFontAttributeName), bold));
    }
    CFRelease(line);

    int level = 1;
    CFNumberRef forced = CFNumberCreate(NULL, kCFNumberIntType, &level);
    const void *keys[] = {kCTTypesetterOptionForcedEmbeddingLevel}, *values[] = {forced};
    CFDictionaryRef options = CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTTypesetterRef setter = CTTypesetterCreateWithAttributedString(s), backwards = CTTypesetterCreateWithAttributedStringAndOptions(s, options);
    printf("break %d cluster %d everything %d\n", (int)CTTypesetterSuggestLineBreak(setter, 0, 90), (int)CTTypesetterSuggestClusterBreak(setter, 0, 90) >= 8,
           (int)CTTypesetterSuggestLineBreak(setter, 0, 1000));
    line = CTTypesetterCreateLine(setter, CFRangeMake(4, 4));
    CFRange part = CTLineGetStringRange(line);
    printf("line at %d length %d\n", (int)part.location, (int)part.length);
    CFRelease(line);
    line = CTTypesetterCreateLine(backwards, CFRangeMake(0, 0));
    runs = CTLineGetGlyphRuns(line);
    printf("right to left %d\n", (CTRunGetStatus(CFArrayGetValueAtIndex(runs, 0)) & kCTRunStatusRightToLeft) != 0);
    CFRelease(line);
    CFRelease(setter);
    CFRelease(backwards);
    CFRelease(options);
    CFRelease(forced);
    CFRelease(s);
    CFRelease(font);
    CFRelease(bold);
}

static void cg_fonts(void)
{
    CGFontRef font = CGFontCreateWithFontName(CFSTR("Courier"));
    CFStringRef s = CGFontCopyPostScriptName(font);
    text("cg name", s);
    CFRelease(s);
    printf("units %d ascent %d descent %d leading %d x height %d glyphs %d\n", (int)CGFontGetUnitsPerEm(font), CGFontGetAscent(font) > 1400 && CGFontGetAscent(font) < 1700,
           CGFontGetDescent(font) < -350 && CGFontGetDescent(font) > -600, CGFontGetLeading(font), CGFontGetXHeight(font) > 700 && CGFontGetXHeight(font) < 1000,
           CGFontGetNumberOfGlyphs(font) > 400);
    CFDataRef head = CGFontCopyTableForTag(font, 'head'), nothing = CGFontCopyTableForTag(font, 'zzzz');
    const UInt8 *p = head ? CFDataGetBytePtr(head) : NULL;
    printf("head %d bytes magic %d units %d missing table %d\n", head ? (int)CFDataGetLength(head) : 0, p && p[12] == 0x5f && p[13] == 0x0f && p[14] == 0x3c && p[15] == 0xf5,
           p ? p[18] << 8 | p[19] : 0, nothing != NULL);
    if (head) CFRelease(head);
    if (nothing) CFRelease(nothing);

    ATSFontRef ats = ATSFontFindFromPostScriptName(CFSTR("Courier"), kATSOptionFlagsDefault);
    CGFontRef same = CGFontCreateWithPlatformFont(&ats);
    s = same ? CGFontCopyPostScriptName(same) : NULL;
    text("from an ATS font", s);
    if (s) CFRelease(s);
    CGFontRelease(same);
    printf("no such ATS font %u\n", (unsigned)ATSFontFindFromPostScriptName(CFSTR("NoSuchFont-ZZZ"), kATSOptionFlagsDefault));

    unsigned char pixels[60 * 30 * 4];
    memset(pixels, 0, sizeof(pixels));
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(pixels, 60, 30, 8, 240, rgb, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(rgb);
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextSetFont(c, font);
    CGContextSetFontSize(c, 20);
    CGGlyph two[2] = {CGFontGetGlyphWithGlyphName(font, CFSTR("M")), CGFontGetGlyphWithGlyphName(font, CFSTR("i"))};
    CGContextShowGlyphsAtPoint(c, 5, 10, two, 2);
    CGPoint at = CGContextGetTextPosition(c);
    printf("after glyphs %.2f %.2f\n", near0(at.x), near0(at.y));
    CGSize steps[2] = {{7, 1}, {8, 2}};
    CGContextSetTextPosition(c, 1, 2);
    CGContextShowGlyphsWithAdvances(c, two, steps, 2);
    at = CGContextGetTextPosition(c);
    printf("after advances %.2f %.2f\n", near0(at.x), near0(at.y));
    CGContextSelectFont(c, "Courier", 10, kCGEncodingMacRoman);
    CGContextSetCharacterSpacing(c, 3);
    CGContextShowTextAtPoint(c, 0, 0, "abc", 3);
    at = CGContextGetTextPosition(c);
    printf("after text %.2f %.2f\n", near0(at.x), near0(at.y));
    CGContextSetTextDrawingMode(c, kCGTextInvisible);
    CGContextSetCharacterSpacing(c, 0);
    CGContextShowTextAtPoint(c, 10, 5, "abcd", 4);
    at = CGContextGetTextPosition(c);
    printf("after invisible text %.2f %.2f\n", near0(at.x), near0(at.y));
    int dark = 0;
    for (int k = 0; k < 60 * 30; ++k) dark += pixels[4 * k + 3] > 100;
    printf("drawn %d\n", dark > 50 && dark < 400);
    CGContextRelease(c);
    CGFontRelease(font);
}

static void quickdraw_font(const char *label, const unsigned char *name, int family, int style, double size)
{
    CTFontRef font = CTFontCreateWithQuickdrawInstance(name, (SInt16)family, (UInt8)style, size);
    CFStringRef made = font ? CTFontCopyPostScriptName(font) : NULL;
    char text[100] = "none";
    if (made) CFStringGetCString(made, text, sizeof(text), kCFStringEncodingUTF8);
    printf("%s: %s %.0f\n", label, text, font ? CTFontGetSize(font) : 0);
    if (made) CFRelease(made);
    if (font) CFRelease(font);
}

static void quickdraw_fonts(void)
{
    static const unsigned char helvetica[] = "\011Helvetica", times[] = "\005Times", unknown[] = "\011NoSuchOne", empty[] = "";
    quickdraw_font("quickdraw name", helvetica, 0, 0, 14);
    quickdraw_font("quickdraw bold", helvetica, 0, bold, 14);
    quickdraw_font("quickdraw bold italic", helvetica, 0, bold | italic, 14);
    quickdraw_font("quickdraw underline", helvetica, 0, underline, 14);
    quickdraw_font("quickdraw number", NULL, kFontIDTimes, bold, 12);
    quickdraw_font("quickdraw name before number", times, kFontIDHelvetica, 0, 12);
    quickdraw_font("quickdraw empty name", empty, kFontIDHelvetica, 0, 12);
    quickdraw_font("quickdraw no size", times, 0, 0, 0);
    quickdraw_font("quickdraw unknown name", unknown, kFontIDHelvetica, 0, 12);
    quickdraw_font("quickdraw unknown number", NULL, 12345, 0, 12);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    fonts();
    lines();
    cg_fonts();
    quickdraw_fonts();
    return 0;
}
