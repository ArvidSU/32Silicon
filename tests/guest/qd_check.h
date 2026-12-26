/* Helpers shared by the quickdraw_*.c guest tests. No API declarations: the tests get those
   from the 10.6 SDK headers. Pixels are read straight from 32-bit GWorlds, whose default
   format is k32ARGBPixelFormat (bytes A, R, G, B; Universal Binary Programming Guidelines). */
#include <stdio.h>
#include <string.h>

static inline GWorldPtr qd_world(short width, short height, short depth)
{
    Rect r;
    GWorldPtr gw = NULL;
    SetRect(&r, 0, 0, width, height);
    if (NewGWorld(&gw, depth, &r, NULL, NULL, 0) != noErr || !gw) return NULL;
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static inline unsigned char *qd_pixel(GWorldPtr gw, int x, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    int bytes = (*pm)->pixelSize / 8;
    return (unsigned char *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm) + bytes * x;
}

static inline unsigned long qd_rgb(GWorldPtr gw, int x, int y)
{
    unsigned char *p = qd_pixel(gw, x, y);
    return (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
}

static inline void qd_set(GWorldPtr gw, int x, int y, unsigned long rgb)
{
    unsigned char *p = qd_pixel(gw, x, y);
    p[0] = 0xFF;
    p[1] = (unsigned char)(rgb >> 16);
    p[2] = (unsigned char)(rgb >> 8);
    p[3] = (unsigned char)rgb;
}

static inline void qd_fill(GWorldPtr gw, unsigned long rgb)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    int w = (*pm)->bounds.right - (*pm)->bounds.left, h = (*pm)->bounds.bottom - (*pm)->bounds.top;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) qd_set(gw, x, y, rgb);
}

static inline char qd_char(unsigned long c)
{
    switch (c) {
    case 0xFFFFFF: return '.';
    case 0x000000: return '#';
    case 0xFF0000: return 'R';
    case 0x00FF00: return 'G';
    case 0x0000FF: return 'B';
    case 0xFFFF00: return 'Y';
    case 0xFF00FF: return 'M';
    case 0x00FFFF: return 'C';
    }
    return '?';
}

static inline void qd_rows(const char *label, GWorldPtr gw, int x0, int y0, int w, int h)
{
    for (int y = y0; y < y0 + h; ++y) {
        printf("%s %2d ", label, y);
        for (int x = x0; x < x0 + w; ++x) putchar(qd_char(qd_rgb(gw, x, y)));
        putchar('\n');
    }
}

static inline void qd_color(RGBColor *c, unsigned short r, unsigned short g, unsigned short b)
{
    c->red = r;
    c->green = g;
    c->blue = b;
}

static inline void qd_fore(unsigned short r, unsigned short g, unsigned short b)
{
    RGBColor c;
    qd_color(&c, r, g, b);
    RGBForeColor(&c);
}

static inline void qd_back(unsigned short r, unsigned short g, unsigned short b)
{
    RGBColor c;
    qd_color(&c, r, g, b);
    RGBBackColor(&c);
}

static inline int qd_valid(void *handle) { return handle && *(void **)handle; }
