// sdk: 10.6
/* An ATSUI layout is a set of lines: soft line breaks divide it, and drawing, image bounds, highlights, carets and
   hit tests of part of a line are placed where that part sits in its line. Positions are compared with each other, so
   the font's exact widths do not matter. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH = 160, HEIGHT = 60, X = 10 };

static CGContextRef context;
static ATSUTextLayout layout;

static double real(Fixed v) { return v / 65536.0; }

static double caret(int offset)
{
    ATSUCaret a, b;
    Boolean split;
    ATSUOffsetToPosition(layout, offset, true, &a, &b, &split);
    return real(a.fX);
}

static void ink(int *left, int *right)
{
    const unsigned char *p = CGBitmapContextGetData(context);
    *left = WIDTH;
    *right = -1;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            if (p[4 * (y * WIDTH + x)] > 200) continue;
            if (x < *left) *left = x;
            if (x > *right) *right = x;
        }
}

static void piece(const char *label, int start, int length, int stop)
{
    CGContextSetRGBFillColor(context, 1, 1, 1, 1);
    CGContextFillRect(context, CGRectMake(0, 0, WIDTH, HEIGHT));
    CGContextSetRGBFillColor(context, 0, 0, 0, 1);
    OSStatus err = ATSUDrawText(layout, start, length, X << 16, 20 << 16);
    int left, right;
    ink(&left, &right);
    double a = X + caret(start), b = X + caret(stop - 1);
    printf("%s: draw %d starts at its caret %d, ends past the last character's %d by less than an M %d", label, (int)err,
           fabs(left - a) < 3, right > b, right < b + 20);
    Rect image;
    err = ATSUMeasureTextImage(layout, start, length, X << 16, 20 << 16, &image);
    printf("; image %d agrees %d %d", (int)err, abs(image.left - left) <= 1, abs(image.right - right - 1) <= 1);
    RgnHandle region = NewRgn();
    Rect box;
    err = ATSUGetTextHighlight(layout, X << 16, 20 << 16, start, length, region);
    GetRegionBounds(region, &box);
    printf("; highlight %d from the caret %d, top %d bottom %d\n", (int)err, abs(box.left - (int)floor(a + 0.5)) <= 1, box.top,
           box.bottom);
    DisposeRgn(region);
}

static void hit(const char *label, UniCharArrayOffset line, double x)
{
    UniCharArrayOffset primary = line, secondary = 77;
    Boolean leading = 7;
    OSStatus err = ATSUPositionToOffset(layout, (Fixed)(x * 65536), 0, &primary, &leading, &secondary);
    printf("%s: %d primary %d leading %d secondary %d\n", label, (int)err, (int)primary, leading, (int)secondary);
}

static void controls(const char *label, int offset)
{
    ATSUAttributeInfo info[8];
    ItemCount count = 0;
    Fixed width = 77;
    ByteCount size = 0;
    ATSUGetAllLineControls(layout, offset, info, 8, &count);
    OSStatus err = ATSUGetLineControl(layout, offset, kATSULineWidthTag, sizeof(width), &width, &size);
    printf("%s, line of %d: %d controls, width %d %d\n", label, offset, (int)count, (int)err, (int)(width >> 16));
}

int main(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    context = CGBitmapContextCreate(NULL, WIDTH, HEIGHT, 8, WIDTH * 4, rgb, kCGImageAlphaPremultipliedLast);
    ATSUFontID geneva = 0;
    ATSUFONDtoFontID(3, 0, &geneva);
    Fixed size = 24 << 16;
    ATSUStyle style = NULL;
    ATSUCreateStyle(&style);
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag};
    ByteCount sizes[] = {sizeof(geneva), sizeof(size)};
    ATSUAttributeValuePtr values[] = {&geneva, &size};
    ATSUSetAttributes(style, 2, tags, sizes, values);
    static UniChar text[] = {'H', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd'};
    UniCharCount run = 11;
    ATSUCreateTextLayoutWithTextPtr(text, 0, 11, 11, 1, &run, &style, &layout);
    ATSUAttributeTag context_tag = kATSUCGContextTag;
    ByteCount context_size = sizeof(context);
    ATSUAttributeValuePtr context_value = &context;
    ATSUSetLayoutControls(layout, 1, &context_tag, &context_size, &context_value);

    ATSUTextMeasurement before, after, ascent, descent;
    ATSUGetUnjustifiedBounds(layout, 0, 11, &before, &after, &ascent, &descent);
    printf("ascent %x descent %x, whole pixels\n", (int)ascent, (int)descent);
    ATSUMeasureText(layout, 0, 11, &before, &after, &ascent, &descent);
    printf("measured ascent %x descent %x\n", (int)ascent, (int)descent);

    piece("one line, all", 0, 11, 11);
    piece("one line, 6 to the end", 6, 5, 11);
    piece("one line, 3 to 6", 3, 3, 6);
    ATSUSetSoftLineBreak(layout, 6);
    printf("after a break at 6 the caret of 6 is at the left edge %d, that of 5 is not %d\n", caret(6) == 0, caret(5) > 40);
    piece("two lines, all draws the first", 0, 11, 6);
    piece("two lines, the second", 6, 5, 11);
    piece("two lines, part of the second", 8, 3, 11);
    piece("two lines, 2 to 9 stops at the break", 2, 7, 6);
    ATSUTextMeasurement first, across;
    ATSUGetUnjustifiedBounds(layout, 2, 4, &before, &first, &ascent, &descent);
    ATSUGetUnjustifiedBounds(layout, 2, 7, &before, &across, &ascent, &descent);
    printf("unjustified bounds measure across the break %d\n", across > first);

    hit("left of the first line", 0, -5);
    hit("left part of e", 0, caret(1) + 2);
    hit("right part of e", 0, caret(2) - 4);
    hit("right of the first line", 0, 150);
    hit("left of the second line", 6, -5);
    hit("offset 9 means the second line", 9, caret(7) + 2);
    hit("right of the second line", 6, 150);
    ATSUClearSoftLineBreaks(layout, 0, 11);
    for (int type = kATSUByCharacter; type <= kATSUByCharacterCluster; ++type) {
        UniCharArrayOffset primary = 0, secondary = 77;
        Boolean leading = 7;
        ATSUPositionToCursorOffset(layout, (Fixed)((caret(8) + 2) * 65536), 0, type, &primary, &leading, &secondary);
        printf("%s%d/%d/%d", type ? ", " : "by character, cluster, word, character cluster: ", (int)primary, leading,
               (int)secondary);
    }
    printf("\n");

    RgnHandle region = NewRgn();
    SetRectRgn(region, 1, 2, 3, 4);
    printf("empty highlight %d", (int)ATSUGetTextHighlight(layout, 0, 0, 3, 0, region));
    Rect box;
    GetRegionBounds(region, &box);
    printf(" leaves the region alone %d\n", box.left == 1 && box.bottom == 4);

    Fixed width = 100 << 16, narrow = 50 << 16;
    ATSUAttributeTag tag = kATSULineWidthTag;
    ByteCount four = 4;
    ATSUAttributeValuePtr wide_value = &width, narrow_value = &narrow;
    ATSUClearLayoutControls(layout, kATSUClearAll, NULL);
    ATSUSetSoftLineBreak(layout, 6);
    ATSUSetLineControls(layout, 6, 1, &tag, &four, &narrow_value);
    controls("line control only", 0);
    controls("line control only", 6);
    controls("line control only", 9);
    ATSUSetLayoutControls(layout, 1, &tag, &four, &wide_value);
    controls("with a layout control", 0);
    controls("with a layout control", 6);
    ATSUClearLineControls(layout, 6, kATSUClearAll, NULL);
    controls("line controls cleared", 6);
    ATSUClearLayoutControls(layout, kATSUClearAll, NULL);
    controls("layout controls cleared", 6);

    ATSUStyle plain = NULL;
    ATSUCreateStyle(&plain);
    static const ATSUAttributeTag asked[] = {kATSUQDBoldfaceTag, kATSUSizeTag, kATSUImposeWidthTag, kATSUTrackingTag,
                                             kATSUBaselineClassTag, kATSUNoLigatureSplitTag, kATSUAscentTag, kATSULeadingTag,
                                             kATSUStyleUnderlineCountOptionTag, kATSUStyleDropShadowTag};
    printf("defaults of an empty style:");
    for (int k = 0; k < 10; ++k) {
        UInt32 value[6] = {0};
        ByteCount actual = 77;
        OSStatus err = ATSUGetAttribute(plain, asked[k], sizeof(value), value, &actual);
        printf(" %d:%d/%d/%x", (int)asked[k], (int)err, (int)actual, (int)value[0]);
    }
    ByteCount actual = 0;
    short small = 5;
    printf("\nroom for 2 of 4 bytes %d", (int)ATSUGetAttribute(style, kATSUSizeTag, 2, &small, &actual));
    printf(" actual %d value %d", (int)actual, small);
    printf(", no buffer %d", (int)ATSUGetAttribute(style, kATSUSizeTag, 0, NULL, &actual));
    printf(" actual %d, unknown tag %d\n", (int)actual, (int)ATSUGetAttribute(style, 1000, 4, &small, &actual));
    printf("layout line direction %d", (int)ATSUGetLayoutControl(layout, kATSULineDirectionTag, 4, &small, &actual));
    Fixed line_ascent = 0;
    OSStatus err = ATSUGetLayoutControl(layout, kATSULineAscentTag, 4, &line_ascent, &actual);
    printf(" size %d, line ascent %d %x\n", (int)actual == 1 || (int)actual == 4, (int)err, (int)line_ascent);
    return 0;
}
