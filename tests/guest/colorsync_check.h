/* Helpers shared by the colorsync_*.c guest tests. No API declarations: the tests get those
   from the 10.6 SDK headers. cs_profile builds a version 2 RGB display profile in memory
   with the layout of ICC.1:2001-04 (128-byte header, tag table, XYZType, curveType and
   textDescriptionType tags, all big-endian): D50 white point, the given colorant matrix
   and one gamma for all three curves. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline void cs_put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static inline unsigned long cs_get32(const unsigned char *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
}

static inline long cs_s15(double v)
{
    return (long)(v * 65536.0 + (v < 0 ? -0.5 : 0.5));
}

static inline unsigned char *cs_xyz_tag(unsigned char *p, double x, double y, double z)
{
    memcpy(p, "XYZ ", 4);
    cs_put32(p + 4, 0);
    cs_put32(p + 8, (unsigned long)cs_s15(x));
    cs_put32(p + 12, (unsigned long)cs_s15(y));
    cs_put32(p + 16, (unsigned long)cs_s15(z));
    return p + 20;
}

/* The colorant matrix columns are the D50-adapted sRGB primaries. */
static const double cs_primaries[3][3] = {
    {0.4361, 0.2225, 0.0139}, {0.3851, 0.7169, 0.0971}, {0.1431, 0.0606, 0.7141}};

/* Returns a malloc'd profile of *size bytes. manufacturer and model go in the header
   (bytes 48 and 52), description in the 'desc' tag. gamma is a u8Fixed8 curve value. */
static inline unsigned char *cs_profile(const char *description, unsigned long manufacturer, unsigned long model,
                                 double gamma, unsigned long *size)
{
    enum { TAGS = 9 };
    static const char sigs[TAGS][5] = {"desc", "wtpt", "rXYZ", "gXYZ", "bXYZ", "rTRC", "gTRC", "bTRC", "cprt"};
    unsigned char *buf = calloc(1, 4096);
    size_t dlen = strlen(description) + 1;
    unsigned char *p = buf + 128 + 4 + TAGS * 12;
    unsigned long offsets[TAGS], sizes[TAGS];
    int k;
    for (k = 0; k < TAGS; ++k) {
        unsigned char *start = p;
        offsets[k] = (unsigned long)(p - buf);
        if (k == 0) {
            memcpy(p, "desc", 4);
            cs_put32(p + 4, 0);
            cs_put32(p + 8, (unsigned long)dlen);
            memcpy(p + 12, description, dlen);
            p += 12 + dlen;
            memset(p, 0, 4 + 4 + 2 + 1 + 67);
            p += 4 + 4 + 2 + 1 + 67;
        } else if (k == 1) {
            p = cs_xyz_tag(p, 0.9642, 1.0, 0.8249);
        } else if (k <= 4) {
            p = cs_xyz_tag(p, cs_primaries[k - 2][0], cs_primaries[k - 2][1], cs_primaries[k - 2][2]);
        } else if (k <= 7) {
            memcpy(p, "curv", 4);
            cs_put32(p + 4, 0);
            cs_put32(p + 8, 1);
            p[12] = (unsigned char)(int)gamma;
            p[13] = (unsigned char)(int)((gamma - (int)gamma) * 256 + 0.5);
            p += 14;
        } else {
            memcpy(p, "text", 4);
            cs_put32(p + 4, 0);
            memcpy(p + 8, "none", 5);
            p += 13;
        }
        sizes[k] = (unsigned long)(p - start);
        while ((p - buf) % 4) *p++ = 0;
    }
    unsigned long total = (unsigned long)(p - buf);
    cs_put32(buf, total);
    memcpy(buf + 4, "appl", 4);
    cs_put32(buf + 8, 0x02100000);
    memcpy(buf + 12, "mntr", 4);
    memcpy(buf + 16, "RGB ", 4);
    memcpy(buf + 20, "XYZ ", 4);
    buf[24] = 0x07, buf[25] = 0xd6, buf[27] = 1, buf[29] = 1;
    memcpy(buf + 36, "acsp", 4);
    memcpy(buf + 40, "APPL", 4);
    cs_put32(buf + 48, manufacturer);
    cs_put32(buf + 52, model);
    cs_put32(buf + 68, (unsigned long)cs_s15(0.9642));
    cs_put32(buf + 72, (unsigned long)cs_s15(1.0));
    cs_put32(buf + 76, (unsigned long)cs_s15(0.8249));
    memcpy(buf + 80, "S32t", 4);
    cs_put32(buf + 128, TAGS);
    for (k = 0; k < TAGS; ++k) {
        memcpy(buf + 132 + 12 * k, sigs[k], 4);
        cs_put32(buf + 136 + 12 * k, offsets[k]);
        cs_put32(buf + 140 + 12 * k, sizes[k]);
    }
    *size = total;
    return buf;
}

static inline int cs_near(long value, long expected, long tolerance)
{
    return value >= expected - tolerance && value <= expected + tolerance;
}
