// sdk: 10.6
// Text measured by ATSUI and by QuickDraw in a font made in memory whose widths and heights are known: bounds, carets, line
// breaks, justification, kerning, tabs, and QuickDraw's widths, font information and drawn pixels at several sizes and styles.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include "small_font.h"

static double real(Fixed v) { return v / 65536.0; }
static ATSUFontID font;

static CGContextRef context;
static ATSUTextLayout layout_of(const char *text, int size, ATSUStyle *made)
{
    static UniChar chars[8][100];
    static int turn;
    UniChar *c = chars[turn++ & 7];
    UniCharCount n = strlen(text);
    for (UniCharCount k = 0; k < n; ++k) c[k] = text[k];
    ATSUStyle style;
    ATSUCreateStyle(&style);
    Fixed fixed = size << 16;
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag};
    ByteCount sizes[] = {sizeof(font), sizeof(fixed)};
    ATSUAttributeValuePtr values[] = {&font, &fixed};
    ATSUSetAttributes(style, 2, tags, sizes, values);
    ATSUTextLayout layout;
    ATSUCreateTextLayoutWithTextPtr(c, 0, n, n, 1, &n, &style, &layout);
    if (made) *made = style;
    ATSUAttributeTag tag = kATSUCGContextTag;
    ByteCount bytes = sizeof(context);
    ATSUAttributeValuePtr value = &context;
    if (context) ATSUSetLayoutControls(layout, 1, &tag, &bytes, &value);
    return layout;
}
static void bounds(const char *label, ATSUTextLayout l)
{
    ATSUTextMeasurement before = 0, after = 0, ascent = 0, descent = 0;
    OSStatus err = ATSUGetUnjustifiedBounds(l, 0, kATSUToTextEnd, &before, &after, &ascent, &descent);
    printf("%s: %d %.2f..%.2f up %.3f down %.3f", label, (int)err, real(before), real(after), real(ascent), real(descent));
    Rect r;
    err = ATSUMeasureTextImage(l, 0, kATSUToTextEnd, 0, 0, &r);
    printf(" image %d %d,%d..%d,%d", (int)err, r.left, r.top, r.right, r.bottom);
    ATSTrapezoid t[4];
    ItemCount n = 0;
    err = ATSUGetGlyphBounds(l, 0, 0, 0, kATSUToTextEnd, kATSUseFractionalOrigins, 4, t, &n);
    printf(" glyphs %d %d", (int)err, (int)n);
    if (!err && n) printf(" %.2f %.2f %.2f %.2f", real(t[0].upperLeft.x), real(t[0].upperLeft.y), real(t[0].lowerRight.x), real(t[0].lowerRight.y));
    err = ATSUGetGlyphBounds(l, 0, 0, 0, kATSUToTextEnd, kATSUseDeviceOrigins, 4, t, &n);
    if (!context && !err && n) printf(" device %.3f %.3f %.3f %.3f", real(t[0].upperLeft.x), real(t[0].upperLeft.y), real(t[0].lowerRight.x), real(t[0].lowerRight.y));
    printf("\n");
}
static int justified;
static void carets(ATSUTextLayout l, int n)
{
    printf("  carets%s", justified ? " of a justified line" : "");
    for (int k = 0; k <= n; ++k) {
        ATSUCaret a, b;
        Boolean split = 9;
        OSStatus err = ATSUOffsetToPosition(l, k, true, &a, &b, &split);
        if (err) printf(" %d", (int)err);
        else printf(" %.2f", real(a.fX));
    }
    printf("\n");
}
static void set_control(ATSUTextLayout l, ATSUAttributeTag tag, ByteCount size, const void *value)
{
    ATSUSetLayoutControls(l, 1, &tag, &size, (ATSUAttributeValuePtr *)&value);
}
static void pixels(GWorldPtr world, int w, int h)
{
    PixMapHandle pm = GetGWorldPixMap(world);
    LockPixels(pm);
    for (int y = 0; y < h; ++y) {
        const UInt8 *row = (const UInt8 *)GetPixBaseAddr(pm) + y * (GetPixRowBytes(pm) & 0x3fff);
        int any = 0;
        for (int x = 0; x < w; ++x) any |= row[4 * x + 1] != 255;
        if (!any) continue;
        printf("%3d ", y);
        for (int x = 0; x < w; ++x) putchar(row[4 * x + 1] < 86 ? '#' : row[4 * x + 1] < 170 ? '+' : row[4 * x + 1] < 255 ? '-' : '.');
        printf("\n");
    }
}

static void drawn_row(const char *label, ATSUTextLayout l, int width)
{
    CGContextClearRect(context, CGRectMake(0, 0, 200, 100));
    OSStatus err = ATSUDrawText(l, 0, kATSUToTextEnd, 4 << 16, 40 << 16);
    const UInt8 *row = (const UInt8 *)CGBitmapContextGetData(context) + (100 - 43) * 800;
    printf("%s %d: ", label, (int)err);
    for (int x = 0; x < width; ++x) putchar(row[4 * x] >= 250 ? '#' : '.');
    printf("\n");
}

