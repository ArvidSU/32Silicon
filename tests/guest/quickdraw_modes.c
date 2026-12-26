// sdk: 10.6
/* QuickDraw phase 1: colours and transfer modes on direct (32- and 16-bit) pixels.
   docs/specs/quickdraw.md, "Phase 1". Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 4 "Color QuickDraw": Figures 4-5 to 4-8
     (an RGBColor becomes a 32-bit pixel by its high 8 bits per component and a 16-bit pixel by its
     high 5 bits; pixels expand back by doubling the byte, or by three copies of the 5 bits plus
     the top bit); Table 4-4 (the QDColors values that ForeColor/BackColor/GetForeColor use);
     "Boolean Transfer Modes With Color Pixels" and Table 4-1 (pattern modes use the foreground
     colour for black pattern bits and the background colour for white ones; source modes
     colorize with the foreground and background colours); "Arithmetic Transfer Modes" (blend,
     addPin, addOver, subPin, addMax, adMin, transparent) and "Highlighting" (hilite exchanges the
     background and highlight colours where the source or pattern is black; clearing the bit
     BitClr(&HiliteMode, pHiliteBit) clears, 0x80, makes the next InvertRect highlight, and QuickDraw sets the bit again after it);
     Table 4-3 (a new colour port's rgbOpColor is black).
   - ch. 3 PenMode (the eight pattern modes), CopyBits (the source modes).
   Only results the formulas pin exactly are printed: source components of 0 or 255, weights of
   0 and 65535, sums that do not wrap. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static GWorldPtr strip;

static void prefill(GWorldPtr gw, int w, int y, unsigned long rgb)
{
    for (int x = 0; x < w; ++x) qd_set(gw, x, y, rgb);
}

static void row_chars(const char *label, GWorldPtr gw, int y, int w)
{
    printf("%s ", label);
    for (int x = 0; x < w; ++x) putchar(qd_char(qd_rgb(gw, x, y)));
    putchar('\n');
}

static void copy_strip(GWorldPtr dst, int y, int w, short mode)
{
    Rect s, d;
    SetRect(&s, 0, 0, w, 1);
    SetRect(&d, 0, y, w, y + 1);
    CopyBits(GetPortBitMapForCopyBits(strip), GetPortBitMapForCopyBits(dst), &s, &d, mode, NULL);
}

static void rgb_line(const char *label, const RGBColor *c)
{
    printf("%s %04x %04x %04x\n", label, c->red, c->green, c->blue);
}

int main(void)
{
    GWorldPtr gw = qd_world(8, 24, 32);
    GWorldPtr deep16 = qd_world(4, 2, 16);
    strip = qd_world(8, 1, 32);
    if (!gw || !deep16 || !strip) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(gw, NULL);
    RGBColor c;

    static const struct {
        short value;
        const char *name;
    } classic[] = {{blackColor, "black"}, {whiteColor, "white"}, {redColor, "red"}, {greenColor, "green"},
                   {blueColor, "blue"}, {cyanColor, "cyan"}, {magentaColor, "magenta"}, {yellowColor, "yellow"}};
    for (int k = 0; k < 8; ++k) {
        char label[32];
        ForeColor(classic[k].value);
        GetForeColor(&c);
        snprintf(label, sizeof label, "ForeColor %s", classic[k].name);
        rgb_line(label, &c);
    }
    BackColor(blueColor);
    GetBackColor(&c);
    rgb_line("BackColor blue", &c);

    qd_fore(0x3206, 0x9038, 0x013D);
    Rect r;
    SetRect(&r, 0, 0, 1, 1);
    PaintRect(&r);
    unsigned char *p = qd_pixel(gw, 0, 0);
    printf("32-bit pixel %02x %02x %02x\n", p[1], p[2], p[3]);
    qd_color(&c, 0, 0, 0);
    GetCPixel(0, 0, &c);
    rgb_line("GetCPixel 32-bit", &c);
    SetGWorld(deep16, NULL);
    qd_fore(0x3206, 0x9038, 0x013D);
    PaintRect(&r);
    p = qd_pixel(deep16, 0, 0);
    printf("16-bit pixel %02x %02x\n", p[0], p[1]);
    qd_color(&c, 0, 0, 0);
    GetCPixel(0, 0, &c);
    rgb_line("GetCPixel 16-bit", &c);
    qd_color(&c, 0xFFFF, 0, 0);
    SetCPixel(1, 0, &c);
    p = qd_pixel(deep16, 1, 0);
    printf("SetCPixel red 16-bit %02x %02x\n", p[0], p[1]);

    SetGWorld(gw, NULL);
    Pattern stripes = {{0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0}};
    static const struct {
        short mode;
        const char *name;
    } pattern_modes[] = {{patCopy, "patCopy"}, {patOr, "patOr"}, {patXor, "patXor"}, {patBic, "patBic"},
                         {notPatCopy, "notPatCopy"}, {notPatOr, "notPatOr"}, {notPatXor, "notPatXor"},
                         {notPatBic, "notPatBic"}};
    qd_fore(0xFFFF, 0, 0);
    qd_back(0, 0, 0xFFFF);
    PenPat(&stripes);
    for (int k = 0; k < 8; ++k) {
        prefill(gw, 8, k, 0x00FF00);
        PenMode(pattern_modes[k].mode);
        SetRect(&r, 0, k, 8, k + 1);
        PaintRect(&r);
        row_chars(pattern_modes[k].name, gw, k, 8);
    }
    PenNormal();

    qd_set(strip, 0, 0, 0x000000);
    qd_set(strip, 1, 0, 0xFFFFFF);
    qd_set(strip, 2, 0, 0x000000);
    qd_set(strip, 3, 0, 0xFFFFFF);
    static const struct {
        short mode;
        const char *name;
    } source_modes[] = {{srcCopy, "srcCopy"}, {srcOr, "srcOr"}, {srcXor, "srcXor"}, {srcBic, "srcBic"},
                        {notSrcCopy, "notSrcCopy"}, {notSrcOr, "notSrcOr"}, {notSrcXor, "notSrcXor"},
                        {notSrcBic, "notSrcBic"}};
    for (int k = 0; k < 8; ++k) {
        prefill(gw, 4, 8 + k, 0x00FF00);
        copy_strip(gw, 8 + k, 4, source_modes[k].mode);
        row_chars(source_modes[k].name, gw, 8 + k, 4);
    }
    qd_fore(0, 0, 0);
    qd_back(0xFFFF, 0xFFFF, 0xFFFF);
    prefill(gw, 4, 16, 0x00FF00);
    copy_strip(gw, 16, 4, srcCopy);
    row_chars("srcCopy black on white", gw, 16, 4);
    qd_fore(0, 0xFFFF, 0);
    qd_back(0xFFFF, 0, 0);
    qd_set(strip, 2, 0, 0xFF0000);
    qd_set(strip, 3, 0, 0x0000FF);
    prefill(gw, 4, 16, 0xFFFFFF);
    copy_strip(gw, 16, 4, srcCopy);
    row_chars("srcCopy colorized black white red blue", gw, 16, 4);
    qd_fore(0, 0, 0);
    qd_back(0xFFFF, 0xFFFF, 0xFFFF);

    struct {
        short mode;
        const char *name;
        unsigned long src, dst;
        int op;
        unsigned short opr, opg, opb;
    } arith[] = {
        {blend, "blend default", 0x102030, 0xA0B0C0, 0, 0, 0, 0},
        {blend, "blend FFFF 0000 8000", 0x102040, 0xA0B040, 1, 0xFFFF, 0, 0x8000},
        {addPin, "addPin white", 0x4080C0, 0x309050, 1, 0xFFFF, 0xFFFF, 0xFFFF},
        {addPin, "addPin 6000 FFFF FFFF", 0x4080C0, 0x309050, 1, 0x6000, 0xFFFF, 0xFFFF},
        {addOver, "addOver", 0x401020, 0x302010, 0, 0, 0, 0},
        {subPin, "subPin 2000", 0x556677, 0x556677, 1, 0x2000, 0x2000, 0x2000},
        {subOver, "subOver", 0x556677, 0x556677, 0, 0, 0, 0},
        {addMax, "addMax", 0x1080F0, 0x2070F0, 0, 0, 0, 0},
        {adMin, "adMin", 0x1080F0, 0x2070F0, 0, 0, 0, 0},
    };
    for (unsigned k = 0; k < sizeof arith / sizeof arith[0]; ++k) {
        if (arith[k].op) {
            qd_color(&c, arith[k].opr, arith[k].opg, arith[k].opb);
            OpColor(&c);
        }
        qd_set(strip, 0, 0, arith[k].src);
        qd_set(gw, 0, 17, arith[k].dst);
        copy_strip(gw, 17, 1, arith[k].mode);
        printf("%s %06lx\n", arith[k].name, qd_rgb(gw, 0, 17));
    }
    qd_color(&c, 0, 0, 0);
    GetPortOpColor(gw, &c);
    rgb_line("port op color", &c);

    qd_set(strip, 0, 0, 0xFFFFFF);
    qd_set(strip, 1, 0, 0xFF0000);
    qd_set(strip, 2, 0, 0xFFFFFF);
    qd_set(strip, 3, 0, 0x0000FF);
    prefill(gw, 4, 18, 0x00FF00);
    copy_strip(gw, 18, 4, transparent);
    row_chars("transparent", gw, 18, 4);

    qd_color(&c, 0xFFFF, 0xFFFF, 0);
    HiliteColor(&c);
    qd_color(&c, 0, 0, 0);
    GetPortHiliteColor(gw, &c);
    rgb_line("port hilite color", &c);
    for (int x = 0; x < 3; ++x) qd_set(strip, x, 0, 0x000000);
    qd_set(strip, 3, 0, 0xFFFFFF);
    qd_set(gw, 0, 19, 0xFFFFFF);
    qd_set(gw, 1, 19, 0xFFFF00);
    qd_set(gw, 2, 19, 0x00FF00);
    qd_set(gw, 3, 19, 0xFFFFFF);
    copy_strip(gw, 19, 4, hilite);
    row_chars("CopyBits hilite", gw, 19, 4);

    qd_set(gw, 0, 20, 0xFFFFFF);
    qd_set(gw, 1, 20, 0xFFFF00);
    qd_set(gw, 2, 20, 0x00FF00);
    qd_set(gw, 3, 20, 0x000000);
    printf("hilite bit before %d\n", (LMGetHiliteMode() & 0x80) != 0);
    LMSetHiliteMode(LMGetHiliteMode() & 0x7F);
    SetRect(&r, 0, 20, 4, 21);
    InvertRect(&r);
    row_chars("InvertRect highlighted", gw, 20, 4);
    printf("hilite bit after %d\n", (LMGetHiliteMode() & 0x80) != 0);
    InvertRect(&r);
    row_chars("InvertRect plain", gw, 20, 4);
    return 0;
}
