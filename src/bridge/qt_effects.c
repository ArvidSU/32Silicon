#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "qt_movie.h"

enum { WIPE = QT_FOURCC('s', 'm', 'p', 't'), IRIS = QT_FOURCC('s', 'm', 'p', '2'), RADIAL = QT_FOURCC('s', 'm', 'p', '3'), MATRIX = QT_FOURCC('s', 'm', 'p', '4') };

struct qt_flames {
    uint8_t *heat;
    int width, height;
    uint32_t seed;
};

static uint32_t child(uint32_t container, uint32_t parent, uint32_t type, uint32_t id)
{
    const uint32_t args[] = {container, parent, type, id, 0};
    return qt_toolbox("_QTFindChildByID", args, 5);
}

static int words_of(uint32_t container, uint32_t atom, uint32_t *out, uint32_t count)
{
    if (!atom) return 0;
    uint32_t cell = gcalloc(1, 8);
    const uint32_t args[] = {container, atom, cell, cell + 4};
    int32_t err = (int16_t)qt_toolbox("_QTGetAtomDataPtr", args, 4);
    uint32_t size = gr32(cell), at = gr32(cell + 4);
    gfree(cell);
    if (err || !at || size < 4 * count) return 0;
    for (uint32_t k = 0; k < count; ++k) out[k] = qt_be32(g2h(at + 4 * k));
    return 1;
}

int qt_effect_type(uint32_t type)
{
    return type == QT_FOURCC('d', 's', 'l', 'v') || type == QT_FOURCC('f', 'i', 'r', 'e') || type == WIPE || type == IRIS || type == RADIAL || type == MATRIX;
}

uint32_t qt_effect_source(uint32_t container, uint32_t index)
{
    uint32_t name = 0;
    return words_of(container, child(container, 0, QT_FOURCC('s', 'r', 'c', ' '), index), &name, 1) ? name : 0;
}

static double percent(uint32_t container, double at)
{
    uint32_t atom = child(container, 0, QT_FOURCC('p', 'c', 'n', 't'), 1), ends[2] = {0, 0x10000};
    if (!atom) return at;
    if (words_of(container, child(container, atom, QT_FOURCC('d', 'a', 't', 'a'), 1), ends, 2)) {
        double from = (int32_t)ends[0] / 65536.0, to = (int32_t)ends[1] / 65536.0;
        return from + (to - from) * at;
    }
    return words_of(container, atom, ends, 1) ? (int32_t)ends[0] / 65536.0 : at;
}

static double wedge(double x, double y, double turn)
{
    double a = atan2(x, -y) / (2 * M_PI) - turn;
    return a - floor(a);
}

enum { UP, RIGHT, DOWN, LEFT };

static double turned(double x, double y, int from)
{
    double a = atan2(x, -y) / (M_PI / 2) - from;
    return a - 4 * floor(a / 4);
}

static double off(double x, double y, int from)
{
    const double a = turned(x, y, from);
    return fmin(a, 4 - a);
}

static double triangle(double across, double along) { return fmax((across / 0.75 + 0.5 - along) / 2.1, (along - 0.5) / 1.75); }

static double spiral(int x, int y, int start, int back)
{
    int count = 0;
    if (back) x = 7 - x, start = (4 - start + 1) % 4;
    for (; start > 0; --start) {
        const int keep = x;
        x = y;
        y = 7 - keep;
    }
    for (int ring = 0;; ++ring) {
        const int last = 7 - ring, side = last - ring;
        if (x == ring || y == ring || x == last || y == last) {
            if (y == ring) return (count + x - ring) / 64.0;
            if (x == last) return (count + side + y - ring) / 64.0;
            if (y == last) return (count + 2 * side + last - x) / 64.0;
            return (count + 3 * side + last - y) / 64.0;
        }
        count += 4 * side;
    }
}