int main(void)
{
    CFDataRef file = small_font("Small Boxes");
    ATSFontContainerRef container = 0;
    OSStatus err = ATSFontActivateFromMemory((LogicalAddress)CFDataGetBytePtr(file), CFDataGetLength(file), kATSFontContextLocal, kATSFontFormatUnspecified, NULL, kATSOptionFlagsDefault, &container);
    ATSFontRef ref = 0;
    ItemCount found = 0;
    ATSFontFindFromContainer(container, kATSOptionFlagsDefault, 1, &ref, &found);
    font = FMGetFontFromATSFontRef(ref);
    printf("active %d fonts %d id %d\n", (int)err, (int)found, font != 0);
    ATSFontMetrics m;
    memset(&m, 0, sizeof(m));
    err = ATSFontGetHorizontalMetrics(ref, kATSOptionFlagsDefault, &m);
    printf("metrics %d up %.3f down %.3f gap %.3f widest %.3f caps %.3f x %.3f\n", (int)err, m.ascent, m.descent, m.leading, m.maxAdvanceWidth, m.capHeight, m.xHeight);

    bounds("without a context", layout_of("ABC", 10, NULL));
    carets(layout_of("ab c", 24, NULL), 4);
    context = CGBitmapContextCreate(NULL, 200, 100, 8, 800, CGColorSpaceCreateDeviceRGB(), kCGImageAlphaPremultipliedFirst);
    bounds("ABC 10", layout_of("ABC", 10, NULL));
    bounds("ABC 24", layout_of("ABC", 24, NULL));
    bounds("ab c 24", layout_of("ab c", 24, NULL));
    bounds("AVA 50", layout_of("AVA", 50, NULL));
    bounds("spaces 24", layout_of("a  ", 24, NULL));
    carets(layout_of("ABC", 10, NULL), 3);
    carets(layout_of("AVA", 50, NULL), 3);
    carets(layout_of("ab c  ", 24, NULL), 6);

    drawn_row("drawn abcdef 20", layout_of("abcdef", 20, NULL), 50);
    const char *text = "one two three four five six";
    ATSUTextLayout l = layout_of(text, 20, NULL);
    printf("breaks at 100:");
    UniCharArrayOffset at = 0, next = 0;
    for (int k = 0; k < 10 && at < strlen(text); ++k) {
        err = ATSUBreakLine(l, at, 100 << 16, true, &next);
        printf(" %d/%d", (int)err, (int)next);
        if (next <= at) break;
        at = next;
    }
    ItemCount n = 0;
    ATSUGetSoftLineBreaks(l, 0, kATSUToTextEnd, 0, NULL, &n);
    printf(" soft %d;", (int)n);
    ATSUTextLayout narrow = layout_of("wonderful", 20, NULL);
    err = ATSUBreakLine(narrow, 0, 30 << 16, false, &next);
    printf(" inside a word %d %d;", (int)err, (int)next);
    ATSUTextLayout many = layout_of(text, 20, NULL);
    n = 0;
    err = ATSUBatchBreakLines(many, 0, kATSUToTextEnd, 60 << 16, &n);
    UniCharArrayOffset breaks[20];
    ItemCount got = 0;
    ATSUGetSoftLineBreaks(many, 0, kATSUToTextEnd, 20, breaks, &got);
    printf(" batch %d %d:", (int)err, (int)n);
    for (ItemCount k = 0; k < got && k < 20; ++k) printf(" %d", (int)breaks[k]);
    printf("\n");

    ATSUTextMeasurement width = 200 << 16;
    static const struct { const char *name; Fract flush, justify; } ways[] = {{"left", kATSUStartAlignment, 0}, {"center", kATSUCenterAlignment, 0}, {"right", kATSUEndAlignment, 0}, {"full", kATSUStartAlignment, kATSUFullJustification}, {"half", kATSUStartAlignment, 0x20000000}};
    for (int k = 0; k < 5; ++k) {
        ATSUTextLayout j = layout_of("ab cd ef", 20, NULL);
        set_control(j, kATSULineWidthTag, sizeof(width), &width);
        set_control(j, kATSULineFlushFactorTag, sizeof(Fract), &ways[k].flush);
        set_control(j, kATSULineJustificationFactorTag, sizeof(Fract), &ways[k].justify);
        bounds(ways[k].name, j);
        justified = ways[k].justify != 0;
        carets(j, 8);
    }
    justified = 0;
    ATSUTextLayout tabbed = layout_of("a\tb\tc", 20, NULL);
    ATSUTab tabs[2] = {{70 << 16, kATSULeftTab}, {150 << 16, kATSURightTab}};
    err = ATSUSetTabArray(tabbed, tabs, 2);
    printf("tabs %d\n", (int)err);
    carets(tabbed, 5);
    ATSUStyle style = NULL;
    ATSUTextLayout spaced = layout_of("AVA", 50, &style);
    Fixed gap = 1 << 15;
    ATSUAttributeTag tag = kATSUTrackingTag;
    ByteCount size = sizeof(gap);
    ATSUAttributeValuePtr value = &gap;
    printf("tracking %d\n", (int)ATSUSetAttributes(style, 1, &tag, &size, &value));
    carets(spaced, 3);
    gap = 0;
    ATSUSetAttributes(style, 1, &tag, &size, &value);
    tag = kATSUKerningInhibitFactorTag;
    Fract all = fract1;
    size = sizeof(all), value = &all;
    printf("no kerning %d\n", (int)ATSUSetAttributes(style, 1, &tag, &size, &value));
    carets(spaced, 3);
    tag = kATSUBeforeWithStreamShiftTag, gap = 3 << 16, size = sizeof(gap), value = &gap;
    printf("before shift %d\n", (int)ATSUSetAttributes(style, 1, &tag, &size, &value));
    carets(spaced, 3);

    tag = kATSUAfterWithStreamShiftTag;
    printf("after shift %d\n", (int)ATSUSetAttributes(style, 1, &tag, &size, &value));
    carets(spaced, 3);
    tag = kATSUCrossStreamShiftTag, gap = 7 << 16;
    printf("cross shift %d\n", (int)ATSUSetAttributes(style, 1, &tag, &size, &value));
    bounds("raised", spaced);
    short number = 0;
    GetFNum((ConstStr255Param)"\013Small Boxes", &number);
    Str255 name = "";
    GetFontName(number, name);
    printf("by name %d", number != 0);
    GetFNum((ConstStr255Param)"\023Small Boxes Regular", &number);
    printf(" full %d", number != 0);
    GetFNum((ConstStr255Param)"\012SmallBoxes", &number);
    printf(" plain %d;", number != 0);
    FMFontFamily family = 0;
    FMFontStyle intrinsic = 99;
    printf(" instance %d", (int)FMGetFontFamilyInstanceFromFont(font, &family, &intrinsic));
    printf(" style %d ", intrinsic);
    number = family;
    GetFontName(number, name);
    printf("family number %d name %.*s\n", number != 0, name[0], name + 1);
    GWorldPtr world = NULL;
    Rect box = {0, 0, 60, 100};
    NewGWorld(&world, 32, &box, NULL, NULL, 0);
    SetGWorld(world, NULL);
    TextFont(number);
    static const int sizes[] = {9, 10, 12, 14, 18, 24, 36, 48, 0};
    static const Style styles[] = {normal, bold, italic, underline, outline, shadow, condense, extend, bold | italic};
    for (int s = 0; s < 9; ++s) {
        TextSize(sizes[s]);
        TextFace(normal);
        FontInfo info;
        GetFontInfo(&info);
        printf("size %d: up %d down %d widest %d gap %d; A %d a %d space %d; AVA %d; text %d;", sizes[s], info.ascent, info.descent, info.widMax, info.leading, CharWidth('A'), CharWidth('a'), CharWidth(' '), StringWidth((ConstStr255Param)"\003AVA"), TextWidth(text, 0, 27));
        FMetricRec metric;
        FontMetrics(&metric);
        printf(" exact %.3f %.3f %.3f %.3f\n", real(metric.ascent), real(metric.descent), real(metric.leading), real(metric.widMax));
    }
    for (int s = 0; s < 9; ++s) {
        TextSize(24);
        TextFace(styles[s]);
        FontInfo info;
        GetFontInfo(&info);
        short places[4] = {0};
        MeasureText(3, "ABC", places);
        printf("style %x: up %d down %d widest %d gap %d; ABC %d; places %d %d %d %d\n", styles[s], info.ascent, info.descent, info.widMax, info.leading, TextWidth("ABC", 0, 3), places[0], places[1], places[2], places[3]);
    }
    TextFace(normal);
    printf("characters that the font lacks: %d %d %d\n", CharWidth((CharParameter)0xc9), CharWidth('1'), TextWidth("a\3111", 0, 3));
    Fixed left = 40 << 16;
    short used = 40;
    err = TruncText(60, (Ptr)strcpy((char[40]){0}, "wonderful things"), &used, truncEnd);
    printf("truncated %d to %d; ", (int)err, used);
    SInt32 fits = 1;
    StyledLineBreakCode code = StyledLineBreak((Ptr)text, 27, 0, 27, 0, &left, &fits);
    printf("break %d at %d\n", code, (int)fits);
    static const int drawn[] = {10, 20};
    for (int s = 0; s < 2; ++s) {
        TextSize(drawn[s]);
        EraseRect(&box);
        MoveTo(3, 30);
        DrawString((ConstStr255Param)"\004Abq.");
        Point pen;
        GetPen(&pen);
        printf("drawn at %d, pen %d %d\n", drawn[s], pen.h, pen.v);
        pixels(world, 48, 60);
    }
    TextSize(24);
    EraseRect(&box);
    MoveTo(3, 30);
    DrawString((ConstStr255Param)"\003a1b");
    printf("a character that the font lacks\n");
    pixels(world, 48, 60);
    printf("deactivate %d\n", (int)ATSFontDeactivate(container, NULL, kATSOptionFlagsDefault));
    return 0;
}
