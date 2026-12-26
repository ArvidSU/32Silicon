// sdk: 10.6
/* What programs read or see of worlds, tables and transfers beyond what the documentation says.
   Expected output is what Mac OS X 10.7.5 printed. */
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>
#include "qd_check.h"

static GWorldPtr world(int depth, int width, int height, CTabHandle table)
{
    Rect r = {0, 0, (short)height, (short)width};
    GWorldPtr gw = NULL;
    if (NewGWorld(&gw, (short)depth, &r, table, NULL, 0)) return NULL;
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static unsigned char *row_of(GWorldPtr gw, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    return (unsigned char *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm);
}

static void put(GWorldPtr gw, int x, int y, unsigned long argb)
{
    unsigned char *p = row_of(gw, y) + 4 * x;
    for (int k = 0; k < 4; ++k) p[k] = (unsigned char)(argb >> (24 - 8 * k));
}

static void raw(const char *label, GWorldPtr gw, int y, int n)
{
    int bytes = (*GetGWorldPixMap(gw))->pixelSize / 8;
    unsigned char *p = row_of(gw, y);
    printf("%s", label);
    for (int x = 0; x < n; ++x) {
        printf(" ");
        for (int k = 0; k < bytes; ++k) printf("%02x", *p++);
    }
    printf("\n");
}

static void color(void (*set)(const RGBColor *), int r, int g, int b)
{
    RGBColor c = {(unsigned short)r, (unsigned short)g, (unsigned short)b};
    set(&c);
}

static void row_bytes(void)
{
    static const int widths[] = {1, 4, 5, 8, 16, 100, 320, 640, 1024, 4000};
    for (int depth = 1; depth <= 32; depth *= 2) {
        printf("row bytes at depth %d", depth);
        for (int k = 0; k < 10; ++k) {
            GWorldPtr gw = world(depth, widths[k], 1, NULL);
            printf(" %d:%ld", widths[k], gw ? (long)GetPixRowBytes(GetGWorldPixMap(gw)) : -1L);
            if (gw) DisposeGWorld(gw);
        }
        printf("\n");
    }
    static const OSType formats[] = {k32BGRAPixelFormat, k32ARGBPixelFormat, k24BGRPixelFormat, k16LE555PixelFormat};
    for (int f = 0; f < 4; ++f) {
        printf("row bytes of %08lx", (unsigned long)formats[f]);
        for (int k = 0; k < 9; ++k) {
            Rect r = {0, 0, 1, (short)widths[k]};
            GWorldPtr gw = NULL;
            QTNewGWorld(&gw, formats[f], &r, NULL, NULL, 0);
            printf(" %d:%ld", widths[k], gw ? (long)GetPixRowBytes(GetGWorldPixMap(gw)) : -1L);
            if (gw) DisposeGWorld(gw);
        }
        printf("\n");
    }
}

static void depths(void)
{
    static const int all[] = {0, 1, 2, 3, 4, 8, 15, 16, 24, 32, 33, 34, 36, 40};
    Rect r = {0, 0, 2, 2}, empty = {0, 0, 0, 2};
    for (int k = 0; k < 14; ++k) {
        GWorldPtr gw = (GWorldPtr)4;
        OSErr err = NewGWorld(&gw, (short)all[k], &r, NULL, NULL, 0);
        printf("depth %d err %d", all[k], err);
        if (gw) {
            PixMapPtr p = *GetGWorldPixMap(gw);
            printf(" size %d format %lx seed %ld entries %d", p->pixelSize, (unsigned long)p->pixelFormat,
                   (long)(*p->pmTable)->ctSeed, (*p->pmTable)->ctSize + 1);
            DisposeGWorld(gw);
        }
        printf("\n");
    }
    GWorldPtr gw = (GWorldPtr)4;
    OSErr err = NewGWorld(&gw, 32, &empty, NULL, NULL, 0);
    printf("empty bounds err %d world %d QDError %d\n", err, gw != NULL, QDError());
}

static void tables(void)
{
    static const int ids[] = {1, 2, 4, 8, 34, 36, 40};
    for (int k = 0; k < 7; ++k) {
        CTabHandle t = GetCTable((short)ids[k]);
        int n = (*t)->ctSize + 1;
        printf("table %d seed %ld flags %04x entries %d values %d %d:", ids[k], (long)(*t)->ctSeed,
               (unsigned short)(*t)->ctFlags, n, (*t)->ctTable[1].value, (*t)->ctTable[n - 1].value);
        for (int j = 0; j < n && j < 16; ++j)
            printf(" %04x%04x%04x", (*t)->ctTable[j].rgb.red, (*t)->ctTable[j].rgb.green, (*t)->ctTable[j].rgb.blue);
        printf("\n");
        DisposeCTable(t);
    }
    GWorldPtr gw = world(8, 8, 1, NULL);
    SetGWorld(gw, NULL);
    static const unsigned long colors[] = {0x3A7BCD, 0x808080, 0xFF8000, 0x123456, 0xCCCCCC, 0x7F0001, 0x00EE00, 0xFEFEFE};
    for (int x = 0; x < 8; ++x) {
        RGBColor c = {(unsigned short)((colors[x] >> 16) * 257), (unsigned short)((colors[x] >> 8 & 255) * 257),
                      (unsigned short)((colors[x] & 255) * 257)};
        SetCPixel(x, 0, &c);
        printf("%06lx is index %ld\n", colors[x], (long)Color2Index(&c));
    }
    raw("painted indexes", gw, 0, 8);

    CTabHandle mine = (CTabHandle)NewHandleClear(8 + 4 * sizeof(ColorSpec));
    (*mine)->ctSeed = GetCTSeed();
    (*mine)->ctSize = 3;
    for (int k = 0; k < 4; ++k) (*mine)->ctTable[k].rgb.red = (unsigned short)(k * 0x5555);
    GWorldPtr own = world(8, 4, 1, mine);
    SetGWorld(own, NULL);
    for (int x = 0; x < 4; ++x) row_of(own, 0)[x] = (unsigned char)x;
    printf("a world's table is indexed by place:");
    for (int x = 0; x < 4; ++x) {
        RGBColor c;
        GetCPixel(x, 0, &c);
        printf(" %04x", c.red);
    }
    printf("\n");
    GWorldPtr direct = world(32, 4, 1, NULL);
    SetGWorld(direct, NULL);
    Rect four = {0, 0, 1, 4};
    CopyBits(GetPortBitMapForCopyBits(own), GetPortBitMapForCopyBits(direct), &four, &four, srcCopy, NULL);
    raw("copied to 32 bits", direct, 0, 4);
    SetGWorld(gw, NULL);
    CopyBits(GetPortBitMapForCopyBits(own), GetPortBitMapForCopyBits(gw), &four, &four, srcCopy, NULL);
    raw("copied to another table", gw, 0, 4);
}

static void transfers(void)
{
    static const unsigned long from[] = {0x00FFFFFF, 0x40000000, 0x80FF8000, 0xFF123456};
    GWorldPtr src = world(32, 4, 1, NULL), dst = world(32, 6, 1, NULL);
    Rect four = {0, 0, 1, 4};
    SetGWorld(dst, NULL);
    for (int x = 0; x < 4; ++x) put(src, x, 0, from[x]);
    static const int modes[] = {srcCopy, srcOr, srcXor, srcBic, notSrcCopy, notSrcOr, notSrcXor, notSrcBic, 256, 258};
    for (int m = 0; m < 10; ++m) {
        char label[32];
        for (int x = 0; x < 6; ++x) put(dst, x, 0, 0x20A0B0C0);
        CopyBits(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(dst), &four, &four, (short)modes[m], NULL);
        sprintf(label, "mode %d", modes[m]);
        raw(label, dst, 0, 5);
    }
    static const int arithmetic[] = {blend, addPin, addOver, subPin, transparent, addMax, subOver, adMin};
    color(OpColor, 0x8000, 0x4000, 0xFFFF);
    for (int m = 0; m < 8; ++m) {
        char label[32];
        for (int x = 0; x < 6; ++x) put(dst, x, 0, 0x20A0B0C0);
        CopyBits(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(dst), &four, &four, (short)arithmetic[m], NULL);
        sprintf(label, "mode %d", arithmetic[m]);
        raw(label, dst, 0, 5);
    }
    for (int x = 0; x < 6; ++x) put(dst, x, 0, 0x20A0B0C0);
    Rect clip = {0, 1, 1, 3}, painted = {0, 0, 1, 5};
    ClipRect(&clip);
    PaintRect(&painted);
    raw("painted through a clip", dst, 0, 5);
    GWorldPtr mask = world(32, 4, 1, NULL);
    for (int x = 0; x < 4; ++x) put(mask, x, 0, (unsigned long)x * 0x404040);
    for (int x = 0; x < 6; ++x) put(dst, x, 0, 0x20A0B0C0);
    CopyDeepMask(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(mask), GetPortBitMapForCopyBits(dst), &four, &four,
                 &four, srcCopy, NULL);
    raw("deep mask through a clip", dst, 0, 5);
    SetRect(&clip, 0, 0, 6, 1);
    ClipRect(&clip);
    for (int x = 0; x < 6; ++x) put(dst, x, 0, 0x20A0B0C0);
    CopyDeepMask(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(mask), GetPortBitMapForCopyBits(dst), &four, &four,
                 &four, srcCopy, NULL);
    raw("deep mask", dst, 0, 5);
}

static void overlaps(void)
{
    static const Rect from[] = {{0, 0, 4, 6}, {2, 0, 6, 6}, {0, 0, 6, 4}, {0, 2, 6, 6}};
    static const Rect to[] = {{2, 0, 6, 6}, {0, 0, 4, 6}, {0, 2, 6, 6}, {0, 0, 6, 4}};
    static const char *const names[] = {"down", "up", "right", "left"};
    GWorldPtr gw = world(32, 6, 6, NULL);
    SetGWorld(gw, NULL);
    for (int k = 0; k < 8; ++k) {
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 6; ++x) put(gw, x, y, (unsigned long)(x + 2 * y));
        CopyBits(GetPortBitMapForCopyBits(gw), GetPortBitMapForCopyBits(gw), &from[k & 3], &to[k & 3], k < 4 ? srcCopy : srcXor,
                 NULL);
        printf("copy %s inside a world%s:", names[k & 3], k < 4 ? "" : ", srcXor");
        for (int y = 0; y < 6; ++y) {
            printf(" ");
            for (int x = 0; x < 6; ++x) printf("%x", row_of(gw, y)[4 * x + 3] & 15);
        }
        printf("\n");
    }
}

