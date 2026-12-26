// sdk: 10.6
/* Icon suites: building them, labels, ForEachIconDo, drawing with PlotIconSuite (choice of member
   by size and depth, stretching, alignment, transforms, labels, deep masks, clipping), regions and
   hit tests. docs/specs/icons.md, Phases 1 and 2. Expected output written from the documentation:
   - Inside Macintosh: More Macintosh Toolbox (1993), ch. 5 "Icon Utilities": AddIconToSuite
     ("replaces the handle to the old data without disposing of it", paramErr "No such type in icon
     family", a NIL handle deletes the entry), GetIconFromSuite (NIL and paramErr "Requested type not
     present in suite"), ForEachIconDo (the action gets a handle to each icon of the selector and "If
     your icon action function returns a nonzero function result, ForEachIconDo immediately
     returns"), GetSuiteLabel/SetSuiteLabel (0 to 7, paramErr above 7), GetLabel (1 to 7),
     PlotIconSuite (32-by-32 when the width or height is 32 or more, 16-by-16 when "greater than 16
     pixels wide or 12 pixels high", else 12-by-16; the member for the display's depth; "expands or
     shrinks the icon to fit", then aligns "so that the edges of its mask align with the specified
     side"; a label in the transform overrides the suite's default label), DisposeIconSuite (does not
     release handles when disposeData is FALSE), IconSuiteToRgn (the 'ICN#' or 'ics#' mask, aligned as
     drawn), PtInIconSuite and RectInIconSuite (including the (100,100,116,116) example).
   - Icon Services and Utilities Reference (2007): the selector constants; "Icon Services uses the
     icon's black-and-white mask" for regions and hit testing.
   - Obtaining and Using Icons With Icon Services (2003): deep masks have "256 different levels of
     transparency".
   - Inside Macintosh: Imaging With QuickDraw: the standard 8-bit colour table (GetCTable(8)), pixels
     between grid lines, clipping to the clip region.
   - Decisions in docs/specs/icons.md: the member order (32-bit, 8, 4, 1 bits on direct ports), the
     size fallback order, alignment by the mask's bounding box, the transform formulas (selected
     halves each component, disabled and offline go halfway to white, open fills the mask with the
     gray pattern, labels replace black in 1-bit data and multiply colour data), deep masks blended
     with rounding (c*a + d*(255-a) + 127) / 255, paramErr for a NULL suite, and Plot calls not using
     the port's colours. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdlib.h>
#include "qd_check.h"

static Handle bytes(Size n, int value)
{
    Handle h = NewHandle(n);
    if (h) memset(*h, value, (size_t)n);
    return h;
}

/* 'ICN#': black 8 x 8 square at the top left; mask the top-left 16 x 16 quadrant. */
static Handle quadrant(void)
{
    Handle h = bytes(256, 0);
    for (int row = 0; row < 32; ++row) {
        if (row < 8) (*h)[row * 4] = (char)0xFF;
        if (row < 16) (*h)[128 + row * 4] = (*h)[128 + row * 4 + 1] = (char)0xFF;
    }
    return h;
}

static Handle mask_square(int rows, int width_bytes, int image, int mask, int n)
{
    /* rows x (8 * n) icon list: image bits all `image`, mask the top-left `mask` x `mask` pixels. */
    Handle h = bytes(2 * rows * width_bytes, 0);
    for (int row = 0; row < rows; ++row)
        for (int x = 0; x < 8 * width_bytes; ++x) {
            unsigned char *b = (unsigned char *)*h + row * width_bytes + x / 8;
            unsigned char *m = (unsigned char *)*h + rows * width_bytes + row * width_bytes + x / 8;
            if (image) *b |= (unsigned char)(0x80 >> (x % 8));
            if (row < mask && x < mask) *m |= (unsigned char)(0x80 >> (x % 8));
        }
    (void)n;
    return h;
}

static void row(const char *label, GWorldPtr gw, int y, int x0, int w)
{
    printf("%s ", label);
    for (int x = x0; x < x0 + w; ++x) putchar(qd_char(qd_rgb(gw, x, y)));
    putchar('\n');
}

static OSErr plot(GWorldPtr gw, short top, short left, short bottom, short right, short align, short transform,
                  IconSuiteRef suite)
{
    Rect r = {top, left, bottom, right};
    SetGWorld(gw, NULL);
    qd_fill(gw, 0x00FF00);
    return PlotIconSuite(&r, align, transform, suite);
}

static unsigned pixel_index(GWorldPtr gw, int x, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    int depth = (*pm)->pixelSize;
    unsigned char *line = (unsigned char *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm);
    int bit = x * depth;
    return (line[bit / 8] >> (8 - depth - bit % 8)) & ((1u << depth) - 1);
}