static double swept(uint32_t number, double x, double y, double w, double h)
{
    const double l = x * w, r = (x - 1) * w, m = (x - 0.5) * w, t = y * h, b = (y - 1) * h, c = (y - 0.5) * h;
    switch (number) {
    case 211: return off(m, c, UP) / 2;
    case 212: return off(m, c, RIGHT) / 2;
    case 213: return fmin(off(m, c, UP), off(m, c, DOWN));
    case 214: return fmin(off(m, c, RIGHT), off(m, c, LEFT));
    case 221: return turned(m, t, RIGHT) / 2;
    case 222: return turned(r, c, DOWN) / 2;
    case 223: return turned(m, b, LEFT) / 2;
    case 224: return turned(l, c, UP) / 2;
    case 225: return fmin(turned(m, t, RIGHT), turned(m, b, LEFT));
    case 226: return fmin(turned(r, c, DOWN), turned(l, c, UP));
    case 227: return fmin(turned(m, t, RIGHT), 4 - turned(m, b, RIGHT)) / 2;
    case 228: return fmin(turned(l, c, UP), 4 - turned(r, c, UP)) / 2;
    case 231: return off(m, t, DOWN);
    case 232: return off(r, c, LEFT);
    case 233: return off(m, b, UP);
    case 234: return off(l, c, RIGHT);
    case 235: return fmax(off(m, t, DOWN), off(m, b, UP));
    case 236: return fmax(off(r, c, LEFT), off(l, c, RIGHT));
    case 241: return off(l, t, RIGHT);
    case 242: return off(l, b, RIGHT);
    case 243: return off(r, b, LEFT);
    case 244: return off(r, t, LEFT);
    case 245: return 2 * fmin(off(l, t, RIGHT), off(r, b, LEFT));
    case 246: return 2 * fmin(off(l, b, UP), off(r, t, DOWN));
    case 251: return 0.7 * fmax(off(l, t, RIGHT), off(r, t, LEFT));
    case 252: return 0.7 * fmax(off(l, t, DOWN), off(l, b, UP));
    case 253: return 0.7 * fmax(off(l, b, RIGHT), off(r, b, LEFT));
    case 254: return 0.7 * fmax(off(r, b, UP), off(r, t, DOWN));
    }
    return number == 229 || number == 230 ? 1 : wedge(m, c, 0);
}

static double reached(uint32_t number, double x, double y, double w, double h)
{
    const double u = 2 * x - 1, v = 2 * y - 1, au = fabs(u), av = fabs(v);
    switch (number) {
    case 1: return x;
    case 2: return y;
    case 3: return fmax(x, y);
    case 4: return fmax(1 - x, y);
    case 5: return fmax(1 - x, 1 - y);
    case 6: return fmax(x, 1 - y);
    case 7: return fmax(1 - au, 1 - av);
    case 8: return 2 * fmax(fabs(au - 0.5), fabs(av - 0.5));
    case 21: return au;
    case 22: return av;
    case 23: return fmax(au, y);
    case 24: return fmax(av, 1 - x);
    case 25: return fmax(au, 1 - y);
    case 26: return fmax(av, x);
    case 41: return (x + y) / 2;
    case 42: return (1 - x + y) / 2;
    case 43: return (1 + au - av) / 2;
    case 44: return (1 + av - au) / 2;
    case 45: return fabs(x + y - 1);
    case 46: return fabs(x - y);
    case 47: return fmin(fabs(x - y), fabs(x + y - 1)) * 2;
    case 48: return (au + av) / 2;
    case 61: return (y + au) / 2;
    case 62: return (1 - x + av) / 2;
    case 63: return (1 - y + au) / 2;
    case 64: return (x + av) / 2;
    case 65: return fabs(y + au - 1);
    case 66: return fabs(x - av);
    case 67: return fabs(y - au);
    case 68: return fabs(x + av - 1);
    case 71: return x;
    case 72: return y;
    case 73: return au;
    case 74: return av;
    case 101: return fmax(au, av);
    case 102: return (au + av) / 2;
    case 103:
    case 107: return triangle(au, y);
    case 104:
    case 108: return triangle(av, 1 - x);
    case 105:
    case 109: return triangle(au, 1 - y);
    case 106:
    case 110: return triangle(av, x);
    case 201: return wedge(u, v, 0);
    case 202: return wedge(u, v, 0.25);
    case 203: return wedge(u, v, 0.5);
    case 204: return wedge(u, v, 0.75);
    case 205: return fmod(wedge(u, v, 0), 0.5) * 2;
    case 206: return fmod(wedge(u, v, 0.25), 0.5) * 2;
    case 207: return fmod(wedge(u, v, 0), 0.25) * 4;
    case 301: return (floor(y * 8) * 8 + floor(x * 8)) / 64;
    case 302: return (floor(x * 8) * 8 + floor(y * 8)) / 64;
    }
    if (number > 102 && number <= 131) return sqrt((u * u + v * v) / 2);
    if (number > 207 && number <= 264) return swept(number, x, y, w, h);
    if (number == 303 || number == 304) return pow((floor((number == 303 ? x : 1 - x) * 8) + floor(y * 8)) / 15, 2.2);
    if (number >= 310 && number <= 317) return spiral((int)(x * 8), (int)(y * 8), (int)(number - 310) % 4, number >= 314);
    if (number == 318 || number == 319 || (number >= 330 && number <= 339) || (number >= 346 && number <= 349)) return 1;
    if (number >= 320 && number <= 323) return 1 - au;
    if (number >= 324 && number <= 327) return 1 - av;
    if (number == 328 || number == 329) return fabs(number == 328 ? x + y - 1 : x - y);
    if (number >= 350 && number <= 353) return ((number % 2 ? 1 - x : x) + y) / 2;
    if (number > 302 && number <= 353) return (floor(y * 8) * 8 + floor(x * 8)) / 64;
    return 1;
}

