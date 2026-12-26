#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "qt_movie.h"

enum {
    kGetLength = 0x0100,
    kLengthToPoint,
    kNewPath,
    kCountPoints,
    kGetPathPoint,
    kInsertPoint,
    kSetPathPoint,
    kNearestPathPoint,
    kPathPointToLength,
    kCreateVectorStream,
    kAddAtom,
    kAddPathAtom,
    kAddZeroAtom,
    kGetAtomData,
};

enum { PATH = QT_FOURCC('p', 'a', 't', 'h'), STEPS = 64 };

struct contour {
    uint32_t count;
    const uint8_t *bits, *points;
};

static int contour_at(const uint8_t *paths, uint32_t size, uint32_t index, struct contour *out)
{
    if (size < 4 || index >= qt_be32(paths)) return 0;
    uint64_t at = 4;
    for (uint32_t k = 0;; ++k) {
        if (at + 4 > size) return 0;
        uint32_t count = qt_be32(paths + at);
        uint64_t bits = at + 4, points = bits + 4 * (((uint64_t)count + 31) / 32), end = points + 8 * (uint64_t)count;
        if (end > size) return 0;
        if (k == index) {
            *out = (struct contour){count, paths + bits, paths + points};
            return 1;
        }
        at = end;
    }
}

static double coordinate(const struct contour *c, uint32_t index, int axis)
{
    return (int32_t)qt_be32(c->points + 8 * (index % c->count) + 4 * axis) / 65536.0;
}

static int off_path(const struct contour *c, uint32_t index)
{
    index %= c->count;
    return c->bits[index / 8] >> (7 - index % 8) & 1;
}

typedef int (*segment_fn)(void *context, const double *p);

static void walk(const struct contour *c, int closed, segment_fn segment, void *context)
{
    if (c->count < 2) return;
    double from[2] = {coordinate(c, 0, 0), coordinate(c, 0, 1)};
    uint32_t last = closed ? c->count : c->count - 1;
    for (uint32_t k = 1; k <= last; ++k) {
        double p[6] = {from[0], from[1], coordinate(c, k, 0), coordinate(c, k, 1), 0, 0};
        if (off_path(c, k) && k < last) {
            int implied = off_path(c, k + 1);
            for (int axis = 0; axis < 2; ++axis)
                p[4 + axis] = implied ? (p[2 + axis] + coordinate(c, k + 1, axis)) / 2 : coordinate(c, k + 1, axis);
            if (!implied) ++k;
        } else {
            p[4] = p[2], p[5] = p[3];
            p[2] = (p[0] + p[4]) / 2, p[3] = (p[1] + p[5]) / 2;
        }
        if (segment(context, p)) return;
        from[0] = p[4], from[1] = p[5];
    }
}

static void on_curve(const double *p, double t, double *out)
{
    for (int axis = 0; axis < 2; ++axis)
        out[axis] = (1 - t) * (1 - t) * p[axis] + 2 * t * (1 - t) * p[2 + axis] + t * t * p[4 + axis];
}

struct search {
    double length, wanted, at[2], along[2];
    double target[2], start, end, best, best_length;
    int found;
};

static int measure(void *context, const double *p)
{
    struct search *s = context;
    double from[2], to[2];
    on_curve(p, 0, from);
    for (int k = 1; k <= STEPS; ++k) {
        on_curve(p, (double)k / STEPS, to);
        double dx = to[0] - from[0], dy = to[1] - from[1], step = hypot(dx, dy);
        if (step > 0) {
            if (!s->found && s->wanted <= s->length + step + 1e-6) {
                double part = (s->wanted - s->length) / step;
                s->at[0] = from[0] + dx * part, s->at[1] = from[1] + dy * part;
                s->along[0] = dx / step, s->along[1] = dy / step;
                s->found = 1;
            }
            double part = ((s->target[0] - from[0]) * dx + (s->target[1] - from[1]) * dy) / (step * step);
            double low = (s->start - s->length) / step, high = (s->end - s->length) / step;
            if (low < 1 && high > 0) {
                part = fmin(fmax(part, fmax(low, 0)), fmin(high, 1));
                double away = hypot(from[0] + dx * part - s->target[0], from[1] + dy * part - s->target[1]);
                if (away < s->best) s->best = away, s->best_length = s->length + part * step;
            }
        }
        s->length += step;
        from[0] = to[0], from[1] = to[1];
    }
    return 0;
}

