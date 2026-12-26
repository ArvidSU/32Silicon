// sdk: 10.6
/* QuickDraw Text phase 2: measuring, carets, justification and line layout.
   docs/specs/text-drawing.md, "Phase 2". Expected output written from the documentation, not from a run:
   - Inside Macintosh: Text (1993), ch. 3 "QuickDraw Text": MeasureText (count + 1 entries, the first 0, the
     last the total width; the same results as CharToPixel with hilite for each character), CharToPixel,
     PixelToChar (leading edge TRUE on the left half of a glyph, the next offset and FALSE on the right half,
     offset 0 and FALSE before the text, the length and TRUE after it, widthRemaining -1 inside the run and
     the overshoot otherwise), "The slop Parameter" and "Text Formatting and Justification" (Roman text is
     justified by widening spaces only, every space by the same amount), MeasureJustified, DrawJustified
     (the pen advances), PortionLine (a proportion per style run), VisibleLength (Figure 3-5: trailing
     spaces are not counted), HiliteText (OffsetTable pairs; equal offsets make an empty pair),
     GetFormatOrder with ch. 1 "Primary Line Direction", CharWidth/StringWidth (CharExtra widens nonspace
     characters only), StdText.
   - Inside Macintosh: Text, ch. 4 "Font Manager": OutlineMetrics (integer advances when FractEnable is
     FALSE; bounding boxes with the vertical positive direction upwards).
   - QuickdrawText.h: stdtext, SwapQDTextFlags ("Use QDSwapTextFlags instead"), the StyleRunDirection UPP
     functions. Fonts.h: QDTextBounds, SetAntiAliasedTextEnabled, IsAntiAliasedTextEnabled.
   Lines marked "decision" in the spec's Phase 2 Decisions pin a choice the documentation leaves open:
   the tab in VisibleLength, the antialiasing default and threshold, QDTextBounds' frame. */
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#undef NewStyleRunDirectionUPP
#undef DisposeStyleRunDirectionUPP
#undef InvokeStyleRunDirectionUPP

enum { WIDTH = 240, HEIGHT = 40 };

static unsigned char *pixels;
static long row_bytes;

static void pstr(Str255 out, const char *s)
{
    size_t n = strlen(s);
    out[0] = (unsigned char)n;
    memcpy(out + 1, s, n);
}

static void erase(void)
{
    Rect all;
    SetRect(&all, 0, 0, WIDTH, HEIGHT);
    RGBColor white = {0xFFFF, 0xFFFF, 0xFFFF}, black = {0, 0, 0};
    RGBBackColor(&white);
    RGBForeColor(&black);
    EraseRect(&all);
}

static void census(int from_x, int *ink, int *gray)
{
    *ink = *gray = 0;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = from_x; x < WIDTH; ++x) {
            const unsigned char *p = pixels + y * row_bytes + 4 * x;
            int white = p[1] == 255 && p[2] == 255 && p[3] == 255, black = !p[1] && !p[2] && !p[3];
            if (!white) ++*ink;
            if (!white && !black) ++*gray;
        }
}

static Boolean direction(short run, void *param) { return ((const Boolean *)param)[run]; }