static const uint8_t *pixel_at(const struct qt_image *i, int x, int y, int width, int height)
{
    static const uint8_t nothing[4] = {255, 0, 0, 0};
    if (!i || !i->argb || i->width <= 0 || i->height <= 0) return nothing;
    return i->argb + (size_t)i->row_bytes * (size_t)(y * i->height / height) + 4 * (size_t)(x * i->width / width);
}

static void burn(struct qt_flames **state, struct qt_image *out)
{
    struct qt_flames *f = *state;
    const int w = out->width, h = out->height;
    int first = !f || f->width != w || f->height != h;
    if (first) {
        qt_effect_forget(f);
        *state = f = calloc(1, sizeof(*f));
        f->heat = calloc((size_t)w, (size_t)h + 1);
        f->width = w;
        f->height = h;
        f->seed = 0x2545f491;
    }
    for (int step = first ? h / 3 + 1 : 1; step > 0; --step) {
        uint8_t *base = f->heat + (size_t)w * (size_t)h;
        for (int x = 0; x < w; ++x) {
            f->seed = f->seed * 1664525 + 1013904223;
            base[x] = (uint8_t)(160 + (f->seed >> 24) % 96);
        }
        for (int y = 0; y < h; ++y) {
            const uint8_t *below = f->heat + (size_t)w * (size_t)(y + 1);
            uint8_t *row = f->heat + (size_t)w * (size_t)y;
            for (int x = 0; x < w; ++x) {
                f->seed = f->seed * 1664525 + 1013904223;
                int heat = (below[x ? x - 1 : 0] + 2 * below[x] + below[x < w - 1 ? x + 1 : x]) / 4 - (int)((f->seed >> 24) % (unsigned)(2 + 512 / h));
                row[x] = (uint8_t)(heat > 0 ? heat : 0);
            }
        }
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int heat = f->heat[(size_t)w * (size_t)y + (size_t)x];
            uint8_t *p = out->argb + (size_t)out->row_bytes * (size_t)y + 4 * (size_t)x;
            p[0] = 255;
            p[1] = (uint8_t)(heat > 85 ? 255 : heat * 3);
            p[2] = (uint8_t)(heat > 170 ? 255 : heat > 85 ? (heat - 85) * 3 : 0);
            p[3] = (uint8_t)(heat > 170 ? (heat - 170) * 3 : 0);
        }
}

void qt_effect_forget(struct qt_flames *f)
{
    if (f) free(f->heat);
    free(f);
}

int32_t qt_effect_frame(uint32_t type, uint32_t container, double at, const struct qt_image *a, const struct qt_image *b, struct qt_flames **state, struct qt_image *out)
{
    const int w = out->width, h = out->height;
    if (type == QT_FOURCC('f', 'i', 'r', 'e')) {
        burn(state, out);
        return noErr;
    }
    double p = percent(container, at);
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    uint32_t number = type == IRIS ? 101 : type == RADIAL ? 201 : type == MATRIX ? 301 : 1;
    words_of(container, child(container, 0, QT_FOURCC('w', 'p', 'I', 'D'), 1), &number, 1);
    const int more = (int)(p * 256), less = 256 - more;
    for (int y = 0; y < h; ++y) {
        uint8_t *row = out->argb + (size_t)out->row_bytes * (size_t)y;
        for (int x = 0; x < w; ++x, row += 4) {
            const uint8_t *pa = pixel_at(a, x, y, w, h), *pb = pixel_at(b, x, y, w, h);
            if (type != QT_FOURCC('d', 's', 'l', 'v') || p <= 0 || p >= 1) {
                int second = p >= 1 || (p > 0 && reached(number, (x + 0.5) / w, (y + 0.5) / h, w, h) < p);
                memcpy(row, second ? pb : pa, 4);
                continue;
            }
            for (int k = 0; k < 4; ++k) row[k] = (uint8_t)((pa[k] * less >> 8) + (pb[k] * (more - 1) >> 8));
            row[0] = 255;
        }
    }
    return noErr;
}