static void fill_indexed(GWorldPtr gw, int value)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    int h = (*pm)->bounds.bottom - (*pm)->bounds.top;
    for (int y = 0; y < h; ++y) memset((char *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm), value, GetPixRowBytes(pm));
}

static int same_rgb(GWorldPtr gw, int x, int y, RGBColor c)
{
    unsigned char *p = qd_pixel(gw, x, y);
    return p[1] == c.red >> 8 && p[2] == c.green >> 8 && p[3] == c.blue >> 8;
}

static char seen[128];
static void *seen_data;
static int stop_after;
static Handle replacement;

static OSErr action(ResType type, Handle *icon, void *data)
{
    char t[6] = {' ', (char)(type >> 24), (char)(type >> 16), (char)(type >> 8), (char)type, 0};
    strcat(seen, t);
    seen_data = data;
    if (type == 'icl8' && replacement) *icon = replacement;
    if (stop_after && strlen(seen) / 5 >= (size_t)stop_after) return -5;
    return noErr;
}

static void for_each(const char *label, IconSuiteRef suite, IconSelectorValue selector, int stop)
{
    seen[0] = 0;
    stop_after = stop;
    OSErr err = ForEachIconDo(suite, selector, NewIconActionUPP(action), (void *)0x1234);
    printf("for each %s:%s result %d\n", label, seen, err);
}

