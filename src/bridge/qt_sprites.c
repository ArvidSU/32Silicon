#include "qt_rest.h"
#include "qd_internal.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>

enum {
    kSpritePropertyMatrix = 1,
    kSpritePropertyImageDescription = 2,
    kSpritePropertyImageDataPtr = 3,
    kSpritePropertyVisible = 4,
    kSpritePropertyLayer = 5,
    kSpritePropertyGraphicsMode = 6,
    kSpritePropertyImageDataSize = 7,
    kSpritePropertyActionHandlingSpriteID = 8,
    kSpritePropertyCanBeHitTested = 9,
    kOnlyDrawToSpriteWorld = 1,
    kSpriteWorldPreflight = 2,
    kSpriteWorldDidDraw = 1,
    kSpriteWorldNeedsToDraw = 2,
    kSpriteWorldDontAutoInvalidate = 8,
    kSpriteWorldInvisible = 16,
    kSpriteWorldDirtyInsteadOfFlush = 32,
    spriteHitTestBounds = 1,
    spriteHitTestImage = 2,
    spriteHitTestInvisibleSprites = 4,
    spriteHitTestLocInDisplayCoordinates = 16,
    spriteHitTestTreatAllSpritesAsHitTestable = 32,
};

struct sprite;

struct sprite_world {
    struct qt_object o;
    uint32_t dest, layer, background;
    uint16_t color[3];
    int has_color;
    int32_t matrix[9];
    uint32_t clip;
    int32_t mode;
    uint16_t op[3];
    uint32_t flags;
    int16_t invalid[4];
    int has_invalid;
    uint32_t serial;
    struct sprite *sprites;
};

struct sprite {
    struct qt_object o;
    struct sprite_world *world;
    uint32_t desc, data, data_size;
    int32_t matrix[9];
    int visible, hit_testable;
    int16_t layer;
    int32_t mode;
    uint16_t op[3];
    uint32_t action_id;
    uint32_t serial;
    struct qt_image image;
    int decoded;
    struct sprite *next;
};

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static struct sprite_world *world_of(uint32_t h) { return qt_object_of(h, QT_KIND_SPRITE_WORLD); }
static struct sprite *sprite_of(uint32_t h) { return qt_object_of(h, QT_KIND_SPRITE); }

static void to_double(const int32_t w[9], double m[9])
{
    for (int k = 0; k < 9; ++k) m[k] = k % 3 == 2 ? w[k] / 1073741824.0 : w[k] / 65536.0;
}

static int invert(const double m[9], double out[9])
{
    double a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5], g = m[6], h = m[7], i = m[8];
    double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (fabs(det) < 1e-12) return 0;
    out[0] = (e * i - f * h) / det;
    out[1] = (c * h - b * i) / det;
    out[2] = (b * f - c * e) / det;
    out[3] = (f * g - d * i) / det;
    out[4] = (a * i - c * g) / det;
    out[5] = (c * d - a * f) / det;
    out[6] = (d * h - e * g) / det;
    out[7] = (b * g - a * h) / det;
    out[8] = (a * e - b * d) / det;
    return 1;
}

static void map_point(const double m[9], double x, double y, double *ox, double *oy)
{
    double X = x * m[0] + y * m[3] + m[6], Y = x * m[1] + y * m[4] + m[7], W = x * m[2] + y * m[5] + m[8];
    if (W == 0) W = 1;
    *ox = X / W;
    *oy = Y / W;
}

static void map_rect(const int32_t w[9], const int16_t in[4], int16_t out[4])
{
    double m[9];
    to_double(w, m);
    double xs[4] = {in[1], in[3], in[1], in[3]}, ys[4] = {in[0], in[0], in[2], in[2]};
    double l = 0, t = 0, r = 0, b = 0;
    for (int k = 0; k < 4; ++k) {
        double x, y;
        map_point(m, xs[k], ys[k], &x, &y);
        if (!k || x < l) l = x;
        if (!k || x > r) r = x;
        if (!k || y < t) t = y;
        if (!k || y > b) b = y;
    }
    out[0] = (int16_t)floor(t + 1e-9);
    out[1] = (int16_t)floor(l + 1e-9);
    out[2] = (int16_t)ceil(b - 1e-9);
    out[3] = (int16_t)ceil(r - 1e-9);
}