static void pens(void)
{
    GWorldPtr gw = world(32, 4, 1, NULL);
    SetGWorld(gw, NULL);
    Rect all = {0, 0, 1, 4};
    Pattern half = {{0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA}};
    color(RGBForeColor, 0xFFFF, 0, 0);
    color(RGBBackColor, 0, 0, 0xFFFF);
    color(OpColor, 0x8000, 0x8000, 0x8000);
    static const int modes[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 15, 32, 33, 36};
    PenPat(&half);
    for (int m = 0; m < 14; ++m) {
        char label[32];
        for (int x = 0; x < 4; ++x) put(gw, x, 0, 0x20A0B0C0);
        PenMode((short)modes[m]);
        PaintRect(&all);
        sprintf(label, "pen mode %d", modes[m]);
        raw(label, gw, 0, 4);
    }
    PenNormal();
    color(RGBForeColor, 0, 0, 0);
    color(RGBBackColor, 0xFFFF, 0xFFFF, 0xFFFF);
    color(HiliteColor, 0, 0xFFFF, 0);
    printf("hilite mode %02x\n", LMGetHiliteMode());
    for (int k = 0; k < 4; ++k) {
        for (int x = 0; x < 4; ++x) put(gw, x, 0, x & 1 ? 0x0000FF00 : 0x00FFFFFF);
        LMSetHiliteMode(LMGetHiliteMode() & 0x7F);
        if (k == 0) InvertRect(&all);
        if (k == 1) PenMode(patXor), PaintRect(&all), PenNormal();
        if (k == 2) {
            Rect other = {0, 3, 1, 4};
            PaintRect(&other);
            InvertRect(&all);
        }
        if (k == 3) PenMode(patXor), MoveTo(0, 0), LineTo(3, 0), PenNormal();
        raw(k == 0 ? "InvertRect" : k == 1 ? "patXor" : k == 2 ? "paint, then InvertRect" : "patXor line", gw, 0, 4);
        printf("hilite mode %02x\n", LMGetHiliteMode());
    }
}

