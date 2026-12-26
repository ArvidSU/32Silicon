// sdk: 10.6
/* QuickDraw phase 2: CopyBits, CopyMask, CopyDeepMask, ScrollRect, SeedFill, CalcMask.
   docs/specs/quickdraw.md, "Phase 2". Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 3 CopyBits ("the resulting image is
     always clipped to this mask region and to the boundary rectangle of the destination bitmap.
     If the destination bitmap is the current graphics port's bitmap, it's also clipped to the
     intersection of the graphics port's clipping region and visible region"), CopyMask and
     CopyDeepMask ("(1 - mask) x source + (mask) x destination" per colour component; a 1-bit
     mask copies where its bits are 1), SeedFill and CalcMask (masks of 1's where paint flows
     from the seed, or cannot flow from the edges), GetPixel.
   - ch. 2 ScrollRect (pixels shift by dh, dv inside r; the vacated area is filled with the
     background pattern and becomes the update region).
   - ch. 4 Figure 4-6 (a 16-bit pixel holds the high 5 bits of each component) and "Dithering"
     (shrinking on direct devices averages, so uniform blocks keep their colour).
   Scaled copies are checked only at pixels well inside each scaled source pixel. */
#include <Carbon/Carbon.h>
#include "qd_check.h"

static void copy(GWorldPtr src, GWorldPtr dst, const Rect *s, const Rect *d, short mode, RgnHandle mask)
{
    CopyBits(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(dst), s, d, mode, mask);
}

static void bits_rows(const char *label, const unsigned char *bits, int rows)
{
    printf("%s", label);
    for (int y = 0; y < rows; ++y) printf(" %02x%02x", bits[2 * y], bits[2 * y + 1]);
    printf("\n");
}