int main(void)
{
    GWorldPtr big = qd_world(64, 64, 32), eight = qd_world(32, 32, 8), four = qd_world(32, 32, 4),
              one = qd_world(32, 32, 1);
    if (!big || !eight || !four || !one) {
        printf("no gworld\n");
        return 0;
    }
    Rect wide = {-32768, -32768, 32767, 32767};

    IconSuiteRef suite = NULL;
    OSErr err = NewIconSuite(&suite);
    printf("suite new %d %d\n", err, suite != NULL);
    printf("label %d\n", GetSuiteLabel(suite));
    err = SetSuiteLabel(suite, 8);
    OSErr seven = SetSuiteLabel(suite, 7);
    printf("label set 8 %d set 7 %d now %d\n", err, seven, GetSuiteLabel(suite));
    printf("label set -1 %d\n", SetSuiteLabel(suite, -1));
    SetSuiteLabel(suite, 0);

    Handle icn = quadrant(), icl8 = bytes(1024, 0x23), il32 = bytes(4096, 0), ics = mask_square(16, 2, 0, 8, 0);
    printf("add bad type %d\n", AddIconToSuite(icn, suite, 'abcd'));
    printf("add ICN# %d\n", AddIconToSuite(icn, suite, 'ICN#'));
    Handle got = (Handle)1;
    err = GetIconFromSuite(&got, suite, 'icl8');
    printf("get icl8 %d null %d\n", err, got == NULL);
    got = NULL;
    err = GetIconFromSuite(&got, suite, 'ICN#');
    printf("get ICN# %d same %d\n", err, got == icn);
    err = AddIconToSuite(NULL, suite, 'ICN#');
    got = (Handle)1;
    OSErr gone = GetIconFromSuite(&got, suite, 'ICN#');
    printf("cleared %d get %d null %d\n", err, gone, got == NULL);

    AddIconToSuite(il32, suite, 'il32');
    AddIconToSuite(ics, suite, 'ics#');
    AddIconToSuite(icl8, suite, 'icl8');
    AddIconToSuite(icn, suite, 'ICN#');
    for_each("all", suite, kSelectorAllAvailableData, 0);
    printf("data %d\n", seen_data == (void *)0x1234);
    for_each("small", suite, kSelectorAllSmallData, 0);
    for_each("stop", suite, kSelectorAllAvailableData, 2);
    replacement = bytes(1024, 0x10);
    for_each("replace", suite, kSelectorLarge8Bit, 0);
    got = NULL;
    GetIconFromSuite(&got, suite, 'icl8');
    printf("replaced %d\n", got != NULL && got == replacement);
    DisposeIconSuite(suite, false);

    IconSuiteRef q = NULL;
    NewIconSuite(&q);
    AddIconToSuite(icn, q, 'ICN#');
    printf("plot none %d\n", plot(big, 0, 0, 32, 32, kAlignNone, kTransformNone, q));
    row("none  2", big, 2, 0, 20);
    row("none 12", big, 12, 0, 20);
    row("none 20", big, 20, 0, 20);
    plot(big, 0, 0, 32, 32, kAlignRight, kTransformNone, q);
    row("right  2", big, 2, 12, 20);
    plot(big, 0, 0, 32, 32, kAlignBottom, kTransformNone, q);
    row("bottom  2", big, 2, 0, 20);
    row("bottom 18", big, 18, 0, 20);
    plot(big, 0, 0, 32, 32, kAlignAbsoluteCenter, kTransformNone, q);
    row("centre 10", big, 10, 0, 28);
    plot(big, 0, 0, 32, 32, kAlignBottomRight, kTransformNone, q);
    row("bottom right 18", big, 18, 12, 20);
    plot(big, 0, 0, 64, 64, kAlignNone, kTransformNone, q);
    row("double  4", big, 4, 0, 40);
    row("double 28", big, 28, 0, 40);
    row("double 40", big, 40, 0, 40);
    plot(big, 0, 0, 32, 64, kAlignNone, kTransformNone, q);
    row("wide  2", big, 2, 0, 40);
    row("wide 20", big, 20, 0, 40);
    SetGWorld(big, NULL);
    Rect narrow = {0, 0, 32, 4};
    ClipRect(&narrow);
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformNone, q);
    ClipRect(&wide);
    row("clipped  2", big, 2, 0, 10);

    plot(big, 0, 0, 16, 16, kAlignNone, kTransformNone, q);
    row("shrunk 1", big, 1, 0, 12);
    row("shrunk 6", big, 6, 0, 12);
    IconSuiteRef s = NULL;
    NewIconSuite(&s);
    AddIconToSuite(icn, s, 'ICN#');
    AddIconToSuite(ics, s, 'ics#');
    plot(big, 0, 0, 16, 16, kAlignNone, kTransformNone, s);
    row("small 2", big, 2, 0, 12);
    Handle icm = bytes(48, 0xFF);
    AddIconToSuite(icm, s, 'icm#');
    plot(big, 0, 0, 12, 16, kAlignNone, kTransformNone, s);
    row("mini 5", big, 5, 0, 18);
    row("mini 12", big, 12, 0, 18);

    IconSuiteRef d = NULL;
    NewIconSuite(&d);
    AddIconToSuite(icn, d, 'ICN#');
    Handle colour = bytes(1024, 0x23);
    AddIconToSuite(colour, d, 'icl8');
    CTabHandle table = GetCTable(8);
    RGBColor entry = {0, 0, 0};
    if (table) entry = (*table)->ctTable[0x23].rgb;
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformNone, d);
    printf("icl8 at depth 32 %d masked by ICN# %d\n", same_rgb(big, 2, 2, entry), qd_rgb(big, 20, 2) == 0x00FF00);
    SetGWorld(eight, NULL);
    fill_indexed(eight, 0);
    Rect r32 = {0, 0, 32, 32};
    err = PlotIconSuite(&r32, kAlignNone, kTransformNone, d);
    printf("8-bit %d index %u untouched %u\n", err, pixel_index(eight, 2, 2), pixel_index(eight, 20, 2));
    SetGWorld(four, NULL);
    fill_indexed(four, 0x55);
    err = PlotIconSuite(&r32, kAlignNone, kTransformNone, d);
    printf("4-bit %d indices %u %u %u\n", err, pixel_index(four, 2, 2), pixel_index(four, 10, 2), pixel_index(four, 20, 2));
    SetGWorld(one, NULL);
    fill_indexed(one, 0xFF);
    err = PlotIconSuite(&r32, kAlignNone, kTransformNone, d);
    printf("1-bit %d bits %u %u %u\n", err, pixel_index(one, 2, 2), pixel_index(one, 10, 2), pixel_index(one, 20, 2));
    Handle deep = bytes(4096, 0), deep_mask = bytes(1024, 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            unsigned char *p = (unsigned char *)*deep + 4 * (32 * y + x);
            p[1] = 0x80, p[2] = 0x40, p[3] = 0x20;
            if (y < 16 && x < 16) (*deep_mask)[32 * y + x] = (char)(x < 8 ? 0xFF : 0x80);
        }
    AddIconToSuite(deep, d, 'il32');
    AddIconToSuite(deep_mask, d, 'l8mk');
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformNone, d);
    printf("deep %06lx %06lx %06lx\n", qd_rgb(big, 2, 2), qd_rgb(big, 10, 2), qd_rgb(big, 20, 2));

    plot(big, 0, 0, 32, 32, kAlignNone, kTransformSelected, q);
    printf("selected %06lx %06lx\n", qd_rgb(big, 2, 2), qd_rgb(big, 10, 2));
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformDisabled, q);
    printf("disabled %06lx %06lx\n", qd_rgb(big, 2, 2), qd_rgb(big, 10, 2));
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformOffline, q);
    printf("offline %06lx %06lx\n", qd_rgb(big, 2, 2), qd_rgb(big, 10, 2));
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformSelectedDisabled, q);
    printf("selected disabled %06lx %06lx\n", qd_rgb(big, 2, 2), qd_rgb(big, 10, 2));
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformOpen, q);
    row("open  2", big, 2, 0, 4);
    row("open  3", big, 3, 0, 4);
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformSelectedOpen, q);
    printf("selected open %06lx %06lx\n", qd_rgb(big, 0, 2), qd_rgb(big, 1, 2));

    RGBColor label2 = {0, 0, 0}, label3 = {0, 0, 0};
    Str255 name;
    GetLabel(2, &label2, name);
    GetLabel(3, &label3, name);
    SetSuiteLabel(q, 2);
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformNone, q);
    printf("suite label colours black %d white stays %d\n", same_rgb(big, 2, 2, label2), qd_rgb(big, 10, 2) == 0xFFFFFF);
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformLabel3, q);
    printf("transform label wins %d\n", same_rgb(big, 2, 2, label3));
    SetSuiteLabel(q, 0);
    IconSuiteRef d2 = NULL;
    NewIconSuite(&d2);
    AddIconToSuite(icn, d2, 'ICN#');
    AddIconToSuite(colour, d2, 'icl8');
    plot(big, 0, 0, 32, 32, kAlignNone, kTransformLabel2, d2);
    RGBColor tint = {(unsigned short)((unsigned long)entry.red * label2.red / 65535),
                     (unsigned short)((unsigned long)entry.green * label2.green / 65535),
                     (unsigned short)((unsigned long)entry.blue * label2.blue / 65535)};
    printf("label tints colour data %d\n", same_rgb(big, 2, 2, tint));

    Rect r = {0, 0, 32, 32};
    SetGWorld(big, NULL);
    printf("null suite %d\n", PlotIconSuite(&r, kAlignNone, kTransformNone, NULL));
    IconSuiteRef empty = NULL, only8 = NULL;
    NewIconSuite(&empty);
    NewIconSuite(&only8);
    AddIconToSuite(colour, only8, 'icl8');
    printf("empty suite %d\n", PlotIconSuite(&r, kAlignNone, kTransformNone, empty));
    printf("no mask %d\n", PlotIconSuite(&r, kAlignNone, kTransformNone, only8));

    RgnHandle rgn = NewRgn();
    Rect at = {10, 10, 42, 42}, b = {0, 0, 0, 0};
    err = IconSuiteToRgn(rgn, &at, kAlignNone, q);
    GetRegionBounds(rgn, &b);
    printf("region %d bounds %d %d %d %d rect %d\n", err, b.top, b.left, b.bottom, b.right, GetHandleSize((Handle)rgn) == 10);
    err = IconSuiteToRgn(rgn, &at, kAlignBottomRight, q);
    GetRegionBounds(rgn, &b);
    printf("region br %d bounds %d %d %d %d\n", err, b.top, b.left, b.bottom, b.right);
    Point in = {12, 12}, out = {12, 30};
    printf("pt %d %d\n", PtInIconSuite(in, &at, kAlignNone, q), PtInIconSuite(out, &at, kAlignNone, q));
    Rect hit = {20, 20, 30, 30}, miss = {26, 10, 30, 40};
    printf("rect %d %d\n", RectInIconSuite(&hit, &at, kAlignNone, q), RectInIconSuite(&miss, &at, kAlignNone, q));
    IconSuiteRef e = NULL;
    NewIconSuite(&e);
    Handle ics13 = mask_square(16, 2, 1, 13, 0);
    AddIconToSuite(ics13, e, 'ics#');
    Rect at100 = {100, 100, 116, 116}, t1 = {114, 114, 130, 130}, t2 = {110, 110, 130, 130};
    printf("IM example %d %d\n", RectInIconSuite(&t1, &at100, kAlignLeft, e), RectInIconSuite(&t2, &at100, kAlignLeft, e));
    SetRectRgn(rgn, 1, 1, 5, 5);
    err = IconSuiteToRgn(rgn, &at, kAlignNone, empty);
    printf("empty region %d empty %d\n", err, EmptyRgn(rgn));

    RGBColor c = {1, 2, 3};
    Str255 label_name;
    label_name[0] = 0;
    OSErr l0 = GetLabel(0, &c, label_name), l8 = GetLabel(8, &c, label_name);
    err = GetLabel(1, &c, label_name);
    printf("labels %d %d %d named %d\n", l0, l8, err, label_name[0] > 0);

    printf("dispose keeping %d size %ld\n", DisposeIconSuite(q, false), (long)GetHandleSize(icn));
    printf("dispose null %d\n", DisposeIconSuite(NULL, true));
    printf("done\n");
    return 0;
}