static void updates(void)
{
    Rect small = {0, 0, 8, 8}, moved = {1, 1, 9, 9}, big = {0, 0, 16, 16}, none = {0, 0, 0, 0};
    GWorldPtr gw = NULL;
    NewGWorld(&gw, 32, &small, NULL, NULL, 0);
    printf("update same %lx", (unsigned long)UpdateGWorld(&gw, 32, &small, NULL, NULL, 0));
    printf(" moved %lx", (unsigned long)UpdateGWorld(&gw, 32, &moved, NULL, NULL, 0));
    printf(" bigger %lx", (unsigned long)UpdateGWorld(&gw, 32, &big, NULL, NULL, 0));
    printf(" clip %lx", (unsigned long)UpdateGWorld(&gw, 32, &small, NULL, NULL, clipPix));
    printf(" stretch %lx", (unsigned long)UpdateGWorld(&gw, 32, &big, NULL, NULL, stretchPix));
    printf(" 16 %lx", (unsigned long)UpdateGWorld(&gw, 16, &small, NULL, NULL, 0));
    printf(" 16 again %lx", (unsigned long)UpdateGWorld(&gw, 16, &small, NULL, NULL, 0));
    printf(" 0 %lx", (unsigned long)UpdateGWorld(&gw, 0, &small, NULL, NULL, 0));
    printf(" is %lx", (unsigned long)(*GetGWorldPixMap(gw))->pixelFormat);
    printf(" 8 %lx", (unsigned long)UpdateGWorld(&gw, 8, &small, NULL, NULL, 0));
    CTabHandle gray = GetCTable(40);
    printf(" gray %lx", (unsigned long)UpdateGWorld(&gw, 8, &small, gray, NULL, 0));
    printf(" again %lx", (unsigned long)UpdateGWorld(&gw, 8, &small, gray, NULL, 0));
    printf(" empty %lx\n", (unsigned long)UpdateGWorld(&gw, 8, &none, NULL, NULL, 0));
}