static int32_t insert_point(uint32_t point, uint32_t h, uint32_t contour, uint32_t index, int on)
{
    if (!point || !h || s32_handle_size(h) < 4) return paramErr;
    const uint8_t *old = qt_handle_data(h);
    uint32_t size = s32_handle_size(h), contours = qt_be32(old);
    if (contour > contours) contour = contours;
    uint32_t room = size + 32, at = 4;
    uint8_t *out = calloc(1, room);
    if (!out) return memFullErr;
    qt_put32(out, contour == contours ? contours + 1 : contours);
    for (uint32_t k = 0; k < contours || k == contour; ++k) {
        struct contour c = {0, NULL, NULL};
        if (k < contours && !contour_at(old, size, k, &c)) {
            free(out);
            return paramErr;
        }
        uint32_t add = k == contour, count = c.count + add;
        if (index > c.count) index = c.count;
        qt_put32(out + at, count);
        uint8_t *bits = out + at + 4, *points = bits + 4 * ((count + 31) / 32);
        for (uint32_t to = 0, from = 0; to < count; ++to) {
            int off;
            if (add && to == index) {
                qt_put32(points + 8 * to, gr32(point));
                qt_put32(points + 8 * to + 4, gr32(point + 4));
                off = !on;
            } else {
                memcpy(points + 8 * to, c.points + 8 * from, 8);
                off = off_path(&c, from++);
            }
            if (off) bits[to / 8] |= (uint8_t)(0x80 >> (to % 8));
        }
        at = (uint32_t)(points + 8 * count - out);
    }
    int32_t err = qt_handle_set(h, out, at);
    free(out);
    return err;
}

static int32_t add_atom(uint32_t stream, uint32_t type, const void *data, uint32_t size, uint32_t length)
{
    if (!stream) return paramErr;
    uint32_t old = s32_handle_size(stream);
    if (s32_handle_resize(stream, old + 8 + size)) return memFullErr;
    uint8_t *to = qt_handle_data(stream) + old;
    qt_put32(to, length);
    qt_put32(to + 4, type);
    if (size) memcpy(to + 8, data, size);
    return noErr;
}

static uint32_t paths_size(const uint8_t *paths)
{
    uint64_t at = 4;
    for (uint32_t k = 0, contours = qt_be32(paths); k < contours && at < 0x1000000; ++k) {
        uint64_t count = qt_be32(paths + at);
        at += 4 + 4 * ((count + 31) / 32) + 8 * count;
    }
    return at < 0x1000000 ? (uint32_t)at : 0;
}

static void put_point(uint32_t out, const double *p)
{
    if (!out) return;
    gw32(out, (uint32_t)(int32_t)lround(p[0] * 65536));
    gw32(out + 4, (uint32_t)(int32_t)lround(p[1] * 65536));
}