static int rect_empty(const int16_t r[4]) { return r[0] >= r[2] || r[1] >= r[3]; }

static int sect(const int16_t a[4], const int16_t b[4], int16_t out[4])
{
    out[0] = a[0] > b[0] ? a[0] : b[0];
    out[1] = a[1] > b[1] ? a[1] : b[1];
    out[2] = a[2] < b[2] ? a[2] : b[2];
    out[3] = a[3] < b[3] ? a[3] : b[3];
    return !rect_empty(out);
}

static int sprite_size(const struct sprite *s, int *width, int *height)
{
    if (!s->desc || !s->data || !gr32(s->desc) || s32_handle_size(s->desc) < 86) return 0;
    uint32_t d = gr32(s->desc);
    *width = (int16_t)gr16(d + 32);
    *height = (int16_t)gr16(d + 34);
    return *width > 0 && *height > 0;
}

static int sprite_bounds(const struct sprite *s, int16_t out[4])
{
    int w, h;
    if (!sprite_size(s, &w, &h)) return 0;
    int16_t r[4] = {0, 0, (int16_t)h, (int16_t)w};
    map_rect(s->matrix, r, out);
    return !rect_empty(out);
}

static void invalidate(struct sprite_world *w, const int16_t r[4])
{
    if (rect_empty(r)) return;
    if (!w->has_invalid) {
        memcpy(w->invalid, r, sizeof(w->invalid));
        w->has_invalid = 1;
        return;
    }
    if (r[0] < w->invalid[0]) w->invalid[0] = r[0];
    if (r[1] < w->invalid[1]) w->invalid[1] = r[1];
    if (r[2] > w->invalid[2]) w->invalid[2] = r[2];
    if (r[3] > w->invalid[3]) w->invalid[3] = r[3];
}

static void invalidate_all(struct sprite_world *w)
{
    struct qt_pixels px;
    if (qt_port_pixels(w->layer, &px)) invalidate(w, px.bounds);
}

static void auto_invalidate(struct sprite *s)
{
    int16_t r[4];
    if (s->world && !(s->world->flags & kSpriteWorldDontAutoInvalidate) && sprite_bounds(s, r)) invalidate(s->world, r);
}

static void drop_image(struct sprite *s)
{
    if (s->decoded) qt_image_free(&s->image);
    s->decoded = 0;
}

static int sprite_image(struct sprite *s)
{
    if (s->decoded) return s->decoded > 0;
    s->decoded = -1;
    if (!s->desc || !s->data) return 0;
    struct qt_image img;
    if (qt_decode_frame(s->desc, g2h(s->data), s->data_size, &img)) return 0;
    s->image = img;
    s->decoded = 1;
    return 1;
}

static uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void blend(uint8_t *d, const uint8_t *s, int alpha, int32_t mode, const uint16_t op[3])
{
    int sa = alpha ? s[0] : 255;
    int o[3] = {op[0] >> 8, op[1] >> 8, op[2] >> 8};
    if (mode < 256) mode &= ~QD_DITHER;
    switch (mode) {
    case QD_TRANSPARENT:
        if (s[1] == o[0] && s[2] == o[1] && s[3] == o[2]) return;
        break;
    case QD_BLEND:
        for (int k = 0; k < 3; ++k) d[k + 1] = (uint8_t)((s[k + 1] * o[k] + d[k + 1] * (255 - o[k]) + 127) / 255);
        return;
    case QD_ADD_PIN:
        for (int k = 0; k < 3; ++k) {
            int v = d[k + 1] + s[k + 1];
            d[k + 1] = (uint8_t)(v > o[k] ? o[k] : v);
        }
        return;
    case QD_ADD_OVER:
        for (int k = 1; k < 4; ++k) d[k] = (uint8_t)(d[k] + s[k]);
        return;
    case QD_SUB_PIN:
        for (int k = 0; k < 3; ++k) {
            int v = d[k + 1] - s[k + 1];
            d[k + 1] = (uint8_t)(v < o[k] ? o[k] : v);
        }
        return;
    case QD_SUB_OVER:
        for (int k = 1; k < 4; ++k) d[k] = (uint8_t)(d[k] - s[k]);
        return;
    case QD_ADD_MAX:
        for (int k = 1; k < 4; ++k) d[k] = s[k] > d[k] ? s[k] : d[k];
        return;
    case QD_AD_MIN:
        for (int k = 1; k < 4; ++k) d[k] = s[k] < d[k] ? s[k] : d[k];
        return;
    case 0x100:
    case 0x103:
    case 0x104:
    case 0x110: {
        int a = mode == 0x104 ? sa * (o[0] + o[1] + o[2]) / 765 : sa;
        for (int k = 1; k < 4; ++k) d[k] = (uint8_t)((s[k] * a + d[k] * (255 - a) + 127) / 255);
        d[0] = clamp8(a + d[0] * (255 - a) / 255);
        return;
    }
    case 0x101:
    case 0x102:
    case 0x105:
        for (int k = 1; k < 4; ++k) {
            int base = mode == 0x101 ? 255 : mode == 0x105 ? o[k - 1] : 0;
            d[k] = clamp8(s[k] - base * (255 - sa) / 255 + d[k] * (255 - sa) / 255);
        }
        d[0] = clamp8(sa + d[0] * (255 - sa) / 255);
        return;
    }
    d[0] = (uint8_t)sa;
    d[1] = s[1];
    d[2] = s[2];
    d[3] = s[3];
}

struct canvas {
    struct qt_image img;
    int left, top;
};

static void composite(const struct qt_image *src, int src_left, int src_top, int src_alpha, const double inv[9],
                      const int16_t area[4], struct canvas *dst, const struct qrgn *clip, int32_t mode,
                      const uint16_t op[3])
{
    for (int v = area[0]; v < area[2]; ++v) {
        int y = v - dst->top;
        if (y < 0 || y >= dst->img.height) continue;
        for (int h = area[1]; h < area[3]; ++h) {
            int x = h - dst->left;
            if (x < 0 || x >= dst->img.width) continue;
            if (clip && !qrgn_contains(clip, v, h)) continue;
            double sx, sy;
            map_point(inv, h + 0.5, v + 0.5, &sx, &sy);
            int ix = (int)floor(sx) - src_left, iy = (int)floor(sy) - src_top;
            if (ix < 0 || iy < 0 || ix >= src->width || iy >= src->height) continue;
            blend(dst->img.argb + (size_t)y * (size_t)dst->img.row_bytes + 4 * (size_t)x,
                  src->argb + (size_t)iy * (size_t)src->row_bytes + 4 * (size_t)ix, src_alpha, mode, op);
        }
    }
}

void qt_sprite_draw(const struct qt_image *src, const int32_t matrix[9], struct qt_image *dst, int32_t mode, const uint16_t op[3])
{
    double m[9], inv[9];
    const int16_t whole[4] = {0, 0, (int16_t)src->height, (int16_t)src->width}, all[4] = {0, 0, (int16_t)dst->height, (int16_t)dst->width};
    int16_t mapped[4], area[4];
    struct canvas to = {*dst, 0, 0};
    to_double(matrix, m);
    map_rect(matrix, whole, mapped);
    if (invert(m, inv) && sect(mapped, all, area)) composite(src, 0, 0, src->alpha, inv, area, &to, NULL, mode, op);
}