static void regions(void)
{
    RgnHandle a = NewRgn(), b = NewRgn();
    Handle flat = NewHandle(0);
    SetRectRgn(a, 1, 2, 30, 40);
    SetRectRgn(b, 10, 20, 50, 60);
    RgnToHandle(a, flat);
    printf("flat rectangle %ld:", (long)GetHandleSize(flat));
    for (int k = 0; k < GetHandleSize(flat); ++k) printf(" %02x", ((unsigned char *)*flat)[k]);
    UnionRgn(a, b, a);
    RgnToHandle(a, flat);
    printf("\nflat union %ld:", (long)GetHandleSize(flat));
    for (int k = 0; k < GetHandleSize(flat); ++k) printf(" %02x", ((unsigned char *)*flat)[k]);
    HandleToRgn(flat, b);
    printf("\nback the same %d\n", EqualRgn(a, b));
    Rect box;
    SetRectRgn(a, 5, 5, 5, 9);
    GetRegionBounds(a, &box);
    printf("empty %d keeps %d %d %d %d\n", EmptyRgn(a), box.left, box.top, box.right, box.bottom);
    SetRectRgn(a, -32768, 0, 32767, 10);
    OffsetRgn(a, 7, 3);
    GetRegionBounds(a, &box);
    printf("offset too far %d %d %d %d\n", box.left, box.top, box.right, box.bottom);
    OffsetRgn(a, 0, 3);
    GetRegionBounds(a, &box);
    printf("offset %d %d %d %d\n", box.left, box.top, box.right, box.bottom);
    GWorldPtr deep = world(8, 8, 8, NULL);
    printf("BitMapToRegion of 8 bits %d QDError %d\n",
           BitMapToRegion(a, (const BitMap *)*GetGWorldPixMap(deep)), QDError());
}

int main(void)
{
    row_bytes();
    depths();
    tables();
    transfers();
    overlaps();
    pens();
    updates();
    regions();
    return 0;
}
