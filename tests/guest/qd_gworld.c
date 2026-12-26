#include <stdio.h>
#include <string.h>
#include "qt_decls.h"

static unsigned char *pixel(PixMapHandle pm, int row, int column)
{
    return (unsigned char *)GetPixBaseAddr(pm) + row * GetPixRowBytes(pm) + column * 4;
}

static void rect_line(const char *label, const Rect *r)
{
    printf("%s %d %d %d %d\n", label, r->top, r->left, r->bottom, r->right);
}

int main(void)
{
    Rect small = {0, 0, 4, 8}, big = {0, 0, 8, 16};
    GWorldPtr argb = NULL, bgra = NULL, scaled = NULL;
    printf("new %d\n", QTNewGWorld(&argb, k32ARGBPixelFormat, &small, NULL, NULL, 0));
    PixMapHandle pm = GetGWorldPixMap(argb);
    printf("lock %d\n", LockPixels(pm));
    printf("row bytes %ld, flag %d, format %lx, size %d\n", (long)GetPixRowBytes(pm), ((*pm)->rowBytes & 0x8000) != 0,
           (unsigned long)(*pm)->pixelFormat, (*pm)->pixelSize);
    rect_line("pixmap bounds", &(*pm)->bounds);
    Rect bounds;
    rect_line("port bounds", GetPortBounds(argb, &bounds));
    for (int row = 0; row < 4; ++row) memset(pixel(pm, row, 0), 0, 4 * 8);

    for (int row = 1; row <= 2; ++row) {
        for (int column = 2; column <= 3; ++column) {
            unsigned char *p = pixel(pm, row, column);
            p[0] = 0xFF;
            p[1] = 0xFF;
            p[2] = 0x00;
            p[3] = 0x00;
        }
    }

    printf("new bgra %d\n", QTNewGWorld(&bgra, k32BGRAPixelFormat, &small, NULL, NULL, 0));
    PixMapHandle bpm = GetGWorldPixMap(bgra);
    LockPixels(bpm);
    CopyBits(GetPortBitMapForCopyBits(argb), GetPortBitMapForCopyBits(bgra), &small, &small, srcCopy, NULL);
    unsigned char *b = pixel(bpm, 1, 2), *k = pixel(bpm, 0, 0);
    printf("converted bgr %02x %02x %02x, black %02x %02x %02x\n", b[0], b[1], b[2], k[0], k[1], k[2]);

    QTNewGWorld(&scaled, k32ARGBPixelFormat, &big, NULL, NULL, 0);
    PixMapHandle spm = GetGWorldPixMap(scaled);
    LockPixels(spm);
    CopyBits(GetPortBitMapForCopyBits(argb), GetPortBitMapForCopyBits(scaled), &small, &big, srcCopy, NULL);
    unsigned char *s = pixel(spm, 3, 5), *c = pixel(spm, 0, 0);
    printf("scaled rgb %02x %02x %02x, corner %02x %02x %02x\n", s[1], s[2], s[3], c[1], c[2], c[3]);

    CGrafPtr saved_port;
    GDHandle saved_device;
    GetGWorld(&saved_port, &saved_device);
    SetGWorld(scaled, NULL);
    CGrafPtr current;
    GDHandle device;
    GetGWorld(&current, &device);
    printf("current is scaled %d\n", current == scaled);
    RGBColor white = {0xFFFF, 0xFFFF, 0xFFFF}, blue = {0, 0, 0xFFFF};
    RGBBackColor(&white);
    Rect one = {0, 0, 1, 1}, next = {0, 1, 1, 2};
    EraseRect(&one);
    RGBForeColor(&blue);
    PaintRect(&next);
    unsigned char *e = pixel(spm, 0, 0), *f = pixel(spm, 0, 1);
    printf("erased rgb %02x %02x %02x, painted rgb %02x %02x %02x\n", e[1], e[2], e[3], f[1], f[2], f[3]);
    SetGWorld(saved_port, saved_device);

    RgnHandle a = NewRgn(), a2 = NewRgn(), c3 = NewRgn(), u = NewRgn(), x = NewRgn(), empty = NewRgn();
    Rect ra = {0, 0, 10, 10}, rc = {5, 5, 20, 20};
    RectRgn(a, &ra);
    RectRgn(a2, &ra);
    RectRgn(c3, &rc);
    rect_line("region", GetRegionBounds(a, &bounds));
    printf("empty %d, not empty %d, equal %d\n", EmptyRgn(empty), !EmptyRgn(a), EqualRgn(a, a2));
    UnionRgn(a, c3, u);
    rect_line("union", GetRegionBounds(u, &bounds));
    Point inside = {2, 2}, outside = {2, 15}, lower = {15, 15};
    printf("in union %d %d %d\n", PtInRgn(inside, u), PtInRgn(outside, u), PtInRgn(lower, u));
    SectRgn(a, c3, x);
    rect_line("intersection", GetRegionBounds(x, &bounds));

    static unsigned char buffer[2 * 64];
    GWorldPtr wrapped = NULL;
    Rect tiny = {0, 0, 2, 4};
    printf("from ptr %d\n", QTNewGWorldFromPtr(&wrapped, k32ARGBPixelFormat, &tiny, NULL, NULL, 0, buffer, 64));
    PixMapHandle wpm = GetGWorldPixMap(wrapped);
    printf("wraps buffer %d, row bytes %ld\n", (unsigned char *)GetPixBaseAddr(wpm) == buffer, (long)GetPixRowBytes(wpm));

    GWorldPtr deep = NULL, shallow = NULL;
    NewGWorld(&deep, 32, &small, NULL, NULL, 0);
    NewGWorld(&shallow, 16, &small, NULL, NULL, 0);
    printf("depth formats %lx %lx\n", (unsigned long)(*GetGWorldPixMap(deep))->pixelFormat,
           (unsigned long)(*GetGWorldPixMap(shallow))->pixelFormat);

    DisposeGWorld(argb);
    DisposeGWorld(bgra);
    DisposeGWorld(scaled);
    DisposeGWorld(wrapped);
    DisposeGWorld(deep);
    DisposeGWorld(shallow);
    DisposeRgn(a);
    printf("done\n");
    return 0;
}