int qt_sprite_covers(const struct qt_image *src, const int32_t matrix[9], int x, int y, int opaque_only)
{
    double m[9], inv[9], sx, sy;
    to_double(matrix, m);
    if (!invert(m, inv)) return 0;
    map_point(inv, x + 0.5, y + 0.5, &sx, &sy);
    if (sx < 0 || sy < 0 || sx >= src->width || sy >= src->height) return 0;
    return !opaque_only || !src->alpha || src->argb[(size_t)sy * (size_t)src->row_bytes + 4 * (size_t)sx] != 0;
}

static int back_to_front(const void *a, const void *b)
{
    const struct sprite *x = *(struct sprite *const *)a, *y = *(struct sprite *const *)b;
    if (x->layer != y->layer) return x->layer > y->layer ? -1 : 1;
    return x->serial < y->serial ? -1 : x->serial > y->serial;
}

static struct sprite **ordered(struct sprite_world *w, int *count)
{
    int n = 0;
    for (struct sprite *s = w->sprites; s; s = s->next) ++n;
    struct sprite **all = calloc((size_t)n + 1, sizeof(*all));
    n = 0;
    for (struct sprite *s = w->sprites; s; s = s->next) all[n++] = s;
    qsort(all, (size_t)n, sizeof(*all), back_to_front);
    *count = n;
    return all;
}

static void fill(struct canvas *cv, const uint16_t color[3])
{
    for (int y = 0; y < cv->img.height; ++y) {
        uint8_t *p = cv->img.argb + (size_t)y * (size_t)cv->img.row_bytes;
        for (int x = 0; x < cv->img.width; ++x, p += 4) {
            p[0] = 255;
            p[1] = (uint8_t)(color[0] >> 8);
            p[2] = (uint8_t)(color[1] >> 8);
            p[3] = (uint8_t)(color[2] >> 8);
        }
    }
}

static void mark_drawn(struct sprite_world *w, uint32_t port, const int16_t r[4])
{
    if (w->flags & kSpriteWorldDirtyInsteadOfFlush) {
        uint32_t rect = gcalloc(1, 8);
        for (int k = 0; k < 4; ++k) gw16(rect + 2 * (uint32_t)k, (uint16_t)r[k]);
        uint32_t args[2] = {port, rect};
        qt_toolbox("_QDAddRectToDirtyRegion", args, 2);
        gfree(rect);
    } else {
        qt_port_drawn(port, r);
    }
}

static void copy_to_destination(struct sprite_world *w, struct canvas *layer, const int16_t area[4])
{
    struct qt_pixels dp;
    if (!qt_port_pixels(w->dest, &dp)) return;
    double m[9], inv[9];
    to_double(w->matrix, m);
    if (!invert(m, inv)) return;
    int16_t mapped[4], r[4];
    map_rect(w->matrix, area, mapped);
    if (!sect(mapped, dp.bounds, r)) return;
    struct canvas out;
    if (!qt_image_alloc(&out.img, r[3] - r[1], r[2] - r[0])) return;
    out.left = r[1];
    out.top = r[0];
    struct qt_pixels view;
    qt_image_view(&out.img, &view);
    qt_copy_pixels(&dp, r, &view, view.bounds, QD_SRC_COPY, 0);
    composite(&layer->img, layer->left, layer->top, 1, inv, r, &out, NULL, w->mode, w->op);
    qt_copy_pixels(&view, view.bounds, &dp, r, QD_SRC_COPY, 0);
    qt_image_free(&out.img);
    mark_drawn(w, w->dest, r);
}

