// sdk: 10.6
// The ATS and ATSUI leftovers of docs/specs/long-tail.md, Phase 4, on the ATSUI model of
// docs/specs/text-drawing.md. Expected results come from the 10.6 ATSUnicode*.h, ATSFont.h,
// ATSTypes.h and ATSLayoutTypes.h comments and the ATSUI Reference (2004 legacy and 2009):
// ATSUIdle "does nothing"; global fallbacks are "global to the process", and
// ATSUGetFontFallbacks reports the actual count even when it is larger than the array;
// ATSUMeasureText gives the same four typographic bounds as ATSUGetUnjustifiedBounds and
// ignores line controls; ATSUCreateTextLayoutWithTextHandle and ATSUSetTextHandleLocation
// are the handle forms of the pointer calls; ATSUCalculateBaselineDeltas measures from the
// given baseline, positive above it; ATSUGetTextHighlight gives the region ATSUHighlightText
// would highlight; tracking indexes are 0-based and below ATSUCountFontTracking's count;
// ATSUCopyToHandle and ATSUPasteFromHandle copy a style's attributes; ATSUDrawGlyphInfo
// draws each glyph at the location plus its idealX and deltaY; ATSFontGetFileSpecification
// is the FSSpec form of ATSFontGetFileReference; the UPP rule. The baseline values, the
// highlight's vertical extent and the handle format are the specification's decisions.
// Runs headless; drawing goes into bitmaps.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH = 120, HEIGHT = 40 };

static int count_red(const unsigned char *p, int from, int to)
{
    int n = 0;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = from; x < to; ++x) {
            const unsigned char *px = p + 4 * (y * WIDTH + x);
            if (px[0] > 180 && px[1] < 120 && px[2] < 120) ++n;
        }
    return n;
}

static int filter_calls;
static OSStatus family_filter(FMFontFamily family, void *refcon)
{
    ++filter_calls;
    return noErr;
}

static OSStatus override_calls;
static OSStatus override(ATSULayoutOperationSelector op, ATSULineRef line, URefCon refcon, void *param,
                         ATSULayoutOperationCallbackStatus *status)
{
    ++override_calls;
    return noErr;
}

static double fx(Fixed f) { return f / 65536.0; }