int main(void)
{
    GWorldPtr src = qd_world(4, 4, 32), dst = qd_world(12, 12, 32), big = qd_world(8, 8, 32), tiny = qd_world(2, 2, 32);
    GWorldPtr deep16 = qd_world(4, 1, 16), indexed = qd_world(4, 1, 8), back = qd_world(4, 1, 32);
    if (!src || !dst || !big || !tiny || !deep16 || !indexed || !back) {
        printf("no gworld\n");
        return 0;
    }
    static const unsigned long colors[4][4] = {{0xFF0000, 0x00FF00, 0x0000FF, 0x000000},
                                              {0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF},
                                              {0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00},
                                              {0x0000FF, 0x000000, 0xFFFFFF, 0xFF0000}};
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) qd_set(src, x, y, colors[y][x]);
    SetGWorld(dst, NULL);
    Rect all, s, d;
    SetRect(&all, 0, 0, 12, 12);
    EraseRect(&all);
    SetRect(&s, 0, 0, 4, 4);
    SetRect(&d, 1, 1, 5, 5);
    copy(src, dst, &s, &d, srcCopy, NULL);
    RgnHandle mask = NewRgn();
    SetRectRgn(mask, 7, 2, 9, 4);
    SetRect(&d, 6, 1, 10, 5);
    copy(src, dst, &s, &d, srcCopy, mask);
    RgnHandle clip = NewRgn(), wide = NewRgn();
    GetClip(wide);
    SetRectRgn(clip, 1, 7, 3, 11);
    SetClip(clip);
    SetRect(&d, 0, 7, 4, 11);
    copy(src, dst, &s, &d, srcCopy, NULL);
    SetGWorld(src, NULL);
    SetRect(&d, 8, 7, 12, 11);
    copy(src, dst, &s, &d, srcCopy, NULL);
    SetGWorld(dst, NULL);
    SetClip(wide);
    qd_rows("copy", dst, 0, 0, 12, 12);
    printf("GetPixel black %d white %d\n", GetPixel(4, 1), GetPixel(0, 0));

    SetGWorld(big, NULL);
    qd_set(tiny, 0, 0, 0xFF0000);
    qd_set(tiny, 1, 0, 0x00FF00);
    qd_set(tiny, 0, 1, 0x0000FF);
    qd_set(tiny, 1, 1, 0x000000);
    SetRect(&s, 0, 0, 2, 2);
    SetRect(&d, 0, 0, 8, 8);
    copy(tiny, big, &s, &d, srcCopy, NULL);
    static const short inner[][2] = {{1, 1}, {2, 2}, {5, 1}, {6, 2}, {1, 5}, {2, 6}, {5, 5}, {6, 6}};
    printf("stretched");
    for (int k = 0; k < 8; ++k) printf(" %c", qd_char(qd_rgb(big, inner[k][0], inner[k][1])));
    printf("\n");
    qd_fill(tiny, 0xFFFFFF);
    SetGWorld(tiny, NULL);
    copy(big, tiny, &d, &s, srcCopy, NULL);
    qd_rows("shrunk", tiny, 0, 0, 2, 2);

    qd_set(back, 0, 0, 0xFF0000);
    qd_set(back, 1, 0, 0x00FF00);
    qd_set(back, 2, 0, 0x0000FF);
    qd_set(back, 3, 0, 0xFFFFFF);
    SetGWorld(deep16, NULL);
    SetRect(&s, 0, 0, 4, 1);
    copy(back, deep16, &s, &s, srcCopy, NULL);
    printf("to 16-bit");
    for (int x = 0; x < 4; ++x) printf(" %02x%02x", qd_pixel(deep16, x, 0)[0], qd_pixel(deep16, x, 0)[1]);
    printf("\n");
    qd_set(back, 0, 0, 0x000000);
    SetGWorld(indexed, NULL);
    copy(back, indexed, &s, &s, srcCopy, NULL);
    qd_fill(back, 0x00FF00);
    SetGWorld(back, NULL);
    copy(indexed, back, &s, &s, srcCopy, NULL);
    printf("through 8-bit black %c white %c\n", qd_char(qd_rgb(back, 0, 0)), qd_char(qd_rgb(back, 3, 0)));

    SetGWorld(dst, NULL);
    EraseRect(&all);
    for (int x = 0; x < 4; ++x) qd_set(src, x, 0, 0x0000FF);
    static unsigned char checker[] = {0xA0, 0x00, 0x50, 0x00, 0xA0, 0x00, 0x50, 0x00};
    BitMap one;
    one.baseAddr = (Ptr)checker;
    one.rowBytes = 2;
    SetRect(&one.bounds, 0, 0, 16, 4);
    SetRect(&s, 0, 0, 4, 1);
    Rect m;
    SetRect(&m, 0, 0, 4, 1);
    SetRect(&d, 0, 0, 4, 1);
    CopyMask(GetPortBitMapForCopyBits(src), &one, GetPortBitMapForCopyBits(dst), &s, &m, &d);
    SetRect(&m, 0, 1, 4, 2);
    SetRect(&d, 0, 1, 4, 2);
    CopyMask(GetPortBitMapForCopyBits(src), &one, GetPortBitMapForCopyBits(dst), &s, &m, &d);
    GWorldPtr maskworld = qd_world(4, 1, 32);
    if (maskworld) {
        qd_set(maskworld, 0, 0, 0x000000);
        qd_set(maskworld, 1, 0, 0xFFFFFF);
        qd_set(maskworld, 2, 0, 0xFF0000);
        qd_set(maskworld, 3, 0, 0x000000);
        SetRect(&m, 0, 0, 4, 1);
        SetRect(&d, 0, 2, 4, 3);
        CopyMask(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(maskworld), GetPortBitMapForCopyBits(dst), &s,
                 &m, &d);
        SetRect(&d, 0, 3, 4, 4);
        SetRectRgn(mask, 1, 3, 4, 4);
        CopyDeepMask(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(maskworld), GetPortBitMapForCopyBits(dst),
                     &s, &m, &d, srcCopy, mask);
    }
    qd_rows("masked", dst, 0, 0, 4, 4);

    EraseRect(&all);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 8; ++x) qd_set(dst, x, y, colors[0][x % 4]);
    RgnHandle update = NewRgn();
    SetRect(&s, 0, 0, 8, 4);
    ScrollRect(&s, 2, 1, update);
    qd_rows("scrolled", dst, 0, 0, 9, 5);
    Rect ub = {0, 0, 0, 0};
    GetRegionBounds(update, &ub);
    Point p1 = {2, 1}, p2 = {2, 5}, p3 = {0, 5};
    printf("update bbox %d %d %d %d at 1,2 %d 5,2 %d 5,0 %d\n", ub.top, ub.left, ub.bottom, ub.right, PtInRgn(p1, update),
           PtInRgn(p2, update), PtInRgn(p3, update));

    static unsigned char box[] = {0x00, 0x00, 0x3C, 0x00, 0x24, 0x00, 0x3C, 0x00, 0x00, 0x00};
    unsigned char out[10];
    memset(out, 0x55, sizeof out);
    SeedFill(box, out, 2, 2, 5, 1, 3, 2);
    bits_rows("SeedFill inside", out, 5);
    memset(out, 0x55, sizeof out);
    SeedFill(box, out, 2, 2, 5, 1, 0, 0);
    bits_rows("SeedFill outside", out, 5);
    memset(out, 0x55, sizeof out);
    CalcMask(box, out, 2, 2, 5, 1);
    bits_rows("CalcMask", out, 5);
    return 0;
}