static void redraw(struct sprite_world *w, int to_destination)
{
    struct qt_pixels lp;
    int16_t area[4];
    if (!qt_port_pixels(w->layer, &lp) || !sect(w->invalid, lp.bounds, area)) return;
    struct canvas cv;
    if (!qt_image_alloc(&cv.img, area[3] - area[1], area[2] - area[0])) return;
    cv.left = area[1];
    cv.top = area[0];
    struct qt_pixels view;
    qt_image_view(&cv.img, &view);
    if (w->has_color || !w->background) fill(&cv, w->color);
    struct qt_pixels bp;
    if (w->background && qt_port_pixels(w->background, &bp)) qt_copy_pixels(&bp, area, &view, view.bounds, QD_SRC_COPY, 0);
    struct qrgn clip;
    qrgn_init(&clip);
    int clipped = w->clip && qd_rgn_read(w->clip, &clip);
    int n;
    struct sprite **all = ordered(w, &n);
    for (int k = 0; k < n; ++k) {
        struct sprite *s = all[k];
        int16_t b[4], r[4];
        if (!s->visible || !sprite_bounds(s, b) || !sect(b, area, r) || !sprite_image(s)) continue;
        double m[9], inv[9];
        to_double(s->matrix, m);
        if (!invert(m, inv)) continue;
        composite(&s->image, 0, 0, s->image.alpha, inv, r, &cv, clipped ? &clip : NULL, s->mode, s->op);
    }
    free(all);
    qrgn_free(&clip);
    qt_copy_pixels(&view, view.bounds, &lp, area, QD_SRC_COPY, 0);
    qt_port_drawn(w->layer, area);
    if (to_destination && !(w->flags & kSpriteWorldInvisible)) copy_to_destination(w, &cv, area);
    qt_image_free(&cv.img);
}

static int port_size(uint32_t port, struct qt_pixels *px) { return port && qt_port_pixels(port, px); }

static void destroy_world(void *self)
{
    struct sprite_world *w = self;
    while (w->sprites) {
        struct sprite *s = w->sprites;
        w->sprites = s->next;
        s->world = NULL;
        qt_object_free(s);
    }
}

static void destroy_sprite(void *self) { drop_image(self); }