int32_t qt_curve_call(int16_t selector, const uint32_t *a, unsigned words)
{
    static const uint8_t empty[8] = {0, 0, 0, 1};
    struct contour c;
    struct search s = {.end = HUGE_VAL, .best = HUGE_VAL};
    if (selector < kGetLength || selector > kGetAtomData) return badComponentSelector;
    if (!words || !a[0]) return paramErr;
    int reads = selector != kNewPath && selector != kInsertPoint && selector < kCreateVectorStream;
    uint32_t size = reads ? paths_size(g2h(a[0])) : 0;
    if (reads && selector != kNearestPathPoint) {
        if (!contour_at(g2h(a[0]), size, selector == kPathPointToLength ? 0 : a[1], &c)) return paramErr;
    }
    switch (selector) {
    case kNewPath:
    case kCreateVectorStream: {
        uint32_t h = qt_handle_from(empty, selector == kNewPath ? sizeof(empty) : 0);
        gw32(a[0], h);
        return h ? noErr : memFullErr;
    }
    case kCountPoints:
        if (a[2]) gw32(a[2], c.count);
        return noErr;
    case kGetPathPoint:
        if (a[2] >= c.count) return paramErr;
        if (a[3]) {
            gw32(a[3], qt_be32(c.points + 8 * a[2]));
            gw32(a[3] + 4, qt_be32(c.points + 8 * a[2] + 4));
        }
        if (a[4]) gw8(a[4], (uint8_t)!off_path(&c, a[2]));
        return noErr;
    case kSetPathPoint: {
        if (a[2] >= c.count || !a[3]) return paramErr;
        uint8_t bit = (uint8_t)(0x80 >> (a[2] % 8)), *bits = (uint8_t *)c.bits + a[2] / 8;
        qt_put32((uint8_t *)c.points + 8 * a[2], gr32(a[3]));
        qt_put32((uint8_t *)c.points + 8 * a[2] + 4, gr32(a[3] + 4));
        *bits = (uint8_t)((a[4] & 0xff) ? *bits & ~bit : *bits | bit);
        return noErr;
    }
    case kInsertPoint: return insert_point(a[0], a[1], a[2], a[3], (a[4] & 0xff) != 0);
    case kGetLength:
        walk(&c, 0, measure, &s);
        if (a[2]) gw64(a[2], (uint64_t)llround(s.length * 65536));
        return noErr;
    case kLengthToPoint:
        s.wanted = (int32_t)a[2] / 65536.0;
        walk(&c, 0, measure, &s);
        put_point(a[3], s.at);
        put_point(a[4], s.along);
        return noErr;
    case kPathPointToLength:
        if (!a[3]) return paramErr;
        s.start = (int32_t)a[1] / 65536.0;
        s.end = (int32_t)a[2] / 65536.0;
        s.target[0] = (int32_t)gr32(a[3]) / 65536.0;
        s.target[1] = (int32_t)gr32(a[3] + 4) / 65536.0;
        walk(&c, 0, measure, &s);
        if (a[4]) gw32(a[4], (uint32_t)(int32_t)lround(s.best_length * 65536));
        return noErr;
    case kNearestPathPoint: {
        if (!a[1]) return paramErr;
        double x = (int32_t)gr32(a[1]) / 65536.0, y = (int32_t)gr32(a[1] + 4) / 65536.0;
        uint32_t contour = 0, index = 0;
        for (uint32_t k = 0; contour_at(g2h(a[0]), size, k, &c); ++k)
            for (uint32_t i = 0; i < c.count; ++i) {
                double away = hypot(coordinate(&c, i, 0) - x, coordinate(&c, i, 1) - y);
                if (away < s.best) s.best = away, contour = k, index = i;
            }
        if (s.best == HUGE_VAL) return paramErr;
        if (a[2]) gw32(a[2], contour);
        if (a[3]) gw32(a[3], index);
        if (a[4]) gw32(a[4], (uint32_t)(int32_t)lround(s.best * 65536));
        return noErr;
    }
    case kAddAtom:
        if ((int32_t)a[1] < 0 || (a[1] && !a[2])) return paramErr;
        return add_atom(a[3], a[0], a[1] ? g2h(a[2]) : NULL, a[1], 8 + a[1]);
    case kAddPathAtom: return add_atom(a[1], PATH, qt_handle_data(a[0]), s32_handle_size(a[0]), 8 + s32_handle_size(a[0]));
    case kAddZeroAtom: return add_atom(a[0], QT_FOURCC('z', 'e', 'r', 'o'), NULL, 0, 0);
    case kGetAtomData: {
        const uint8_t *data = qt_handle_data(a[0]);
        for (uint32_t at = 0, total = s32_handle_size(a[0]); at + 8 <= total;) {
            uint32_t length = qt_be32(data + at);
            if (length < 8 || length > total - at) break;
            if (qt_be32(data + at + 4) == a[1]) {
                if (a[2]) gw32(a[2], length - 8);
                if (a[3]) gw32(a[3], gr32(a[0]) + at + 8);
                return noErr;
            }
            at += length;
        }
        return paramErr;
    }
    }
    return badComponentSelector;
}

static int add_segment(void *context, const double *p)
{
    CGPathAddQuadCurveToPoint(context, NULL, p[2], p[3], p[4], p[5]);
    return 0;
}

