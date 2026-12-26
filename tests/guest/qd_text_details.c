// sdk: 10.6
/* Classic text as games use it: small sizes come from bitmaps, styles are synthesized, widths are whole pixels.
   Fonts used here ship with every Mac OS X. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

#include "qd_check.h"

static const unsigned char *pstr(const char *s)
{
    static Str255 buffers[4];
    static int next;
    unsigned char *out = buffers[next++ & 3];
    out[0] = (unsigned char)strlen(s);
    memcpy(out + 1, s, out[0]);
    return out;
}

static short font_id(const char *name)
{
    short id = 77;
    GetFNum(pstr(name), &id);
    return id;
}

static void style(short font, short size, short face, short mode)
{
    TextFont(font);
    TextSize(size);
    TextFace(face);
    TextMode(mode);
}

static void clear(GWorldPtr w)
{
    Rect r;
    GetPortBounds(w, &r);
    ForeColor(blackColor);
    BackColor(whiteColor);
    EraseRect(&r);
}

static void show(GWorldPtr w, const char *label, int across, int down)
{
    PixMapHandle pix = GetGWorldPixMap(w);
    printf("%s\n", label);
    for (int y = 0; y < down; ++y) {
        const unsigned char *row = (const unsigned char *)GetPixBaseAddr(pix) + y * GetPixRowBytes(pix);
        printf("  ");
        for (int x = 0; x < across; ++x) printf("%c", row[4 * x + 1] < 128 ? '#' : '.');
        printf("\n");
    }
}

static unsigned pixel(GWorldPtr w, int x, int y)
{
    PixMapHandle pix = GetGWorldPixMap(w);
    const unsigned char *p = (const unsigned char *)GetPixBaseAddr(pix) + y * GetPixRowBytes(pix) + 4 * x;
    return (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

int main(void)
{
    GWorldPtr w = qd_world(48, 16, 32);
    SetGWorld(w, NULL);
    short geneva = font_id("Geneva"), monaco = font_id("Monaco");
    printf("ids: geneva %d monaco %d helvetica %d courier %d symbol %d times %d\n", geneva, monaco, font_id("Helvetica"),
           font_id("Courier"), font_id("Symbol"), font_id("Times"));
    printf("no such font %d, new york %d, chicago %d, app font %d, system font is lucida grande %d, default size %d\n",
           font_id("No Such Font 32"), font_id("New York"), font_id("Chicago"), GetAppFont(),
           GetSysFont() == font_id("Lucida Grande"), GetDefFontSize());

    static const short faces[] = {normal, bold, italic, underline, outline, shadow};
    static const char *const names[] = {"plain", "bold", "italic", "underline", "outline", "shadow"};
    for (int k = 0; k < 6; ++k) {
        clear(w);
        style(faces[k] == italic ? monaco : geneva, 9, faces[k], srcOr);
        MoveTo(2, 11);
        const char *text = faces[k] == underline ? "1a1 1g1" : "Rag1";
        DrawString(pstr(text));
        Point pen;
        GetPen(&pen);
        char label[64];
        snprintf(label, sizeof label, "9 point %s: pen %d %d width %d", names[k], pen.h, pen.v, StringWidth(pstr(text)));
        show(w, label, 40, 15);
    }
    clear(w);
    style(monaco, 9, normal, srcOr);
    MoveTo(1, 11);
    DrawString(pstr("Qy7&"));
    show(w, "monaco 9", 28, 15);

    static const short modes[] = {srcCopy, srcOr, srcXor, srcBic, notSrcCopy, notSrcOr, notSrcXor, notSrcBic, blend, addPin,
                                  addOver, subPin, transparent, addMax, subOver, adMin};
    printf("modes on yellow, blue text on green:");
    for (int k = 0; k < 16; ++k) {
        RGBColor yellow = {0xFFFF, 0xFFFF, 0}, blue = {0, 0, 0xFFFF}, green = {0, 0xFFFF, 0};
        Rect r;
        GetPortBounds(w, &r);
        RGBBackColor(&yellow);
        EraseRect(&r);
        RGBForeColor(&blue);
        RGBBackColor(&green);
        style(geneva, 9, normal, modes[k]);
        MoveTo(2, 11);
        DrawChar('H');
        printf(" %d:%06x/%06x", modes[k], pixel(w, 3, 8), pixel(w, 5, 5));
    }
    printf("\n");

    static const short sizes[] = {0, 5, 9, 10, 12, 14, 18, 24, 36};
    for (int f = 0; f < 2; ++f) {
        printf("%s:", f ? "monaco" : "geneva");
        for (int k = 0; k < 9; ++k) {
            style(f ? monaco : geneva, sizes[k], normal, srcOr);
            FontInfo i;
            GetFontInfo(&i);
            printf(" %d(%d %d %d %d n%d)", sizes[k], i.ascent, i.descent, i.leading, i.widMax, CharWidth('n'));
        }
        printf("\n");
    }
    style(geneva, 12, normal, srcOr);
    int n = CharWidth('n');
    printf("wider by style:");
    for (int face = 1; face < 128; face <<= 1) {
        TextFace(face);
        printf(" %d:%d", face, CharWidth('n') - n);
    }
    TextFace(normal);
    printf("\ncontrol characters: 0 %d, 13 %d, 9 is a box %d\n", CharWidth(0), CharWidth(13), CharWidth(9) > 0);

    CharExtra(0x18000);
    printf("char extra 1.5: %d %d", StringWidth(pstr("n")) - n, StringWidth(pstr("nnnn")) - 4 * n);
    TextSize(12);
    printf(", same size keeps it %d", StringWidth(pstr("nnnn")) - 4 * n);
    TextSize(18);
    TextSize(12);
    printf(", another size drops it %d\n", StringWidth(pstr("nnnn")) - 4 * n);
    SpaceExtra(0x28000);
    printf("space extra 2.5: %d %d\n", StringWidth(pstr("n n")) - 2 * n - CharWidth(' '), CharWidth(' '));
    SpaceExtra(0);

    Point numer = {2, 3}, denom = {1, 1};
    FontInfo info;
    int width = StdTxMeas(4, "nnnn", &numer, &denom, &info);
    printf("scaled 3 across 2 down: width %d of %d, numer %d %d denom %d %d, ascent %d\n", width, 4 * n, numer.v, numer.h,
           denom.v, denom.h, info.ascent);

    FMetricRec metrics;
    memset(&metrics, 0, sizeof metrics);
    FontMetrics(&metrics);
    printf("font metrics %x %x %x %x, table %d\n", (int)metrics.ascent, (int)metrics.descent, (int)metrics.leading,
           (int)metrics.widMax, metrics.wTabHandle != NULL);
    FMInput in = {geneva, 12, bold | underline | shadow, true, 0, {1, 1}, {1, 1}};
    FMOutPtr out = FMSwapFont(&in);
    printf("swap font: bold %d italic %d underline %d %d %d shadow %d extra %d style %d scale %d %d\n", out->boldPixels,
           out->italicPixels, out->ulOffset, out->ulShadow, out->ulThick, out->shadowPixels, out->extra, out->curStyle,
           out->numer.h, out->denom.h);
    DisposeGWorld(w);
    return 0;
}