int main(void)
{
    FMFontFamilyCallbackFilterUPP filter = (NewFMFontFamilyCallbackFilterUPP)(family_filter);
    OSStatus err = (InvokeFMFontFamilyCallbackFilterUPP)(1, NULL, filter);
    printf("filter upp same %d invoke %d calls %d\n", filter == family_filter, (int)err, filter_calls);
    (DisposeFMFontFamilyCallbackFilterUPP)(filter);
    ATSUDirectLayoutOperationOverrideUPP direct = (NewATSUDirectLayoutOperationOverrideUPP)(override);
    printf("override upp same %d invoke %d calls %d\n", direct == override,
           (int)(InvokeATSUDirectLayoutOperationOverrideUPP)(0, NULL, 0, NULL, NULL, direct), (int)override_calls);

    short geneva = 0;
    GetFNum((ConstStr255Param) "\006Geneva", &geneva);
    FMFont font = 0;
    FMGetFontFromFontFamilyInstance(geneva, 0, &font, NULL);
    ATSUStyle style = NULL;
    ATSUCreateStyle(&style);
    Fixed size = 24 << 16;
    RGBColor red = {0xFFFF, 0, 0};
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag, kATSUColorTag};
    ByteCount sizes[] = {sizeof(font), sizeof(size), sizeof(red)};
    ATSUAttributeValuePtr values[] = {&font, &size, &red};
    printf("style %d\n", (int)ATSUSetAttributes(style, 3, tags, sizes, values));

    ATSUFontID ids[3] = {font, font, 0};
    ATSUFontFallbackMethod method = 99;
    ItemCount actual = 99;
    err = ATSUGetFontFallbacks(3, ids + 2, &method, &actual);
    printf("default fallbacks %d method %u count %u\n", (int)err, (unsigned)method, (unsigned)actual);
    printf("set fallbacks %d bad method %d\n", (int)ATSUSetFontFallbacks(2, ids, kATSUSequentialFallbacksPreferred),
           (int)ATSUSetFontFallbacks(1, ids, 9));
    ATSUFontID out = 0;
    err = ATSUGetFontFallbacks(1, &out, &method, &actual);
    printf("get fallbacks %d first %d method %u count %u\n", (int)err, out == font, (unsigned)method, (unsigned)actual);
    ATSUSetFontFallbacks(0, NULL, kATSUDefaultFontFallbacks);

    static UniChar hi[] = {'H', 'i'};
    static UniChar hello[] = {'H', 'e', 'l', 'l', 'o'};
    UniCharCount run = kATSUToTextEnd;
    ATSUTextLayout pointer_layout = NULL;
    ATSUCreateTextLayoutWithTextPtr(hi, 0, 2, 2, 1, &run, &style, &pointer_layout);
    Handle text = NewHandle(sizeof(hi));
    memcpy(*text, hi, sizeof(hi));
    ATSUTextLayout layout = NULL;
    err = ATSUCreateTextLayoutWithTextHandle((UniCharArrayHandle)text, 0, 2, 2, 1, &run, &style, &layout);
    printf("handle layout %d idle %d\n", (int)err, (int)ATSUIdle(layout));
    ATSUTextMeasurement b1 = 0, a1 = 0, up1 = 0, down1 = 0, b2 = 0, a2 = 0, up2 = 0, down2 = 0;
    ATSUGetUnjustifiedBounds(pointer_layout, 0, 2, &b1, &a1, &up1, &down1);
    err = ATSUGetUnjustifiedBounds(layout, 0, 2, &b2, &a2, &up2, &down2);
    printf("handle bounds %d same as pointer %d width %d\n", (int)err, b1 == b2 && a1 == a2 && up1 == up2 && down1 == down2,
           a2 - b2 > (8 << 16));
    Handle longer = NewHandle(sizeof(hello));
    memcpy(*longer, hello, sizeof(hello));
    err = ATSUSetTextHandleLocation(layout, (UniCharArrayHandle)longer, 0, 5, 5);
    ATSUTextMeasurement b3 = 0, a3 = 0, up3 = 0, down3 = 0;
    ATSUGetUnjustifiedBounds(layout, 0, 5, &b3, &a3, &up3, &down3);
    printf("handle location %d wider %d\n", (int)err, a3 - b3 > a2 - b2);

    ATSUTextMeasurement m_before = 1, m_after = 1, m_up = 1, m_down = 1;
    err = ATSUMeasureText(pointer_layout, 0, 2, &m_before, &m_after, &m_up, &m_down);
    printf("measure %d same as unjustified bounds %d\n", (int)err,
           m_before == b1 && m_after == a1 && m_up == up1 && m_down == down1);
    ATSUAttributeTag width_tag = kATSULineWidthTag;
    ATSUTextMeasurement narrow = 2 << 16;
    ByteCount width_size = sizeof(narrow);
    ATSUAttributeValuePtr width_value = &narrow;
    ATSUSetLayoutControls(pointer_layout, 1, &width_tag, &width_size, &width_value);
    ATSUMeasureText(pointer_layout, 0, 2, &m_before, &m_after, &m_up, &m_down);
    printf("measure ignores line controls %d\n", m_after - m_before == a1 - b1);

    BslnBaselineRecord deltas;
    memset(deltas, 0x55, sizeof(deltas));
    err = ATSUCalculateBaselineDeltas(style, kBSLNRomanBaseline, deltas);
    printf("baselines from roman %d roman %d centre above %d low below %d hanging above centre %d unused %d\n", (int)err,
           deltas[kBSLNRomanBaseline] == 0, deltas[kBSLNIdeographicCenterBaseline] > 0, deltas[kBSLNIdeographicLowBaseline] < 0,
           deltas[kBSLNHangingBaseline] > deltas[kBSLNIdeographicCenterBaseline], deltas[20] == 0);
    Fixed low = deltas[kBSLNIdeographicLowBaseline];
    BslnBaselineRecord from_low;
    err = ATSUCalculateBaselineDeltas(style, kBSLNIdeographicLowBaseline, from_low);
    printf("baselines from low %d low %d roman %d\n", (int)err, from_low[kBSLNIdeographicLowBaseline] == 0,
           from_low[kBSLNRomanBaseline] == -low);
    BslnBaselineRecord standard;
    ATSUCalculateBaselineDeltas(style, kBSLNNoBaselineOverride, standard);
    printf("no override is roman %d\n", !memcmp(standard, deltas, sizeof(deltas)));

    RgnHandle region = NewRgn();
    err = ATSUGetTextHighlight(layout, 10 << 16, 30 << 16, 0, 5, region);
    Rect box = {0, 0, 0, 0};
    GetRegionBounds(region, &box);
    printf("highlight %d left %d right %d top %d bottom %d\n", (int)err, box.left == 10 + (int)floor(fx(b3)),
           abs(box.right - (10 + (int)ceil(fx(a3)))) <= 1, box.top == 30 - (int)ceil(fx(up3)), box.bottom == 30 + (int)ceil(fx(down3)));
    err = ATSUGetTextHighlight(layout, 10 << 16, 30 << 16, 0, 0, region);
    printf("empty highlight %d empty %d\n", (int)err, EmptyRgn(region));
    DisposeRgn(region);

    ItemCount tracks = 99;
    err = ATSUCountFontTracking(font, kATSUStronglyHorizontal, &tracks);
    Fixed track = 0;
    FontNameCode code = 0;
    printf("tracking %d count known %d past the end %d bad font %d\n", (int)err, tracks != 99,
           (int)ATSUGetIndFontTracking(font, kATSUStronglyHorizontal, tracks, &track, &code),
           (int)ATSUCountFontTracking(0x7FFFFFF0, kATSUStronglyHorizontal, &tracks));

    Handle flat = NewHandle(0);
    err = ATSUCopyToHandle(style, flat);
    ATSUStyle pasted = NULL;
    ATSUCreateStyle(&pasted);
    OSStatus err2 = ATSUPasteFromHandle(pasted, flat);
    Fixed pasted_size = 0;
    ByteCount got = 0;
    ATSUGetAttribute(pasted, kATSUSizeTag, sizeof(pasted_size), &pasted_size, &got);
    FMFont pasted_font = 0;
    ATSUGetAttribute(pasted, kATSUFontTag, sizeof(pasted_font), &pasted_font, &got);
    printf("copy to handle %d size %d paste %d same size %d same font %d\n", (int)err, GetHandleSize(flat) > 0, (int)err2,
           pasted_size == size, pasted_font == font);
    Handle junk = NewHandle(4);
    memcpy(*junk, "junk", 4);
    printf("paste junk %d\n", (int)ATSUPasteFromHandle(pasted, junk));

    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(NULL, WIDTH, HEIGHT, 8, WIDTH * 4, rgb, kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(context, 1, 1, 1, 1);
    CGContextFillRect(context, CGRectMake(0, 0, WIDTH, HEIGHT));
    ATSUAttributeTag context_tag = kATSUCGContextTag;
    ByteCount context_size = sizeof(context);
    ATSUAttributeValuePtr context_value = &context;
    ATSUSetLayoutControls(layout, 1, &context_tag, &context_size, &context_value);
    CGFontRef cgfont = CGFontCreateWithFontName(CFSTR("Geneva"));
    CGGlyph glyph = cgfont ? CGFontGetGlyphWithGlyphName(cgfont, CFSTR("H")) : 0;
    ATSUGlyphInfoArray array;
    memset(&array, 0, sizeof(array));
    array.layout = layout;
    array.numGlyphs = 1;
    array.glyphs[0].glyphID = glyph;
    array.glyphs[0].style = style;
    Float32Point where = {10, 10};
    err = ATSUDrawGlyphInfo(&array, where);
    const unsigned char *pixels = CGBitmapContextGetData(context);
    printf("draw glyph info %d glyph %d red left %d red right %d\n", (int)err, glyph != 0, count_red(pixels, 0, 50) > 20,
           count_red(pixels, 60, WIDTH));
    array.numGlyphs = 0;
    printf("no glyphs %d\n", (int)ATSUDrawGlyphInfo(&array, where));
    array.layout = NULL;
    array.numGlyphs = 1;
    printf("no layout %d\n", (int)ATSUDrawGlyphInfo(&array, where));

    ATSFontRef ats = FMGetATSFontRefFromFont(font);
    ATSFSSpec spec;
    memset(&spec, 0, sizeof(spec));
    err = ATSFontGetFileSpecification(ats, &spec);
    FSRef from_spec, from_ref;
    OSStatus same_file = err == noErr ? FSpMakeFSRef(&spec, &from_spec) : err;
    OSStatus by_ref = ATSFontGetFileReference(ats, &from_ref);
    printf("font file spec %d named %d makes a ref %d same file %d\n", (int)err, spec.name[0] > 0, (int)same_file,
           same_file == noErr && by_ref == noErr && FSCompareFSRefs(&from_spec, &from_ref) == noErr);
    ATSFontContainerRef container = 0;
    printf("activate a missing file %d container %d\n",
           (int)ATSFontActivateFromFileSpecification(&(FSSpec){-100, 2, "\020no-such-font.ttf"}, kATSFontContextLocal,
                                                     kATSFontFormatUnspecified, NULL, kATSOptionFlagsDefault, &container),
           container == 0);
    return 0;
}