struct look {
    CGFloat color[4], pen, miter;
    uint32_t fill;
    int has_fill, smooth;
};

static void draw_paths(CGContextRef context, const uint8_t *paths, uint32_t size, const struct look *l)
{
    enum { NO_FILL, OPEN_FRAME, CLOSED_FRAME, HAIRLINE, EVEN_ODD, WINDING };
    uint32_t fill = l->has_fill ? l->fill : l->pen > 0 ? CLOSED_FRAME : EVEN_ODD;
    CGMutablePathRef path = CGPathCreateMutable();
    struct contour c;
    for (uint32_t k = 0; contour_at(paths, size, k, &c); ++k) {
        if (c.count < 2) continue;
        CGPathMoveToPoint(path, NULL, coordinate(&c, 0, 0), coordinate(&c, 0, 1));
        walk(&c, fill != OPEN_FRAME, add_segment, path);
        if (fill != OPEN_FRAME) CGPathCloseSubpath(path);
    }
    CGContextSetRGBFillColor(context, l->color[1], l->color[2], l->color[3], l->color[0]);
    CGContextSetRGBStrokeColor(context, l->color[1], l->color[2], l->color[3], l->color[0]);
    CGContextSetShouldAntialias(context, l->smooth != 0);
    CGContextSetLineWidth(context, fill == HAIRLINE || l->pen <= 0 ? 1 : l->pen);
    if (l->miter > 0) CGContextSetMiterLimit(context, l->miter);
    CGContextAddPath(context, path);
    if (fill == EVEN_ODD) CGContextEOFillPath(context);
    else if (fill == WINDING) CGContextFillPath(context);
    else if (fill != NO_FILL) CGContextStrokePath(context);
    CGPathRelease(path);
}

int32_t qt_curve_draw(const uint8_t *data, uint32_t size, int width, int height, struct qt_image *out)
{
    if (!qt_image_alloc(out, width, height)) return memFullErr;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(out->argb, (size_t)width, (size_t)height, 8, (size_t)out->row_bytes, space,
                                                 kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (!context) return memFullErr;
    CGContextTranslateCTM(context, 0, height);
    CGContextScaleCTM(context, 1, -1);
    uint32_t paths = 0;
    struct look l = {.color = {1, 0, 0, 0}, .smooth = 1};
    for (int pass = 0; pass < 2; ++pass) {
        for (uint32_t at = 0; at + 8 <= size;) {
            uint32_t length = qt_be32(data + at), type = qt_be32(data + at + 4);
            const uint8_t *from = data + at + 8;
            if (length < 8 || length > size - at) break;
            uint32_t room = length - 8;
            at += length;
            if (type == PATH) {
                if (!pass) ++paths;
                else draw_paths(context, from, room, &l);
                continue;
            }
            if (room < 4 || (pass ? paths == 1 : 0)) continue;
            int32_t value = (int32_t)qt_be32(from);
            if (type == QT_FOURCC('a', 'r', 'g', 'b') && room >= 8)
                for (int k = 0; k < 4; ++k) l.color[k] = qt_be16(from + 2 * k) / 65535.0;
            else if (type == QT_FOURCC('f', 'i', 'l', 'l')) l.fill = (uint32_t)value, l.has_fill = 1;
            else if (type == QT_FOURCC('p', 'e', 'n', 't')) l.pen = value / 65536.0;
            else if (type == QT_FOURCC('m', 'i', 't', 'r')) l.miter = value / 65536.0;
            else if (type == QT_FOURCC('a', 'n', 't', 'i')) l.smooth = value != 0;
        }
        if (!pass && paths != 1) l = (struct look){.color = {1, 0, 0, 0}, .smooth = 1};
    }
    CGContextRelease(context);
    out->alpha = 1;
    for (int y = 0; y < height; ++y) {
        uint8_t *p = out->argb + (size_t)out->row_bytes * (size_t)y;
        for (int x = 0; x < width; ++x, p += 4)
            for (int k = 1; k < 4; ++k) p[k] = p[0] ? (uint8_t)((p[k] * 255 + p[0] / 2) / p[0]) : 0xff;
    }
    return noErr;
}