static void order_line(const char *label, short first, short last, Boolean right, Boolean *dirs)
{
    short order[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    StyleRunDirectionUPP proc = (StyleRunDirectionUPP)direction;
    GetFormatOrder((FormatOrderPtr)order, first, last, right, proc, (Ptr)dirs);
    printf("%s", label);
    for (int i = 0; i <= last - first; ++i) printf(" %d", order[i]);
    printf("\n");
}

int main(void)
{
    Rect bounds;
    SetRect(&bounds, 0, 0, WIDTH, HEIGHT);
    GWorldPtr world = NULL;
    if (NewGWorld(&world, 32, &bounds, NULL, NULL, 0) != noErr || !world) {
        printf("no gworld\n");
        return 0;
    }
    PixMapHandle map = GetGWorldPixMap(world);
    LockPixels(map);
    pixels = (unsigned char *)GetPixBaseAddr(map);
    row_bytes = GetPixRowBytes(map) & 0x3FFF;
    SetGWorld(world, NULL);
    erase();

    Str255 name;
    short geneva = 0;
    pstr(name, "Geneva");
    GetFNum(name, &geneva);
    TextFont(geneva);
    TextSize(12);
    TextFace(0);
    TextMode(srcOr);
    SetFractEnable(false);
    Point one = {1, 1};

    const char *text = "Hello, world";
    const short n = (short)strlen(text);
    short locs[16];
    for (int i = 0; i < 16; ++i) locs[i] = 0x7777;
    MeasureText(n, text, locs);
    int cumulative = 1, nondecreasing = 1;
    for (short i = 0; i <= n; ++i)
        if (locs[i] != TextWidth(text, 0, i)) cumulative = 0;
    for (int i = 1; i <= n; ++i)
        if (locs[i] < locs[i - 1]) nondecreasing = 0;
    printf("measure first %d, last is TextWidth %d, each is TextWidth so far %d, nondecreasing %d, nothing after %d\n",
           locs[0] == 0, locs[n] == TextWidth(text, 0, n), cumulative, nondecreasing, locs[n + 1] == 0x7777);

    SetFractEnable(true);
    TextSize(13);
    short frac[16];
    memset(frac, 0x77, sizeof frac);
    MeasureText(n, text, frac);
    int frac_cumulative = 1;
    for (short i = 0; i <= n; ++i)
        if (frac[i] != TextWidth(text, 0, i)) frac_cumulative = 0;
    SetFractEnable(false);
    TextSize(12);
    SpaceExtra(3 << 16);
    short spaced[16];
    memset(spaced, 0x77, sizeof spaced);
    MeasureText(n, text, spaced);
    SpaceExtra(0);
    printf("fractional each is TextWidth so far %d, space extra widens the one space by 3 %d\n", frac_cumulative,
           spaced[n] == locs[n] + 3 && spaced[6] == locs[6] && spaced[7] == locs[7] + 3);

    int c2p = 1;
    const short directions[3] = {leftCaret, rightCaret, kHilite};
    for (short i = 0; i <= n; ++i)
        for (int d = 0; d < 3; ++d)
            if (CharToPixel((Ptr)text, n, 0, i, directions[d], onlyStyleRun, one, one) != locs[i]) c2p = 0;
    printf("char to pixel is the measure for every direction %d, past the end %d\n", c2p,
           CharToPixel((Ptr)text, n, 0, n + 5, leftCaret, onlyStyleRun, one, one) == locs[n]);

    int round_trip = 1, leading = 1, inside = 1, trailing = 1;
    Fixed end_remaining = 12345;
    for (short i = 0; i <= n; ++i) {
        Boolean edge = 2;
        Fixed remaining = 12345;
        short offset = PixelToChar((Ptr)text, n, 0, (Fixed)locs[i] << 16, &edge, &remaining, onlyStyleRun, one, one);
        if (offset != i) round_trip = 0;
        if (edge != true) leading = 0;
        if (i < n && remaining != -1) inside = 0;
        if (i == n) end_remaining = remaining;
    }
    for (short j = 0; j < n; ++j) {
        int w = locs[j + 1] - locs[j];
        if (w < 2) continue;
        Boolean edge = 2;
        Fixed remaining = 0;
        short offset = PixelToChar((Ptr)text, n, 0, (Fixed)(locs[j] + w - 1) << 16, &edge, &remaining, onlyStyleRun,
                                   one, one);
        if (offset != j + 1 || edge != false || remaining != -1) trailing = 0;
    }
    printf("pixel to char at each caret %d, leading edge %d, inside remaining -1 %d, at the end remaining %d, "
           "right halves give the next offset %d\n",
           round_trip, leading, inside, (int)end_remaining, trailing);
    Boolean before_edge = 2, after_edge = 2;
    Fixed before_remaining = 0, after_remaining = 0;
    short before = PixelToChar((Ptr)text, n, 0, -5 * 65536, &before_edge, &before_remaining, onlyStyleRun, one, one);
    short after = PixelToChar((Ptr)text, n, 0, (Fixed)(locs[n] + 7) << 16, &after_edge, &after_remaining,
                              onlyStyleRun, one, one);
    printf("before the text %d %d %d, after it %d %d %d\n", before, before_edge, (int)before_remaining, after, after_edge,
           (int)(after_remaining >> 16));

    short just[16];
    memset(just, 0x77, sizeof just);
    MeasureJustified((Ptr)text, n, 10 << 16, (Ptr)just, onlyStyleRun, one, one);
    int same_before = 1, shifted_after = 1;
    for (int i = 0; i <= 6; ++i)
        if (just[i] != locs[i]) same_before = 0;
    for (int i = 7; i <= n; ++i)
        if (just[i] != locs[i] + 10) shifted_after = 0;
    printf("justified up to the space %d, after it +10 %d\n", same_before, shifted_after);
    short plain[8], spread[8];
    memset(plain, 0x77, sizeof plain);
    memset(spread, 0x55, sizeof spread);
    MeasureText(5, "Hello", plain);
    MeasureJustified((Ptr)"Hello", 5, 10 << 16, (Ptr)spread, onlyStyleRun, one, one);
    int ignored = !memcmp(plain, spread, 6 * sizeof(short));
    memset(plain, 0x77, sizeof plain);
    memset(spread, 0x55, sizeof spread);
    MeasureText(5, "a b c", plain);
    MeasureJustified((Ptr)"a b c", 5, 10 << 16, (Ptr)spread, onlyStyleRun, one, one);
    short shrunk[16];
    memset(shrunk, 0x55, sizeof shrunk);
    MeasureJustified((Ptr)text, n, -2 * 65536, (Ptr)shrunk, onlyStyleRun, one, one);
    printf("no space ignores the slop %d, two spaces get %d %d, negative slop %d\n", ignored, spread[2] - plain[2],
           spread[5] - plain[5], shrunk[n] - locs[n]);

    Fixed portion_one = PortionLine((Ptr)"a b", 3, onlyStyleRun, one, one);
    Fixed portion_two = PortionLine((Ptr)"a b c", 5, onlyStyleRun, one, one);
    Fixed portion_none = PortionLine((Ptr)"abc", 3, onlyStyleRun, one, one);
    printf("portion positive %d, two spaces twice one %d, no spaces %d\n", portion_one > 0,
           portion_two == 2 * portion_one, (int)portion_none);

    erase();
    MoveTo(10, 25);
    DrawJustified((Ptr)text, n, 10 << 16, onlyStyleRun, one, one);
    Point pen = {0, 0};
    GetPen(&pen);
    int ink = 0, gray = 0;
    census(10 + locs[n] + 2, &ink, &gray);
    printf("draw justified advances by the justified width %d, ink past the plain end %d\n", pen.h - 10 == locs[n] + 10,
           ink > 0);

    printf("visible length %ld %ld %ld %ld %ld\n", VisibleLength((Ptr)"ABC  ", 5), VisibleLength((Ptr)"ABC", 3),
           VisibleLength((Ptr)"   ", 3), VisibleLength((Ptr)"A B", 3), VisibleLength((Ptr)"AB\t", 3));

    OffsetTable offsets;
    memset(&offsets, 0x55, sizeof offsets);
    HiliteText((Ptr)"Hello", 5, 3, 1, offsets);
    printf("hilite %d %d, second pair empty %d, third pair empty %d\n", offsets[0].offFirst, offsets[0].offSecond,
           offsets[1].offFirst == offsets[1].offSecond, offsets[2].offFirst == offsets[2].offSecond);

    Boolean mixed[4] = {false, false, true, true}, roman[4] = {false, false, false, false};
    order_line("format order left to right", 0, 3, false, mixed);
    order_line("format order right to left", 0, 3, true, mixed);
    order_line("format order all roman", 0, 3, false, roman);
    order_line("format order from run 1", 1, 3, false, mixed);
    StyleRunDirectionUPP upp = NewStyleRunDirectionUPP(direction);
    printf("direction upp is the routine %d, invoke %d %d\n", upp == (StyleRunDirectionUPP)direction,
           upp ? InvokeStyleRunDirectionUPP(2, mixed, upp) : -1, upp ? InvokeStyleRunDirectionUPP(0, mixed, upp) : -1);
    if (upp) DisposeStyleRunDirectionUPP(upp);

    FontInfo info;
    GetFontInfo(&info);
    Rect box, low, none;
    SetRect(&box, 99, 99, 99, 99);
    SetRect(&low, 99, 99, 99, 99);
    SetRect(&none, 99, 99, 99, 99);
    QDTextBounds(1, "H", &box);
    QDTextBounds(2, "Hg", &low);
    QDTextBounds(0, "", &none);
    printf("text bounds above the baseline %d, within the ascent %d, on the baseline %d, within the advance %d, "
           "descender %d, empty %d %d %d %d\n",
           box.top < 0, -box.top <= info.ascent, box.bottom >= 0 && box.bottom <= 1,
           box.left >= -1 && box.left < box.right && box.right <= CharWidth('H') + 1,
           low.bottom > 0 && low.bottom <= info.descent + 1, none.top, none.left, none.bottom, none.right);

    Str255 hello;
    pstr(hello, "Hello");
    MoveTo(10, 25);
    Point scale = {1, 1};
    stdtext(5, "Hello", &scale, &scale);
    GetPen(&pen);
    printf("stdtext advance %d, text flags agree %d\n", pen.h - 10 == StringWidth(hello),
           SwapQDTextFlags(kQDDontChangeFlags) == QDSwapTextFlags(kQDDontChangeFlags));

    SInt16 minimum = -1;
    Boolean enabled = IsAntiAliasedTextEnabled(&minimum);
    printf("antialiasing default %d minimum %d\n", enabled, minimum);
    erase();
    MoveTo(10, 25);
    DrawString(hello);
    int smooth_ink = 0, smooth_gray = 0;
    census(0, &smooth_ink, &smooth_gray);
    OSStatus off_err = SetAntiAliasedTextEnabled(false, 0);
    minimum = -1;
    Boolean off = IsAntiAliasedTextEnabled(&minimum);
    erase();
    MoveTo(10, 25);
    DrawString(hello);
    int hard_ink = 0, hard_gray = 0;
    census(0, &hard_ink, &hard_gray);
    printf("antialiased text has gray %d; off: status %d enabled %d ink %d gray %d\n", smooth_gray > 0, (int)off_err, off,
           hard_ink > 0, hard_gray);
    SetAntiAliasedTextEnabled(true, 20);
    minimum = -1;
    Boolean on = IsAntiAliasedTextEnabled(&minimum);
    erase();
    MoveTo(10, 25);
    DrawString(hello);
    int small_ink = 0, small_gray = 0;
    census(0, &small_ink, &small_gray);
    TextSize(24);
    erase();
    MoveTo(10, 30);
    DrawString(hello);
    int big_ink = 0, big_gray = 0;
    census(0, &big_ink, &big_gray);
    TextSize(12);
    SetAntiAliasedTextEnabled(true, 0);
    printf("minimum 20: enabled %d minimum %d, 12 point gray %d, 24 point gray %d\n", on, minimum, small_gray,
           big_gray > 0);

    short space = CharWidth(' '), letter = CharWidth('a');
    Str255 ab;
    pstr(ab, "a b");
    short ab_width = StringWidth(ab);
    CharExtra(2 << 16);
    printf("char extra: space unchanged %d, letter +2 %d, string +4 %d\n", CharWidth(' ') == space,
           CharWidth('a') == letter + 2, StringWidth(ab) == ab_width + 4);
    CharExtra(0);

    Fixed advances[3] = {0x1234, 0x1234, 0x1234};
    Rect glyphs[3];
    memset(glyphs, 0, sizeof glyphs);
    short y_max = 0, y_min = 0;
    OutlineMetrics(3, "HiW", one, one, &y_max, &y_min, advances, NULL, glyphs);
    int integral = 1, same = 1;
    for (int i = 0; i < 3; ++i) {
        if (advances[i] & 0xFFFF) integral = 0;
        if ((advances[i] >> 16) != CharWidth("HiW"[i])) same = 0;
    }
    printf("outline advances integral %d, equal to CharWidth %d, bounds y up %d\n", integral, same,
           glyphs[0].top > 0 && glyphs[0].top > glyphs[0].bottom);
    return 0;
}