BRIDGE(b_NewSpriteWorld)
{
    uint32_t out = A(c, 0), dest = A(c, 1), layer = A(c, 2), color = A(c, 3), background = A(c, 4);
    qt_clear32(out);
    struct qt_pixels dp, lp, bp;
    if (!out || !port_size(dest, &dp) || !port_size(layer, &lp) || (!color && !background)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (background) {
        if (!port_size(background, &bp)) {
            R32(c, (uint32_t)paramErr);
            return;
        }
        if (bp.bounds[2] - bp.bounds[0] != lp.bounds[2] - lp.bounds[0] ||
            bp.bounds[3] - bp.bounds[1] != lp.bounds[3] - lp.bounds[1] || bp.format != lp.format) {
            R32(c, (uint32_t)gWorldsNotSameDepthAndSizeErr);
            return;
        }
    }
    struct sprite_world *w = qt_object_new(sizeof(*w), QT_KIND_SPRITE_WORLD, destroy_world);
    w->dest = dest;
    w->layer = layer;
    w->background = background;
    if (color) {
        for (int k = 0; k < 3; ++k) w->color[k] = gr16(color + 2 * (uint32_t)k);
        w->has_color = 1;
    }
    qt_matrix_identity(w->matrix);
    w->mode = QD_SRC_COPY;
    invalidate_all(w);
    gw32(out, w->o.handle);
    R32(c, noErr);
}

BRIDGE(b_DisposeSpriteWorld)
{
    pthread_mutex_lock(&lock);
    struct sprite_world *w = world_of(A(c, 0));
    if (w) qt_object_free(w);
    pthread_mutex_unlock(&lock);
}

static int32_t with_world(uint32_t h, struct sprite_world **out)
{
    *out = world_of(h);
    return *out ? noErr : paramErr;
}

BRIDGE(b_SetSpriteWorldClip)
{
    pthread_mutex_lock(&lock);
    struct sprite_world *w;
    int32_t err = with_world(A(c, 0), &w);
    if (!err) {
        w->clip = A(c, 1);
        invalidate_all(w);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SetSpriteWorldMatrix)
{
    pthread_mutex_lock(&lock);
    struct sprite_world *w;
    int32_t err = with_world(A(c, 0), &w);
    if (!err) {
        if (A(c, 1)) {
            for (int k = 0; k < 9; ++k) w->matrix[k] = (int32_t)gr32(A(c, 1) + 4 * (uint32_t)k);
        } else {
            qt_matrix_identity(w->matrix);
        }
        invalidate_all(w);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SetSpriteWorldGraphicsMode)
{
    pthread_mutex_lock(&lock);
    struct sprite_world *w;
    int32_t err = with_world(A(c, 0), &w);
    if (!err) {
        w->mode = (int32_t)A(c, 1);
        if (A(c, 2))
            for (int k = 0; k < 3; ++k) w->op[k] = gr16(A(c, 2) + 2 * (uint32_t)k);
        invalidate_all(w);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SetSpriteWorldFlags)
{
    pthread_mutex_lock(&lock);
    struct sprite_world *w;
    int32_t err = with_world(A(c, 0), &w);
    if (!err) w->flags = (w->flags & ~A(c, 2)) | (A(c, 1) & A(c, 2));
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_InvalidateSpriteWorld)
{
    pthread_mutex_lock(&lock);
    struct sprite_world *w;
    int32_t err = with_world(A(c, 0), &w);
    if (!err) {
        if (A(c, 1)) {
            int16_t r[4];
            for (int k = 0; k < 4; ++k) r[k] = (int16_t)gr16(A(c, 1) + 2 * (uint32_t)k);
            invalidate(w, r);
        } else {
            invalidate_all(w);
        }
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SpriteWorldIdle)
{
    uint32_t in = A(c, 1), out = A(c, 2);
    qt_clear32(out);
    pthread_mutex_lock(&lock);
    struct sprite_world *w;
    int32_t err = with_world(A(c, 0), &w);
    uint32_t flags = 0;
    if (!err && w->has_invalid) {
        if (in & kSpriteWorldPreflight) {
            flags = kSpriteWorldNeedsToDraw;
        } else {
            redraw(w, !(in & kOnlyDrawToSpriteWorld));
            w->has_invalid = 0;
            flags = kSpriteWorldDidDraw;
        }
    }
    pthread_mutex_unlock(&lock);
    if (out) gw32(out, flags);
    R32(c, (uint32_t)err);
}

static int hit(struct sprite *s, uint32_t flags, double h, double v)
{
    if (!s->visible && !(flags & spriteHitTestInvisibleSprites)) return 0;
    if (!s->hit_testable && !(flags & spriteHitTestTreatAllSpritesAsHitTestable)) return 0;
    int16_t b[4];
    if (!sprite_bounds(s, b)) return 0;
    int iv = (int)floor(v), ih = (int)floor(h);
    if (iv < b[0] || iv >= b[2] || ih < b[1] || ih >= b[3]) return 0;
    if (!(flags & spriteHitTestImage)) return 1;
    double m[9], inv[9], sx, sy;
    to_double(s->matrix, m);
    if (!invert(m, inv) || !sprite_image(s)) return 0;
    map_point(inv, ih + 0.5, iv + 0.5, &sx, &sy);
    int x = (int)floor(sx), y = (int)floor(sy);
    return x >= 0 && y >= 0 && x < s->image.width && y < s->image.height;
}

static int to_layer(struct sprite_world *w, uint32_t point, double *h, double *v)
{
    double m[9], inv[9];
    to_double(w->matrix, m);
    if (!invert(m, inv)) return 0;
    map_point(inv, (int16_t)(point >> 16) + 0.5, (int16_t)(point & 0xffff) + 0.5, h, v);
    return 1;
}

BRIDGE(b_SpriteWorldHitTest)
{
    uint32_t out = A(c, 3);
    if (!(A(c, 1) & (spriteHitTestBounds | spriteHitTestImage))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    qt_clear32(out);
    pthread_mutex_lock(&lock);
    struct sprite_world *w;
    int32_t err = with_world(A(c, 0), &w);
    if (!err && !out) err = paramErr;
    double h, v;
    if (!err && to_layer(w, A(c, 2), &h, &v)) {
        int n;
        struct sprite **all = ordered(w, &n);
        for (int k = n - 1; k >= 0; --k) {
            if (hit(all[k], A(c, 1), h, v)) {
                gw32(out, all[k]->o.handle);
                break;
            }
        }
        free(all);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SpriteHitTest)
{
    uint32_t out = A(c, 3), flags = A(c, 1), point = A(c, 2);
    if (out) gw8(out, 0);
    pthread_mutex_lock(&lock);
    struct sprite *s = sprite_of(A(c, 0));
    int32_t err = s && s->world && out && (flags & (spriteHitTestBounds | spriteHitTestImage)) ? noErr : paramErr;
    if (!err) {
        double h = (int16_t)(point >> 16) + 0.5, v = (int16_t)(point & 0xffff) + 0.5;
        if (!(flags & spriteHitTestLocInDisplayCoordinates) || to_layer(s->world, point, &h, &v))
            gw8(out, (uint8_t)hit(s, flags, h, v));
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

static void remove_sprite(struct sprite *s)
{
    struct sprite_world *w = s->world;
    if (!w) return;
    auto_invalidate(s);
    for (struct sprite **p = &w->sprites; *p; p = &(*p)->next) {
        if (*p == s) {
            *p = s->next;
            break;
        }
    }
    s->world = NULL;
}

BRIDGE(b_DisposeAllSprites)
{
    pthread_mutex_lock(&lock);
    struct sprite_world *w = world_of(A(c, 0));
    while (w && w->sprites) {
        struct sprite *s = w->sprites;
        remove_sprite(s);
        qt_object_free(s);
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_NewSprite)
{
    uint32_t out = A(c, 0), matrix = A(c, 4);
    qt_clear32(out);
    pthread_mutex_lock(&lock);
    struct sprite_world *w = world_of(A(c, 1));
    if (!out || !w) {
        pthread_mutex_unlock(&lock);
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct sprite *s = qt_object_new(sizeof(*s), QT_KIND_SPRITE, destroy_sprite);
    s->world = w;
    s->desc = A(c, 2);
    s->data = A(c, 3);
    if (matrix) {
        for (int k = 0; k < 9; ++k) s->matrix[k] = (int32_t)gr32(matrix + 4 * (uint32_t)k);
    } else {
        qt_matrix_identity(s->matrix);
    }
    s->visible = (uint8_t)A(c, 5) != 0;
    s->layer = (int16_t)A(c, 6);
    s->hit_testable = 1;
    s->mode = QD_SRC_COPY;
    s->serial = ++w->serial;
    struct sprite **p = &w->sprites;
    while (*p) p = &(*p)->next;
    *p = s;
    auto_invalidate(s);
    gw32(out, s->o.handle);
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_DisposeSprite)
{
    pthread_mutex_lock(&lock);
    struct sprite *s = sprite_of(A(c, 0));
    if (s) {
        remove_sprite(s);
        qt_object_free(s);
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_InvalidateSprite)
{
    pthread_mutex_lock(&lock);
    struct sprite *s = sprite_of(A(c, 0));
    if (s && s->world) {
        int16_t r[4];
        if (sprite_bounds(s, r)) invalidate(s->world, r);
        drop_image(s);
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_SetSpriteProperty)
{
    uint32_t property = A(c, 1), value = A(c, 2);
    pthread_mutex_lock(&lock);
    struct sprite *s = sprite_of(A(c, 0));
    int32_t err = s && s->world ? noErr : paramErr;
    if (!err) {
        switch (property) {
        case kSpritePropertyMatrix:
        case kSpritePropertyImageDescription:
        case kSpritePropertyImageDataPtr:
        case kSpritePropertyVisible:
        case kSpritePropertyLayer:
        case kSpritePropertyGraphicsMode:
        case kSpritePropertyImageDataSize:
        case kSpritePropertyActionHandlingSpriteID:
        case kSpritePropertyCanBeHitTested:
            break;
        default:
            err = invalidSpritePropertyErr;
        }
        if (!err && property == kSpritePropertyGraphicsMode && !value) err = paramErr;
    }
    if (!err) {
        auto_invalidate(s);
        switch (property) {
        case kSpritePropertyMatrix:
            if (value) {
                for (int k = 0; k < 9; ++k) s->matrix[k] = (int32_t)gr32(value + 4 * (uint32_t)k);
            } else {
                qt_matrix_identity(s->matrix);
            }
            break;
        case kSpritePropertyImageDescription:
            s->desc = value;
            drop_image(s);
            break;
        case kSpritePropertyImageDataPtr:
            s->data = value;
            drop_image(s);
            break;
        case kSpritePropertyImageDataSize:
            s->data_size = value;
            drop_image(s);
            break;
        case kSpritePropertyVisible:
            s->visible = (uint8_t)value != 0;
            break;
        case kSpritePropertyLayer:
            s->layer = (int16_t)value;
            break;
        case kSpritePropertyGraphicsMode:
            s->mode = (int32_t)gr32(value);
            for (int k = 0; k < 3; ++k) s->op[k] = gr16(value + 4 + 2 * (uint32_t)k);
            break;
        case kSpritePropertyActionHandlingSpriteID:
            s->action_id = value;
            break;
        case kSpritePropertyCanBeHitTested:
            s->hit_testable = (uint8_t)value != 0;
            break;
        }
        auto_invalidate(s);
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_GetSpriteProperty)
{
    uint32_t property = A(c, 1), value = A(c, 2);
    pthread_mutex_lock(&lock);
    struct sprite *s = sprite_of(A(c, 0));
    int32_t err = s && s->world && value ? noErr : paramErr;
    if (!err) {
        switch (property) {
        case kSpritePropertyMatrix:
            for (int k = 0; k < 9; ++k) gw32(value + 4 * (uint32_t)k, (uint32_t)s->matrix[k]);
            break;
        case kSpritePropertyGraphicsMode:
            gw32(value, (uint32_t)s->mode);
            for (int k = 0; k < 3; ++k) gw16(value + 4 + 2 * (uint32_t)k, s->op[k]);
            break;
        case kSpritePropertyImageDescription:
            gw32(value, s->desc);
            break;
        case kSpritePropertyImageDataPtr:
            gw32(value, s->data);
            break;
        case kSpritePropertyImageDataSize:
            gw32(value, s->data_size);
            break;
        case kSpritePropertyVisible:
            gw8(value, (uint8_t)s->visible);
            break;
        case kSpritePropertyLayer:
            gw16(value, (uint16_t)s->layer);
            break;
        case kSpritePropertyCanBeHitTested:
            gw8(value, (uint8_t)s->hit_testable);
            break;
        case kSpritePropertyActionHandlingSpriteID:
            gw32(value, s->action_id);
            break;
        default:
            err = invalidSpritePropertyErr;
        }
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

static const struct bridge_def defs[] = {
    BFN("_NewSpriteWorld", b_NewSpriteWorld),
    BFN("_DisposeSpriteWorld", b_DisposeSpriteWorld),
    BFN("_SetSpriteWorldClip", b_SetSpriteWorldClip),
    BFN("_SetSpriteWorldMatrix", b_SetSpriteWorldMatrix),
    BFN("_SetSpriteWorldGraphicsMode", b_SetSpriteWorldGraphicsMode),
    BFN("_SetSpriteWorldFlags", b_SetSpriteWorldFlags),
    BFN("_InvalidateSpriteWorld", b_InvalidateSpriteWorld),
    BFN("_SpriteWorldIdle", b_SpriteWorldIdle),
    BFN("_SpriteWorldHitTest", b_SpriteWorldHitTest),
    BFN("_DisposeAllSprites", b_DisposeAllSprites),
    BFN("_NewSprite", b_NewSprite),
    BFN("_DisposeSprite", b_DisposeSprite),
    BFN("_InvalidateSprite", b_InvalidateSprite),
    BFN("_SetSpriteProperty", b_SetSpriteProperty),
    BFN("_GetSpriteProperty", b_GetSpriteProperty),
    BFN("_SpriteHitTest", b_SpriteHitTest),
};

void qt_sprites_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
