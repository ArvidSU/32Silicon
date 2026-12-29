#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import "carbon_ui.h"
#include "carbon_files.h"
#include "icon_internal.h"
#include "qd_internal.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>

enum { SUITE_SIZE = 88, S_LABEL = 4, S_ALIGN = 6, S_GETTER = 8, S_DATA = 12, S_SLOTS = 16 };
enum { SIG_SUITE = 'ISUT', SIG_CACHE = 'ICCH' };
enum { CICON_MASK = 50, CICON_BMAP = 64, CICON_DATA = 78, CICON_MASK_DATA = 82 };

const struct icon_type icon_types[ICON_TYPES] = {
    {'ICN#', ICLS_LARGE, IK_1, 256, kSelectorLarge1Bit},
    {'icl4', ICLS_LARGE, IK_4, 512, kSelectorLarge4Bit},
    {'icl8', ICLS_LARGE, IK_8, 1024, kSelectorLarge8Bit},
    {'il32', ICLS_LARGE, IK_32, 4096, kSelectorLarge32Bit},
    {'l8mk', ICLS_LARGE, IK_MASK, 1024, kSelectorLarge8BitMask},
    {'ics#', ICLS_SMALL, IK_1, 64, kSelectorSmall1Bit},
    {'ics4', ICLS_SMALL, IK_4, 128, kSelectorSmall4Bit},
    {'ics8', ICLS_SMALL, IK_8, 256, kSelectorSmall8Bit},
    {'is32', ICLS_SMALL, IK_32, 1024, kSelectorSmall32Bit},
    {'s8mk', ICLS_SMALL, IK_MASK, 256, kSelectorSmall8BitMask},
    {'icm#', ICLS_MINI, IK_1, 48, kSelectorMini1Bit},
    {'icm4', ICLS_MINI, IK_4, 96, kSelectorMini4Bit},
    {'icm8', ICLS_MINI, IK_8, 192, kSelectorMini8Bit},
    {'ich#', ICLS_HUGE, IK_1, 576, kSelectorHuge1Bit},
    {'ich4', ICLS_HUGE, IK_4, 1152, kSelectorHuge4Bit},
    {'ich8', ICLS_HUGE, IK_8, 2304, kSelectorHuge8Bit},
    {'ih32', ICLS_HUGE, IK_32, 9216, kSelectorHuge32Bit},
    {'h8mk', ICLS_HUGE, IK_MASK, 2304, kSelectorHuge8BitMask},
    {'it32', ICLS_THUMB, IK_32, 65536, 0},
    {'t8mk', ICLS_THUMB, IK_MASK, 16384, 0},
    {'ic08', ICLS_256, IK_ARGB, 262144, 0},
    {'ic09', ICLS_512, IK_ARGB, 1048576, 0},
};

static const int class_w[ICLS_COUNT] = {16, 16, 32, 48, 128, 256, 512};
static const int class_h[ICLS_COUNT] = {12, 16, 32, 48, 128, 256, 512};

int icon_class_w(int cls) { return class_w[cls]; }
int icon_class_h(int cls) { return class_h[cls]; }

int icon_slot_of(uint32_t type)
{
    for (int k = 0; k < ICON_TYPES; ++k)
        if (icon_types[k].type == type) return k;
    return -1;
}

int icon_slot(int cls, int kind)
{
    for (int k = 0; k < ICON_TYPES; ++k)
        if (icon_types[k].cls == cls && icon_types[k].kind == kind) return k;
    return -1;
}

static uint32_t guest(const char *name, const uint32_t *args, unsigned n) { return qt_toolbox(name, args, n); }

static int handle_valid(uint32_t h) { return h && (guest("_IsHandleValid", &h, 1) & 0xff) != 0; }

static int is_resource_handle(uint32_t h) { return h && (guest("_HGetState", &h, 1) & 0x20) != 0; }

uint32_t icon_handle_from(const void *bytes, uint32_t size)
{
    uint32_t h = s32_handle_new(size, 0);
    if (h && size) memcpy(g2h(gr32(h)), bytes, size);
    return h;
}

int icon_alloc(struct icon_px *p, int w, int h, int with_rgb)
{
    memset(p, 0, sizeof(*p));
    if (w <= 0 || h <= 0) return 0;
    p->w = w;
    p->h = h;
    memset(p->paper, 0xff, sizeof(p->paper));
    p->alpha = calloc((size_t)w * (size_t)h, 1);
    if (with_rgb) p->rgb = calloc((size_t)w * (size_t)h * 3, sizeof(uint16_t));
    if (!p->alpha || (with_rgb && !p->rgb)) {
        icon_free(p);
        return 0;
    }
    return 1;
}

void icon_free(struct icon_px *p)
{
    free(p->rgb);
    free(p->alpha);
    memset(p, 0, sizeof(*p));
}

void icon_blob_free(struct icon_blob *b)
{
    free(b->bytes);
    b->bytes = NULL;
    b->size = 0;
}

static uint16_t table4[16][3], table8[256][3];
static int tables_ready;

static void load_tables(void)
{
    if (tables_ready) return;
    uint32_t t4 = qd_standard_table(4), t8 = qd_standard_table(8);
    for (int k = 0; k < 16; ++k) qd_ctab_rgb(t4, (uint32_t)k, table4[k]);
    for (int k = 0; k < 256; ++k) qd_ctab_rgb(t8, (uint32_t)k, table8[k]);
    if (t4) s32_handle_dispose(t4);
    if (t8) s32_handle_dispose(t8);
    tables_ready = 1;
}

int icon_port_depth(void)
{
    uint32_t port = qt_current_port();
    struct qt_pixels px;
    if (!port || !qt_port_pixels(port, &px)) return 32;
    int bits = qd_px_bits(&px);
    return bits ? bits : 32;
}

static int bit_at(const uint8_t *row, int x) { return (row[x / 8] >> (7 - (x & 7))) & 1; }

static void decode_bits_mask(struct icon_px *p, const uint8_t *bits)
{
    int rb = (p->w + 7) / 8;
    for (int y = 0; y < p->h; ++y)
        for (int x = 0; x < p->w; ++x) p->alpha[y * p->w + x] = bit_at(bits + y * rb, x) ? 255 : 0;
    p->bits = 1;
}

static void decode_image(struct icon_px *p, int kind, const uint8_t *data)
{
    load_tables();
    int n = p->w * p->h, rb = (p->w + 7) / 8;
    for (int k = 0; k < n; ++k) {
        int x = k % p->w, y = k / p->w;
        uint16_t *c = p->rgb + 3 * k;
        if (kind == IK_1) {
            uint16_t v = bit_at(data + y * rb, x) ? 0 : 0xffff;
            c[0] = c[1] = c[2] = v;
        } else if (kind == IK_4) {
            int index = (data[k / 2] >> (k & 1 ? 0 : 4)) & 15;
            memcpy(c, table4[index], 6);
        } else if (kind == IK_8) {
            memcpy(c, table8[data[k]], 6);
        } else {
            for (int j = 0; j < 3; ++j) c[j] = (uint16_t)(data[4 * k + 1 + j] * 257);
        }
    }
    p->mono = kind == IK_1;
}

static int have(struct icon_src *s, int slot, struct icon_blob *b)
{
    memset(b, 0, sizeof(*b));
    if (slot < 0 || (s->max_cls < icon_types[slot].cls)) return 0;
    if (!s->fetch(s, slot, b)) return 0;
    if (b->size < icon_types[slot].bytes) {
        icon_blob_free(b);
        return 0;
    }
    return 1;
}

int icon_class_for(int w, int h, int max_cls)
{
    int m = w > h ? w : h, cls;
    if (m >= 512) cls = ICLS_512;
    else if (m >= 256) cls = ICLS_256;
    else if (m >= 128) cls = ICLS_THUMB;
    else if (m >= 48) cls = ICLS_HUGE;
    else if (m >= 32) cls = ICLS_LARGE;
    else if (w > 16 || h > 12) cls = ICLS_SMALL;
    else cls = ICLS_MINI;
    return cls > max_cls ? max_cls : cls;
}

static int size_order(int w, int h, int max_cls, int out[ICLS_COUNT])
{
    int pref = icon_class_for(w, h, max_cls), n = 0;
    out[n++] = pref;
    for (int c = pref + 1; c <= max_cls; ++c) out[n++] = c;
    for (int c = pref - 1; c >= 0; --c) out[n++] = c;
    return n;
}

static int depth_order(int depth, int out[4])
{
    static const int direct[] = {IK_32, IK_8, IK_4, IK_1}, eight[] = {IK_8, IK_32, IK_4, IK_1}, four[] = {IK_4, IK_1};
    const int *o = depth >= 16 ? direct : depth == 8 ? eight : depth == 4 ? four : NULL;
    int n = depth >= 16 || depth == 8 ? 4 : depth == 4 ? 2 : 1;
    if (o) memcpy(out, o, sizeof(int) * (size_t)n);
    else out[0] = IK_1;
    return n;
}

int icon_pick(struct icon_src *s, int w, int h, int depth, struct icon_px *out)
{
    int order[ICLS_COUNT], kinds[4];
    int n = size_order(w, h, s->max_cls, order), nk = depth_order(depth, kinds);
    for (int i = 0; i < n; ++i) {
        int cls = order[i];
        for (int k = 0; k < nk; ++k) {
            int kind = kinds[k];
            int slot = icon_slot(cls, kind);
            if (slot < 0 && kind == IK_32) {
                slot = icon_slot(cls, IK_ARGB);
                kind = IK_ARGB;
            }
            struct icon_blob data, mask;
            if (!have(s, slot, &data)) continue;
            if (!icon_alloc(out, class_w[cls], class_h[cls], 1)) {
                icon_blob_free(&data);
                return 0;
            }
            if (kind == IK_1) {
                decode_image(out, IK_1, data.bytes);
                decode_bits_mask(out, data.bytes + icon_types[slot].bytes / 2);
                icon_blob_free(&data);
                return 1;
            }
            if (kind == IK_ARGB) {
                int count = out->w * out->h;
                for (int p = 0; p < count; ++p) {
                    for (int j = 0; j < 3; ++j) out->rgb[3 * p + j] = (uint16_t)(data.bytes[4 * p + 1 + j] * 257);
                    out->alpha[p] = data.bytes[4 * p];
                }
                icon_blob_free(&data);
                return 1;
            }
            int deep = kind == IK_32 && have(s, icon_slot(cls, IK_MASK), &mask);
            if (!deep && !have(s, icon_slot(cls, IK_1), &mask)) {
                icon_blob_free(&data);
                icon_free(out);
                continue;
            }
            decode_image(out, kind, data.bytes);
            if (deep) memcpy(out->alpha, mask.bytes, (size_t)(out->w * out->h));
            else decode_bits_mask(out, mask.bytes + icon_types[icon_slot(cls, IK_1)].bytes / 2);
            icon_blob_free(&data);
            icon_blob_free(&mask);
            return 1;
        }
    }
    return 0;
}

static void calc_mask(const uint8_t *image, int w, int h, uint8_t *mask)
{
    int rb = (w + 7) / 8;
    uint32_t src = gmemdup(image, (size_t)(rb * h)), dst = gcalloc(1, (size_t)(rb * h));
    if (src && dst) {
        uint32_t args[6] = {src, dst, (uint32_t)rb, (uint32_t)rb, (uint32_t)h, (uint32_t)((w + 15) / 16)};
        guest("_CalcMask", args, 6);
        memcpy(mask, g2h(dst), (size_t)(rb * h));
    }
    gfree(src);
    gfree(dst);
}

int icon_pick_mask(struct icon_src *s, int w, int h, struct icon_px *out)
{
    int order[ICLS_COUNT];
    int n = size_order(w, h, s->max_cls, order);
    for (int i = 0; i < n; ++i) {
        int cls = order[i], slot = icon_slot(cls, IK_1);
        struct icon_blob b;
        memset(&b, 0, sizeof(b));
        if (slot >= 0 && s->fetch(s, slot, &b)) {
            uint32_t full = icon_types[slot].bytes;
            if (b.size >= full || (s->method && b.size == full / 2)) {
                if (!icon_alloc(out, class_w[cls], class_h[cls], 0)) {
                    icon_blob_free(&b);
                    return 0;
                }
                if (b.size >= full) {
                    decode_bits_mask(out, b.bytes + full / 2);
                } else {
                    uint8_t *m = calloc(1, full / 2);
                    if (m) calc_mask(b.bytes, out->w, out->h, m);
                    if (m) decode_bits_mask(out, m);
                    free(m);
                }
                icon_blob_free(&b);
                return 1;
            }
            icon_blob_free(&b);
        }
        if (s->method) continue;
        int deep = icon_slot(cls, IK_MASK), argb = icon_slot(cls, IK_ARGB);
        int use = deep >= 0 ? deep : argb;
        if (use < 0 || !have(s, use, &b)) continue;
        if (!icon_alloc(out, class_w[cls], class_h[cls], 0)) {
            icon_blob_free(&b);
            return 0;
        }
        int count = out->w * out->h;
        for (int p = 0; p < count; ++p) out->alpha[p] = (use == deep ? b.bytes[p] : b.bytes[4 * p]) >= 128 ? 255 : 0;
        out->bits = 1;
        icon_blob_free(&b);
        return 1;
    }
    return 0;
}

static void axis(int d, int dsize, int ssize, int *lo, int *hi)
{
    if (ssize == dsize) {
        *lo = d;
        *hi = d + 1;
    } else if (ssize < dsize) {
        *lo = (int)(((int64_t)d * 2 + 1) * ssize / (2 * (int64_t)dsize));
        *hi = *lo + 1;
    } else {
        *lo = (int)((int64_t)d * ssize / dsize);
        *hi = (int)(((int64_t)(d + 1) * ssize + dsize - 1) / dsize);
        if (*hi <= *lo) *hi = *lo + 1;
    }
}

int icon_stretch(const struct icon_px *src, int w, int h, struct icon_px *out)
{
    if (!icon_alloc(out, w, h, src->rgb != NULL)) return 0;
    out->mono = src->mono;
    out->bits = src->bits;
    memcpy(out->ink, src->ink, sizeof(out->ink));
    memcpy(out->paper, src->paper, sizeof(out->paper));
    int *xl = malloc(sizeof(int) * (size_t)w), *xh = malloc(sizeof(int) * (size_t)w);
    if (!xl || !xh) {
        free(xl);
        free(xh);
        icon_free(out);
        return 0;
    }
    for (int x = 0; x < w; ++x) axis(x, w, src->w, &xl[x], &xh[x]);
    for (int y = 0; y < h; ++y) {
        int yl, yh;
        axis(y, h, src->h, &yl, &yh);
        for (int x = 0; x < w; ++x) {
            uint64_t sum[3] = {0, 0, 0}, a = 0, inside = 0, count = 0;
            for (int sy = yl; sy < yh; ++sy)
                for (int sx = xl[x]; sx < xh[x]; ++sx) {
                    int k = sy * src->w + sx;
                    if (src->rgb)
                        for (int j = 0; j < 3; ++j) sum[j] += src->rgb[3 * k + j];
                    a += src->alpha[k];
                    inside += src->alpha[k] != 0;
                    ++count;
                }
            int o = y * w + x;
            if (out->rgb)
                for (int j = 0; j < 3; ++j) out->rgb[3 * o + j] = (uint16_t)((sum[j] + count / 2) / count);
            if (src->bits) out->alpha[o] = inside * 2 >= count ? 255 : 0;
            else out->alpha[o] = (uint8_t)((a + count / 2) / count);
        }
    }
    free(xl);
    free(xh);
    return 1;
}

void icon_align(struct icon_px *p, int align)
{
    int left = p->w, top = p->h, right = -1, bottom = -1;
    for (int y = 0; y < p->h; ++y)
        for (int x = 0; x < p->w; ++x)
            if (p->alpha[y * p->w + x]) {
                if (x < left) left = x;
                if (x > right) right = x;
                if (y < top) top = y;
                if (y > bottom) bottom = y;
            }
    if (right < 0) return;
    int bw = right - left + 1, bh = bottom - top + 1, dx = 0, dy = 0;
    switch (align & 0x0c) {
    case kAlignHorizontalCenter: dx = (p->w - bw) / 2 - left; break;
    case kAlignLeft: dx = -left; break;
    case kAlignRight: dx = p->w - 1 - right; break;
    }
    switch (align & 0x03) {
    case kAlignVerticalCenter: dy = (p->h - bh) / 2 - top; break;
    case kAlignTop: dy = -top; break;
    case kAlignBottom: dy = p->h - 1 - bottom; break;
    }
    if (!dx && !dy) return;
    size_t n = (size_t)p->w * (size_t)p->h;
    uint8_t *alpha = calloc(n, 1);
    uint16_t *rgb = p->rgb ? calloc(n * 3, sizeof(uint16_t)) : NULL;
    if (!alpha || (p->rgb && !rgb)) {
        free(alpha);
        free(rgb);
        return;
    }
    for (int y = 0; y < p->h; ++y)
        for (int x = 0; x < p->w; ++x) {
            int tx = x + dx, ty = y + dy;
            if (tx < 0 || ty < 0 || tx >= p->w || ty >= p->h) continue;
            alpha[ty * p->w + tx] = p->alpha[y * p->w + x];
            if (rgb) memcpy(rgb + 3 * (ty * p->w + tx), p->rgb + 3 * (y * p->w + x), 6);
        }
    free(p->alpha);
    free(p->rgb);
    p->alpha = alpha;
    p->rgb = rgb;
}

int icon_label_rgb(int n, uint16_t rgb[3])
{
    static const uint16_t colours[8][3] = {{0, 0, 0},                {0xa800, 0xa800, 0xa800}, {0xb300, 0xd600, 0x4400},
                                           {0xbf00, 0x8c00, 0xd800}, {0x5700, 0xa100, 0xff00}, {0xef00, 0xda00, 0x4400},
                                           {0xfb00, 0x6200, 0x5900}, {0xf600, 0xa900, 0x4100}};
    int known = n >= 1 && n <= 7;
    memcpy(rgb, colours[known ? n : 0], 6);
    return known;
}

static void label_name(int n, uint8_t out[256])
{
    out[0] = 0;
    @autoreleasepool {
        NSArray *labels = [[NSWorkspace sharedWorkspace] fileLabels];
        if (n < 0 || (NSUInteger)n >= labels.count) return;
        CFStringRef s = (__bridge CFStringRef)labels[(NSUInteger)n];
        CFIndex used = 0, length = CFStringGetLength(s);
        CFStringGetBytes(s, CFRangeMake(0, length), kCFStringEncodingMacRoman, '?', false, out + 1, 255, &used);
        out[0] = (uint8_t)used;
    }
}

static int offline_dot(const struct icon_px *p, int x, int y)
{
    int row = p->h <= 16 ? y / 2 : y;
    return (x & 3) == (row & 1 ? 2 : 0);
}

static void icon_disable(struct icon_px *p)
{
    for (int k = 0; k < 3 * p->w * p->h; ++k) {
        uint32_t paper = p->mono ? p->paper[k % 3] + 1u : 65535;
        p->rgb[k] = (uint16_t)(((uint32_t)p->rgb[k] + paper) / 2);
    }
}

static void icon_select(struct icon_px *p)
{
    for (int k = 0; k < p->w * p->h; ++k) {
        uint16_t *c = p->rgb + 3 * k, top = c[0] > c[1] ? c[0] : c[1];
        if (c[2] > top) top = c[2];
        for (int j = 0; j < 3; ++j) c[j] = c[j] == top ? c[j] / 2 : c[j] / 4;
    }
}

static uint16_t label_tint(uint32_t c, uint32_t l, uint32_t top, int white)
{
    uint32_t keep = white ? top + top / 2 : top / 4;
    return (uint16_t)((uint64_t)c * (l + keep) / (top + keep));
}

void icon_transform(struct icon_px *p, int transform, int default_label)
{
    static const uint16_t open[3] = {0xcccc, 0xcccc, 0xffff};
    if (!p->rgb) return;
    int n = p->w * p->h, label = (transform >> 8) & 0x0f, state = transform & 3;
    int selected = (transform & kTransformSelected) != 0;
    if (label < 1 || label > 7) label = default_label;
    uint16_t l[3];
    int labelled = icon_label_rgb(label, l);
    uint16_t top = l[0] > l[1] ? l[0] : l[1];
    if (l[2] > top) top = l[2];
    for (int k = 0; k < n; ++k) {
        uint16_t *c = p->rgb + 3 * k;
        int white = c[0] == 65535 && c[1] == 65535 && c[2] == 65535;
        for (int j = 0; j < 3; ++j) {
            if (p->mono) c[j] = (uint16_t)(((uint32_t)(labelled ? l : p->ink)[j] * (65535u - c[j]) + (uint32_t)p->paper[j] * c[j]) / 65535);
            else if (labelled) c[j] = label_tint(c[j], l[j], top, white);
        }
        if (!p->alpha[k]) continue;
        int dot = offline_dot(p, k % p->w, k / p->w);
        if (state == kTransformOpen) memcpy(c, dot ? l : open, 6);
        else if (state == kTransformOffline && dot) memset(c, 0, 6);
    }
    if (state == kTransformDisabled && (p->mono || !selected)) icon_disable(p);
    if (selected) icon_select(p);
    if (state == kTransformDisabled && !p->mono && selected) icon_disable(p);
}

void icon_ref_transform(struct icon_px *p, int transform, const uint16_t *label_rgb, int in_port)
{
    static const uint16_t open[3] = {0xcccc, 0xcccc, 0xffff};
    static const uint8_t labels[8][3] = {{255, 255, 255},    {0xfe, 0xfe, 0xfe}, {0xdc, 0xfe, 0x6f}, {0xe9, 0xb8, 0xfe},
                                         {0x82, 0xb8, 0xfe}, {0xfe, 0xeb, 0x5e}, {0xfe, 0x8d, 0x87}, {0xfe, 0xbd, 0x66}};
    if (!p->rgb) return;
    int n = p->w * p->h, label = (transform >> 8) & 0x0f, state = transform & 3;
    uint32_t tint[3] = {255, 255, 255};
    if (label >= 1 && label <= 7) {
        uint32_t top = 0;
        for (int j = 0; label_rgb && j < 3; ++j) top = label_rgb[j] > top ? label_rgb[j] : top;
        for (int j = 0; j < 3; ++j) {
            if (label_rgb) tint[j] = top ? 109 + 145u * label_rgb[j] / top : 254;
            else if (in_port) tint[j] = labels[label][j];
        }
    }
    for (int k = 0; k < n; ++k) {
        uint16_t *c = p->rgb + 3 * k;
        if (p->alpha[k] && (state == kTransformOpen || state == kTransformOffline)) {
            int x = k % p->w, y = k / p->w, dot = (x & 3) == (y & 1 ? 0 : 2);
            if (dot) memset(c, 0, 6);
            else if (state == kTransformOpen) memcpy(c, open, 6);
            if (dot || state == kTransformOpen) p->alpha[k] = 255;
        }
        for (int j = 0; j < 3; ++j) {
            uint32_t v = c[j] * tint[j] / 255;
            if (state == kTransformDisabled) v = (v + 65535) / 2;
            if (transform & kTransformSelected) v /= 2;
            c[j] = (uint16_t)v;
        }
    }
}

static uint16_t blend16(uint16_t s, uint16_t d, int a)
{
    unsigned s8 = s >> 8, d8 = d >> 8;
    return (uint16_t)(((s8 * (unsigned)a + d8 * (255u - (unsigned)a) + 127) / 255) * 257);
}

int icon_draw_port(const struct icon_px *p, const int16_t r[4])
{
    uint32_t port = qt_current_port();
    struct qt_pixels dst;
    if (!port || !qt_port_pixels(port, &dst) || !dst.base) return 0;
    struct qrgn clip;
    qrgn_init(&clip);
    qd_port_clip(port, &clip);
    int16_t area[4] = {r[0], r[1], qd_clamp16(r[0] + p->h), qd_clamp16(r[1] + p->w)};
    qrgn_sect_rect(&clip, area);
    int bits = qd_px_bits(&dst), five = bits == 16 && dst.format != k2vuyPixelFormat && dst.format != kYUVSPixelFormat;
    int drawn = 0;
    for (int at = 0; at < clip.len; at += 3 + 2 * clip.data[at + 2]) {
        for (int k = 0; k < clip.data[at + 2]; ++k) {
            for (int v = clip.data[at]; v < clip.data[at + 1]; ++v) {
                for (int h = clip.data[at + 3 + 2 * k]; h < clip.data[at + 4 + 2 * k]; ++h) {
                    int o = (v - r[0]) * p->w + (h - r[1]);
                    int a = p->alpha[o];
                    if (!a) continue;
                    int dx = h - dst.bounds[1], dy = v - dst.bounds[0];
                    const uint16_t *s = p->rgb + 3 * o;
                    uint32_t raw;
                    if (a == 255) {
                        raw = qd_px_from_rgb(&dst, s);
                    } else if (five) {
                        uint32_t d = qd_px_get(&dst, dx, dy);
                        raw = 0;
                        for (int j = 0; j < 3; ++j) {
                            unsigned d5 = (d >> (10 - 5 * j)) & 31, s5 = s[j] >> 11;
                            raw |= ((s5 * (unsigned)a + d5 * (255u - (unsigned)a) + 127) / 255) << (10 - 5 * j);
                        }
                    } else {
                        uint16_t d[3], out[3];
                        qd_px_rgb(&dst, qd_px_get(&dst, dx, dy), d);
                        for (int j = 0; j < 3; ++j) out[j] = blend16(s[j], d[j], a);
                        raw = qd_px_from_rgb(&dst, out);
                    }
                    qd_px_put(&dst, dx, dy, raw);
                    drawn = 1;
                }
            }
        }
    }
    qrgn_free(&clip);
    if (drawn) qt_port_drawn(port, area);
    return drawn;
}

int icon_cg_flipped(CGContextRef cg) { return CGContextGetCTM(cg).d < 0; }

static void release_pixels(void *info, const void *data, size_t size)
{
    (void)info;
    (void)size;
    free((void *)data);
}

static CGImageRef px_image(const struct icon_px *p, uint32_t flags)
{
    if (!p->alpha) return NULL;
    size_t n = (size_t)p->w * (size_t)p->h;
    uint8_t *px = malloc(n * 4);
    if (!px) return NULL;
    for (size_t k = 0; k < n; ++k) {
        unsigned a = (flags & kPlotIconRefNoMask) ? 255 : p->alpha[k];
        for (int j = 0; j < 3; ++j) {
            unsigned c = (flags & kPlotIconRefNoImage) || !p->rgb ? 0 : p->rgb[3 * k + j] >> 8;
            px[4 * k + j] = (uint8_t)((c * p->alpha[k] + 127) / 255);
        }
        px[4 * k + 3] = (uint8_t)a;
    }
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, px, n * 4, release_pixels);
    CGImageRef image = provider ? CGImageCreate((size_t)p->w, (size_t)p->h, 8, 32, (size_t)p->w * 4, space,
                                                kCGImageAlphaPremultipliedLast | kCGBitmapByteOrderDefault, provider, NULL,
                                                false, kCGRenderingIntentDefault)
                                : NULL;
    if (provider) CGDataProviderRelease(provider);
    else free(px);
    CGColorSpaceRelease(space);
    return image;
}

CGImageRef icon_px_image(struct icon_px *p)
{
    CGImageRef image = px_image(p, 0);
    icon_free(p);
    return image;
}

void icon_draw_cg(CGContextRef cg, CGRect r, const struct icon_px *p, uint32_t flags, int upright)
{
    if (!cg) return;
    CGImageRef image = px_image(p, flags);
    if (image) {
        CGContextSaveGState(cg);
        if (upright && icon_cg_flipped(cg)) {
            CGContextTranslateCTM(cg, r.origin.x, r.origin.y + r.size.height);
            CGContextScaleCTM(cg, 1, -1);
            r.origin = CGPointZero;
        }
        CGContextSetInterpolationQuality(cg, kCGInterpolationNone);
        CGContextDrawImage(cg, r, image);
        CGContextRestoreGState(cg);
        CGImageRelease(image);
    }
}

void icon_region(const struct icon_px *p, int h0, int v0, struct qrgn *out)
{
    struct qrgn_builder b;
    qrgn_begin(&b, out);
    for (int y = 0; p->alpha && y < p->h; ++y) {
        int run = -1;
        for (int x = 0; x <= p->w; ++x) {
            int on = x < p->w && p->alpha[y * p->w + x] >= 128;
            if (on && run < 0) run = x;
            if (!on && run >= 0) {
                qrgn_span(&b, h0 + run, h0 + x);
                run = -1;
            }
        }
        qrgn_row(&b, v0 + y, v0 + y + 1);
    }
    qrgn_end(&b);
}

int icon_hit_point(const struct icon_px *p, int x, int y)
{
    return p->alpha && x >= 0 && y >= 0 && x < p->w && y < p->h && p->alpha[y * p->w + x] >= 128;
}

int icon_hit_rect(const struct icon_px *p, int left, int top, int right, int bottom)
{
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > p->w) right = p->w;
    if (bottom > p->h) bottom = p->h;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x)
            if (p->alpha[y * p->w + x] >= 128) return 1;
    return 0;
}

int icon_render(struct icon_src *s, int w, int h, int depth, struct icon_px *out)
{
    struct icon_px member;
    if (!icon_pick(s, w, h, depth, &member)) return 0;
    int ok = icon_stretch(&member, w, h, out);
    icon_free(&member);
    return ok;
}

int icon_render_mask(struct icon_src *s, int w, int h, struct icon_px *out)
{
    struct icon_px member;
    if (!icon_pick_mask(s, w, h, &member)) return 0;
    int ok = icon_stretch(&member, w, h, out);
    icon_free(&member);
    return ok;
}

static void read_rect(uint32_t a, int16_t r[4]) { qd_read_rect(a, r); }

static uint32_t suite_kind(uint32_t s)
{
    if (!handle_valid(s) || !gr32(s) || s32_handle_size(s) < SUITE_SIZE) return 0;
    uint32_t sig = gr32(gr32(s));
    return sig == SIG_SUITE || sig == SIG_CACHE ? sig : 0;
}

int icon_suite_valid(uint32_t h) { return suite_kind(h) != 0; }

uint32_t icon_suite_new(uint32_t signature)
{
    uint32_t s = s32_handle_new(SUITE_SIZE, 1);
    if (s) gw32(gr32(s), signature);
    return s;
}

uint32_t icon_suite_slot(uint32_t suite, int slot) { return gr32(gr32(suite) + S_SLOTS + 4 * (uint32_t)slot); }

void icon_suite_set_slot(uint32_t suite, int slot, uint32_t h) { gw32(gr32(suite) + S_SLOTS + 4 * (uint32_t)slot, h); }

static int handle_blob(uint32_t h, struct icon_blob *out)
{
    memset(out, 0, sizeof(*out));
    if (!h) return 0;
    if (!gr32(h)) guest("_LoadResource", &h, 1);
    if (!gr32(h)) return 0;
    uint32_t n = s32_handle_size(h);
    out->bytes = malloc(n ? n : 1);
    if (!out->bytes) return 0;
    memcpy(out->bytes, g2h(gr32(h)), n);
    out->size = n;
    return 1;
}

static int suite_fetch(struct icon_src *s, int slot, struct icon_blob *out)
{
    if (slot >= ICON_SLOTS) return 0;
    uint32_t h = icon_suite_slot(s->suite, slot);
    if (!h && s->cache) {
        uint32_t getter = gr32(gr32(s->suite) + S_GETTER);
        if (getter) {
            uint32_t args[2] = {icon_types[slot].type, gr32(gr32(s->suite) + S_DATA)};
            h = (uint32_t)cpu_call(getter, args, 2);
            if (h) icon_suite_set_slot(s->suite, slot, h);
        }
    }
    return handle_blob(h, out);
}

static void suite_src(struct icon_src *s, uint32_t suite)
{
    memset(s, 0, sizeof(*s));
    s->fetch = suite_fetch;
    s->max_cls = ICLS_HUGE;
    s->suite = suite;
    s->cache = suite_kind(suite) == SIG_CACHE;
}

uint32_t icon_suite_from_resources(int16_t id, uint32_t selector)
{
    uint32_t s = icon_suite_new(SIG_SUITE);
    for (int k = 0; s && k < ICON_SLOTS; ++k) {
        if (!(icon_types[k].selector & selector)) continue;
        uint32_t h = carbon_get_resource(icon_types[k].type, id);
        if (h) icon_suite_set_slot(s, k, h);
    }
    return s;
}

uint32_t icon_suite_in_file(int16_t res_file, int16_t id)
{
    uint32_t saved = guest("_CurResFile", NULL, 0) & 0xffff, use = (uint32_t)(int32_t)res_file;
    if (res_file >= 0) guest("_UseResFile", &use, 1);
    uint32_t suite = icon_suite_from_resources(id, kSelectorAllAvailableData);
    use = (uint32_t)(int32_t)(int16_t)saved;
    if (res_file >= 0) guest("_UseResFile", &use, 1);
    return suite;
}

void icon_suite_dispose(uint32_t suite, int data)
{
    if (data)
        for (int k = 0; k < ICON_SLOTS; ++k) {
            uint32_t h = icon_suite_slot(suite, k);
            if (h && !is_resource_handle(h)) s32_handle_dispose(h);
        }
    s32_handle_dispose(suite);
}

static int suite_empty(uint32_t suite)
{
    for (int k = 0; k < ICON_SLOTS; ++k)
        if (icon_suite_slot(suite, k)) return 0;
    return 1;
}

static int16_t suite_label(uint32_t suite) { return (int16_t)gr16(gr32(suite) + S_LABEL); }

static int32_t plot_member(struct icon_px *member, const int16_t r[4], int align, int transform, int label)
{
    int w = r[3] - r[1], h = r[2] - r[0];
    if (w <= 0 || h <= 0) return noErr;
    struct icon_px px;
    if (!icon_stretch(member, w, h, &px)) return memFullErr;
    icon_align(&px, align);
    if (px.mono) {
        uint32_t rec = qd_current_rec();
        qd_port_fg_rgb(rec, px.ink);
        qd_port_bk_rgb(rec, px.paper);
    }
    icon_transform(&px, transform, label);
    icon_draw_port(&px, r);
    icon_free(&px);
    return noErr;
}

static int32_t plot_src(struct icon_src *s, const int16_t r[4], int align, int transform, int label)
{
    int w = r[3] - r[1], h = r[2] - r[0];
    struct icon_px member;
    if (!icon_pick(s, w > 0 ? w : 0, h > 0 ? h : 0, icon_port_depth(), &member)) return noMaskFoundErr;
    int32_t err = plot_member(&member, r, align, transform, label);
    icon_free(&member);
    return err;
}

static int mask_src(struct icon_src *s, const int16_t r[4], int align, struct icon_px *out)
{
    int w = r[3] - r[1], h = r[2] - r[0];
    if (w <= 0 || h <= 0) return 0;
    if (!icon_render_mask(s, w, h, out)) return 0;
    icon_align(out, align);
    return 1;
}

static int32_t region_src(struct icon_src *s, uint32_t rgn, const int16_t r[4], int align)
{
    struct icon_px px;
    struct qrgn out;
    qrgn_init(&out);
    int found = mask_src(s, r, align, &px);
    if (found) {
        icon_region(&px, r[1], r[0], &out);
        icon_free(&px);
    }
    struct icon_px probe;
    if (!found && (r[3] <= r[1] || r[2] <= r[0]) && icon_pick_mask(s, 1, 1, &probe)) {
        icon_free(&probe);
        found = 1;
    }
    if (found) qd_rgn_write(rgn, &out);
    qrgn_free(&out);
    return found ? noErr : noMaskFoundErr;
}

static int point_src(struct icon_src *s, uint32_t pt, const int16_t r[4], int align)
{
    int16_t v = (int16_t)(pt & 0xffff), h = (int16_t)(pt >> 16);
    struct icon_px px;
    if (!mask_src(s, r, align, &px)) return 0;
    int hit = icon_hit_point(&px, h - r[1], v - r[0]);
    icon_free(&px);
    return hit;
}

static int rect_src(struct icon_src *s, const int16_t t[4], const int16_t r[4], int align)
{
    struct icon_px px;
    if (!mask_src(s, r, align, &px)) return 0;
    int hit = icon_hit_rect(&px, t[1] - r[1], t[0] - r[0], t[3] - r[1], t[2] - r[0]);
    icon_free(&px);
    return hit;
}

#define SUITE_ARG(var, index, fail)                                                                                    \
    uint32_t var = A(c, index);                                                                                        \
    if (!suite_kind(var)) {                                                                                            \
        R32(c, (uint32_t)(fail));                                                                                      \
        return;                                                                                                        \
    }

BRIDGE(b_NewIconSuite)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t s = icon_suite_new(SIG_SUITE);
    if (!s) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    gw32(A(c, 0), s);
    R32(c, noErr);
}

BRIDGE(b_AddIconToSuite)
{
    SUITE_ARG(suite, 1, paramErr);
    int slot = icon_slot_of(A(c, 2));
    if (slot < 0 || slot >= ICON_SLOTS) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    icon_suite_set_slot(suite, slot, A(c, 0));
    R32(c, noErr);
}

BRIDGE(b_GetIconFromSuite)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    SUITE_ARG(suite, 1, paramErr);
    int slot = icon_slot_of(A(c, 2));
    if (slot < 0 || slot >= ICON_SLOTS) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw32(A(c, 0), icon_suite_slot(suite, slot));
    R32(c, noErr);
}

BRIDGE(b_ForEachIconDo)
{
    SUITE_ARG(suite, 0, paramErr);
    uint32_t selector = A(c, 1), action = A(c, 2);
    static const uint32_t order[ICON_SLOTS] = {'ICN#', 'icl4', 'icl8', 'ics#', 'ics4', 'ics8', 'icm#', 'icm4', 'icm8',
                                               'il32', 'l8mk', 'is32', 's8mk', 'ich#', 'ich4', 'ich8', 'ih32', 'h8mk'};
    for (int i = 0; action && i < ICON_SLOTS; ++i) {
        int k = icon_slot_of(order[i]);
        if (!(icon_types[k].selector & selector)) continue;
        uint32_t args[3] = {icon_types[k].type, gr32(suite) + S_SLOTS + 4 * (uint32_t)k, A(c, 3)};
        int16_t err = (int16_t)cpu_call(action, args, 3);
        if (err) {
            R32(c, (uint32_t)(int32_t)err);
            return;
        }
    }
    R32(c, noErr);
}

BRIDGE(b_GetIconSuite)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t s = icon_suite_from_resources((int16_t)A(c, 1), A(c, 2));
    if (!s) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    gw32(A(c, 0), s);
    R32(c, noErr);
}

BRIDGE(b_DisposeIconSuite)
{
    SUITE_ARG(suite, 0, paramErr);
    icon_suite_dispose(suite, (uint8_t)A(c, 1) != 0);
    R32(c, noErr);
}

BRIDGE(b_GetSuiteLabel)
{
    SUITE_ARG(suite, 0, 0);
    R32(c, (uint32_t)(int32_t)suite_label(suite));
}

BRIDGE(b_SetSuiteLabel)
{
    SUITE_ARG(suite, 0, paramErr);
    int16_t label = (int16_t)A(c, 1);
    if (label < -1 || label > 7) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw16(gr32(suite) + S_LABEL, (uint8_t)label);
    R32(c, noErr);
}

static int16_t suite_alignment(uint32_t suite, int16_t align)
{
    if (align == kAlignNone && suite_kind(suite) == SIG_CACHE) return (int16_t)gr16(gr32(suite) + S_ALIGN);
    return align;
}

BRIDGE(b_PlotIconSuite)
{
    SUITE_ARG(suite, 3, paramErr);
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 0), r);
    struct icon_src s;
    suite_src(&s, suite);
    R32(c, (uint32_t)plot_src(&s, r, suite_alignment(suite, (int16_t)A(c, 1)), (int16_t)A(c, 2), suite_label(suite)));
}

BRIDGE(b_IconSuiteToRgn)
{
    SUITE_ARG(suite, 3, paramErr);
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 1), r);
    struct icon_src s;
    suite_src(&s, suite);
    R32(c, (uint32_t)region_src(&s, A(c, 0), r, suite_alignment(suite, (int16_t)A(c, 2))));
}

BRIDGE(b_PtInIconSuite)
{
    SUITE_ARG(suite, 3, 0);
    if (!A(c, 1)) {
        R32(c, 0);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 1), r);
    struct icon_src s;
    suite_src(&s, suite);
    R32(c, (uint32_t)point_src(&s, A(c, 0), r, suite_alignment(suite, (int16_t)A(c, 2))));
}

BRIDGE(b_RectInIconSuite)
{
    SUITE_ARG(suite, 3, 0);
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, 0);
        return;
    }
    int16_t t[4], r[4];
    read_rect(A(c, 0), t);
    read_rect(A(c, 1), r);
    struct icon_src s;
    suite_src(&s, suite);
    R32(c, (uint32_t)rect_src(&s, t, r, suite_alignment(suite, (int16_t)A(c, 2))));
}

static uint32_t id_suite(int16_t id, int *empty)
{
    uint32_t suite = icon_suite_from_resources(id, kSelectorAllAvailableData);
    *empty = !suite || suite_empty(suite);
    return suite;
}

BRIDGE(b_PlotIconID)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int empty;
    uint32_t suite = id_suite((int16_t)A(c, 3), &empty);
    int32_t err = noMaskFoundErr;
    if (!empty) {
        int16_t r[4];
        read_rect(A(c, 0), r);
        struct icon_src s;
        suite_src(&s, suite);
        err = plot_src(&s, r, (int16_t)A(c, 1), (int16_t)A(c, 2), 0);
    }
    if (suite) icon_suite_dispose(suite, 0);
    R32(c, (uint32_t)err);
}

BRIDGE(b_IconIDToRgn)
{
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int empty;
    uint32_t suite = id_suite((int16_t)A(c, 3), &empty);
    int16_t r[4];
    read_rect(A(c, 1), r);
    int32_t err;
    if (empty) {
        err = noMaskFoundErr;
    } else {
        struct icon_src s;
        suite_src(&s, suite);
        err = region_src(&s, A(c, 0), r, (int16_t)A(c, 2));
    }
    if (suite) icon_suite_dispose(suite, 0);
    R32(c, (uint32_t)err);
}

BRIDGE(b_PtInIconID)
{
    int empty;
    if (!A(c, 1)) {
        R32(c, 0);
        return;
    }
    uint32_t suite = id_suite((int16_t)A(c, 3), &empty);
    int16_t r[4];
    read_rect(A(c, 1), r);
    int hit = 0;
    if (!empty) {
        struct icon_src s;
        suite_src(&s, suite);
        hit = point_src(&s, A(c, 0), r, (int16_t)A(c, 2));
    }
    if (suite) icon_suite_dispose(suite, 0);
    R32(c, (uint32_t)hit);
}

BRIDGE(b_RectInIconID)
{
    int empty;
    if (!A(c, 0) || !A(c, 1)) {
        R32(c, 0);
        return;
    }
    uint32_t suite = id_suite((int16_t)A(c, 3), &empty);
    int16_t t[4], r[4];
    read_rect(A(c, 0), t);
    read_rect(A(c, 1), r);
    int hit = 0;
    if (!empty) {
        struct icon_src s;
        suite_src(&s, suite);
        hit = rect_src(&s, t, r, (int16_t)A(c, 2));
    }
    if (suite) icon_suite_dispose(suite, 0);
    R32(c, (uint32_t)hit);
}

BRIDGE(b_GetLabel)
{
    int16_t n = (int16_t)A(c, 0);
    if (n < 0 || n > 7) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint16_t rgb[3];
    icon_label_rgb(n, rgb);
    if (A(c, 1))
        for (int j = 0; j < 3; ++j) gw16(A(c, 1) + 2 * (uint32_t)j, rgb[j]);
    if (A(c, 2)) {
        uint8_t name[256];
        label_name(n, name);
        memcpy(g2h(A(c, 2)), name, (size_t)name[0] + 1);
    }
    R32(c, noErr);
}

BRIDGE(b_GetIcon) { R32(c, carbon_get_resource('ICON', (int16_t)A(c, 0))); }

static int one_bit_member(const uint8_t *bytes, int w, int h, const uint8_t *mask, struct icon_px *out)
{
    if (!icon_alloc(out, w, h, 1)) return 0;
    decode_image(out, IK_1, bytes);
    decode_bits_mask(out, mask ? mask : bytes);
    return 1;
}

BRIDGE(b_PlotIcon)
{
    uint32_t h = A(c, 1), port = qt_current_port();
    if (!A(c, 0) || !h || !gr32(h) || s32_handle_size(h) < 128 || !port) return;
    uint32_t bitmap = gcalloc(1, 14 + 8);
    if (!bitmap) return;
    gw32(bitmap, gr32(h));
    gw16(bitmap + 4, 4);
    int16_t bounds[4] = {0, 0, 32, 32};
    qd_write_rect(bitmap + 6, bounds);
    qd_write_rect(bitmap + 14, bounds);
    uint32_t dst = guest("_GetPortBitMapForCopyBits", &port, 1);
    uint32_t args[6] = {bitmap, dst, bitmap + 14, A(c, 0), QD_SRC_COPY, 0};
    if (dst) guest("_CopyBits", args, 6);
    gfree(bitmap);
}

BRIDGE(b_PlotIconHandle)
{
    uint32_t h = A(c, 3);
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct icon_blob b;
    if (!handle_blob(h, &b) || b.size < 128) {
        R32(c, b.bytes ? noErr : (uint32_t)noMaskFoundErr);
        icon_blob_free(&b);
        return;
    }
    struct icon_px member;
    int ok = one_bit_member(b.bytes, 32, 32, b.size >= 256 ? b.bytes + 128 : NULL, &member);
    icon_blob_free(&b);
    int16_t r[4];
    read_rect(A(c, 0), r);
    int32_t err = ok ? plot_member(&member, r, (int16_t)A(c, 1), (int16_t)A(c, 2), 0) : memFullErr;
    icon_free(&member);
    R32(c, (uint32_t)err);
}

BRIDGE(b_PlotSICNHandle)
{
    uint32_t h = A(c, 3);
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct icon_blob b;
    if (!handle_blob(h, &b) || b.size < 32) {
        R32(c, b.bytes ? noErr : (uint32_t)noMaskFoundErr);
        icon_blob_free(&b);
        return;
    }
    struct icon_px member;
    int ok = one_bit_member(b.bytes, 16, 16, b.size >= 64 ? b.bytes + 32 : NULL, &member);
    icon_blob_free(&b);
    int16_t r[4];
    read_rect(A(c, 0), r);
    int32_t err = ok ? plot_member(&member, r, (int16_t)A(c, 1), (int16_t)A(c, 2), 0) : memFullErr;
    icon_free(&member);
    R32(c, (uint32_t)err);
}

static uint32_t depth_format(int depth)
{
    switch (depth) {
    case 1: return QD_K1_MONO;
    case 2: return QD_K2_INDEXED;
    case 4: return QD_K4_INDEXED;
    case 8: return k8IndexedPixelFormat;
    case 16: return k16BE555PixelFormat;
    case 32: return k32ARGBPixelFormat;
    }
    return 0;
}

static int cicon_member(uint32_t h, int use_bitmap, struct icon_px *out)
{
    if (!h || !gr32(h) || s32_handle_size(h) < CICON_MASK_DATA) return 0;
    uint32_t base = gr32(h);
    int16_t bounds[4];
    qd_read_rect(base + 6, bounds);
    int w = bounds[3] - bounds[1], height = bounds[2] - bounds[0];
    int pm_rb = gr16(base + 4) & 0x3fff, depth = (int16_t)gr16(base + 32);
    int mask_rb = gr16(base + CICON_MASK + 4) & 0x3fff, bmap_rb = gr16(base + CICON_BMAP + 4) & 0x3fff;
    uint32_t need = CICON_MASK_DATA + (uint32_t)(mask_rb + bmap_rb) * (uint32_t)(height > 0 ? height : 0);
    if (w <= 0 || height <= 0 || mask_rb * 8 < w || s32_handle_size(h) < need) return 0;
    uint32_t mask = base + CICON_MASK_DATA, bmap = mask + (uint32_t)(mask_rb * height);
    gw32(base + CICON_MASK, mask);
    gw32(base + CICON_BMAP, bmap_rb ? bmap : 0);
    if (!icon_alloc(out, w, height, 1)) return 0;
    if (use_bitmap && bmap_rb * 8 >= w) {
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < w; ++x) {
                uint16_t v = bit_at(g2h(bmap + (uint32_t)(y * bmap_rb)), x) ? 0 : 0xffff;
                uint16_t *o = out->rgb + 3 * (y * w + x);
                o[0] = o[1] = o[2] = v;
            }
        out->mono = 1;
    } else {
        uint32_t data = gr32(base + CICON_DATA);
        struct qt_pixels px;
        memset(&px, 0, sizeof(px));
        px.format = depth_format(depth);
        px.row_bytes = pm_rb;
        px.ctab = gr32(base + 42);
        px.base = data && gr32(data) && s32_handle_size(data) >= (uint32_t)(pm_rb * height) ? g2h(gr32(data)) : NULL;
        if (!px.base || !px.format || pm_rb * 8 < w * qd_format_bits(px.format)) {
            icon_free(out);
            return 0;
        }
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < w; ++x) qd_px_rgb(&px, qd_px_get(&px, x, y), out->rgb + 3 * (y * w + x));
        out->mono = depth == 1;
    }
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < w; ++x) out->alpha[y * w + x] = bit_at(g2h(mask + (uint32_t)(y * mask_rb)), x) ? 255 : 0;
    out->bits = 1;
    return 1;
}

BRIDGE(b_PlotCIcon)
{
    if (!A(c, 0) || !A(c, 1)) return;
    int depth = icon_port_depth();
    struct icon_px member;
    if (!cicon_member(A(c, 1), depth <= 2, &member)) return;
    int16_t r[4];
    read_rect(A(c, 0), r);
    int w = r[3] - r[1], h = r[2] - r[0];
    struct icon_px px;
    if (w > 0 && h > 0 && icon_stretch(&member, w, h, &px)) {
        if (px.mono) {
            uint32_t rec = qd_current_rec();
            qd_port_fg_rgb(rec, px.ink);
            qd_port_bk_rgb(rec, px.paper);
            icon_transform(&px, kTransformNone, 0);
        }
        icon_draw_port(&px, r);
        icon_free(&px);
    }
    icon_free(&member);
}

BRIDGE(b_PlotCIconHandle)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!A(c, 3)) {
        R32(c, noErr);
        return;
    }
    struct icon_px member;
    if (!cicon_member(A(c, 3), 0, &member)) {
        R32(c, (uint32_t)noMaskFoundErr);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 0), r);
    int32_t err = plot_member(&member, r, (int16_t)A(c, 1), (int16_t)A(c, 2), 0);
    icon_free(&member);
    R32(c, (uint32_t)err);
}

static void put_rect_be(uint32_t a, const uint8_t *p)
{
    int16_t r[4];
    for (int k = 0; k < 4; ++k) r[k] = (int16_t)qt_be16(p + 2 * k);
    qd_write_rect(a, r);
}

static uint32_t cicon_from_bytes(const uint8_t *p, uint32_t n)
{
    if (n < CICON_MASK_DATA) return 0;
    int height = (int16_t)qt_be16(p + 10) - (int16_t)qt_be16(p + 6);
    uint32_t pm_rb = qt_be16(p + 4) & 0x3fff, mask_rb = qt_be16(p + CICON_MASK + 4) & 0x3fff,
             bmap_rb = qt_be16(p + CICON_BMAP + 4) & 0x3fff;
    if (height < 0) height = 0;
    uint32_t mask_bytes = mask_rb * (uint32_t)height, bmap_bytes = bmap_rb * (uint32_t)height;
    uint32_t table = CICON_MASK_DATA + mask_bytes + bmap_bytes;
    if (n < table + 8) {
        return 0;
    }
    int entries = (int16_t)qt_be16(p + table + 6) + 1;
    if (entries < 0) entries = 0;
    uint32_t pixels = table + 8 + 8 * (uint32_t)entries, pixel_bytes = pm_rb * (uint32_t)height;
    if (n < pixels + pixel_bytes) {
        return 0;
    }
    uint32_t h = s32_handle_new(CICON_MASK_DATA + mask_bytes + bmap_bytes, 1);
    uint32_t ctab = s32_handle_new(8 + 8 * (uint32_t)entries, 1);
    uint32_t data = icon_handle_from(p + pixels, pixel_bytes);
    if (!h || !ctab || !data) {
        if (h) s32_handle_dispose(h);
        if (ctab) s32_handle_dispose(ctab);
        if (data) s32_handle_dispose(data);
        return 0;
    }
    uint32_t t = gr32(ctab), seed = qt_be32(p + table);
    gw32(t, seed ? seed : qd_new_seed());
    gw16(t + 4, qt_be16(p + table + 4));
    gw16(t + 6, qt_be16(p + table + 6));
    for (int k = 0; k < entries; ++k)
        for (int j = 0; j < 4; ++j) gw16(t + 8 + 8 * (uint32_t)k + 2 * (uint32_t)j, qt_be16(p + table + 8 + 8 * k + 2 * j));
    uint32_t base = gr32(h);
    gw32(base, 0);
    gw16(base + 4, qt_be16(p + 4));
    put_rect_be(base + 6, p + 6);
    gw16(base + 14, qt_be16(p + 14));
    gw16(base + 16, qt_be16(p + 16));
    gw32(base + 18, qt_be32(p + 18));
    gw32(base + 22, qt_be32(p + 22));
    gw32(base + 26, qt_be32(p + 26));
    for (int k = 30; k <= 36; k += 2) gw16(base + (uint32_t)k, qt_be16(p + k));
    gw32(base + 38, depth_format((int16_t)qt_be16(p + 32)));
    gw32(base + 42, ctab);
    gw32(base + 46, 0);
    for (int k = 0; k < 2; ++k) {
        uint32_t at = k ? CICON_BMAP : CICON_MASK;
        gw16(base + at + 4, qt_be16(p + at + 4));
        put_rect_be(base + at + 6, p + at + 6);
    }
    gw32(base + CICON_DATA, data);
    memcpy(g2h(base + CICON_MASK_DATA), p + CICON_MASK_DATA, mask_bytes + bmap_bytes);
    gw32(base + CICON_MASK, base + CICON_MASK_DATA);
    gw32(base + CICON_BMAP, bmap_rb ? base + CICON_MASK_DATA + mask_bytes : 0);
    return h;
}

BRIDGE(b_GetCIcon)
{
    uint32_t n = 0;
    uint8_t *stored = s32_resource_stored('cicn', (int16_t)A(c, 0), &n);
    R32(c, stored ? cicon_from_bytes(stored, n) : 0);
    free(stored);
}

BRIDGE(b_DisposeCIcon)
{
    uint32_t h = A(c, 0);
    if (!h || !gr32(h) || s32_handle_size(h) < CICON_MASK_DATA) {
        if (h) s32_handle_dispose(h);
        return;
    }
    uint32_t base = gr32(h), data = gr32(base + CICON_DATA), ctab = gr32(base + 42);
    if (data) s32_handle_dispose(data);
    if (ctab) s32_handle_dispose(ctab);
    s32_handle_dispose(h);
}

static uint32_t be32_at(const uint8_t *p) { return qt_be32(p); }

uint32_t icon_family_valid(const uint8_t *p, uint32_t size)
{
    if (!p || size < 8 || be32_at(p) != 'icns') return 0;
    uint32_t total = be32_at(p + 4);
    return total >= 8 && total <= size ? total : 0;
}

int icon_family_find(const uint8_t *p, uint32_t total, uint32_t type, uint32_t *offset, uint32_t *length)
{
    for (uint32_t at = 8; at + 8 <= total;) {
        uint32_t n = be32_at(p + at + 4);
        if (n < 8 || n > total - at) break;
        if (be32_at(p + at) == type) {
            *offset = at + 8;
            *length = n - 8;
            return 1;
        }
        at += n;
    }
    return 0;
}

static int unpack32(uint32_t type, const uint8_t *in, uint32_t n, uint32_t raw, uint8_t *out)
{
    uint32_t pixels = raw / 4, at = 0;
    if (type == 'it32' && n >= 4 && !in[0] && !in[1] && !in[2] && !in[3]) at = 4;
    for (uint32_t k = 0; k < pixels; ++k) out[4 * k] = 0;
    for (int ch = 0; ch < 3; ++ch) {
        uint32_t k = 0;
        while (k < pixels) {
            if (at >= n) return 0;
            unsigned b = in[at++];
            if (b < 0x80) {
                uint32_t count = b + 1;
                if (count > n - at || count > pixels - k) return 0;
                for (uint32_t i = 0; i < count; ++i) out[4 * (k++) + 1 + (uint32_t)ch] = in[at++];
            } else {
                uint32_t count = b - 125;
                if (at >= n || count > pixels - k) return 0;
                for (uint32_t i = 0; i < count; ++i) out[4 * (k++) + 1 + (uint32_t)ch] = in[at];
                ++at;
            }
        }
    }
    return 1;
}

int icon_pack32(uint32_t type, const uint8_t *raw, uint32_t n, struct icon_blob *out)
{
    memset(out, 0, sizeof(*out));
    Handle family = NewHandle(8), data = NewHandle((Size)n);
    int ok = 0;
    if (family && data) {
        memcpy(*family, "icns\0\0\0\010", 8);
        memcpy(*data, raw, n);
        if (SetIconFamilyData((IconFamilyHandle)family, type, data) == noErr) {
            uint32_t size = (uint32_t)GetHandleSize(family), offset, length;
            const uint8_t *p = (const uint8_t *)*family;
            uint32_t total = icon_family_valid(p, size);
            if (total && icon_family_find(p, total, type, &offset, &length) && (out->bytes = malloc(length ? length : 1))) {
                memcpy(out->bytes, p + offset, length);
                out->size = length;
                ok = 1;
            }
        }
    }
    if (family) DisposeHandle(family);
    if (data) DisposeHandle(data);
    if (!ok && (out->bytes = malloc(n ? n : 1))) {
        memcpy(out->bytes, raw, n);
        out->size = n;
        ok = 1;
    }
    return ok;
}

static int decode_argb_image(const uint8_t *data, uint32_t n, int side, struct icon_blob *out)
{
    uint32_t raw = (uint32_t)(side * side * 4);
    struct qt_image img;
    if (qt_imageio_decode(data, n, 0, &img) == noErr && img.width > 0 && img.height > 0) {
        struct icon_px src, dst;
        int ok = 0;
        if (icon_alloc(&src, img.width, img.height, 1)) {
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) {
                    const uint8_t *q = img.argb + (size_t)y * (size_t)img.row_bytes + 4 * (size_t)x;
                    int k = y * img.width + x;
                    src.alpha[k] = q[0];
                    for (int j = 0; j < 3; ++j) src.rgb[3 * k + j] = (uint16_t)(q[1 + j] * 257);
                }
            if (icon_stretch(&src, side, side, &dst)) {
                if ((out->bytes = malloc(raw))) {
                    for (int k = 0; k < side * side; ++k) {
                        out->bytes[4 * k] = dst.alpha[k];
                        for (int j = 0; j < 3; ++j) out->bytes[4 * k + 1 + j] = (uint8_t)(dst.rgb[3 * k + j] >> 8);
                    }
                    out->size = raw;
                    ok = 1;
                }
                icon_free(&dst);
            }
            icon_free(&src);
        }
        qt_image_free(&img);
        return ok;
    }
    if (n < raw || !(out->bytes = malloc(raw))) return 0;
    memcpy(out->bytes, data, raw);
    out->size = raw;
    return 1;
}

int icon_family_member(const uint8_t *p, uint32_t total, int slot, struct icon_blob *out)
{
    memset(out, 0, sizeof(*out));
    uint32_t offset, length;
    const struct icon_type *t = &icon_types[slot];
    if (!icon_family_find(p, total, t->type, &offset, &length)) return 0;
    if (t->kind == IK_ARGB) return decode_argb_image(p + offset, length, t->type == 'ic08' ? 256 : 512, out);
    if (t->kind == IK_32 && length != t->bytes) {
        if (!(out->bytes = malloc(t->bytes))) return 0;
        if (!unpack32(t->type, p + offset, length, t->bytes, out->bytes)) {
            icon_blob_free(out);
            return 0;
        }
        out->size = t->bytes;
        return 1;
    }
    if (!(out->bytes = malloc(length ? length : 1))) return 0;
    memcpy(out->bytes, p + offset, length);
    out->size = length;
    if (t->kind == IK_32)
        for (uint32_t k = 0; k + 3 < length; k += 4) out->bytes[k] = 0;
    return 1;
}

static int family_fetch(struct icon_src *s, int slot, struct icon_blob *out)
{
    const struct icon_blob *f = s->ctx;
    uint32_t total = icon_family_valid(f->bytes, f->size);
    return total && icon_family_member(f->bytes, total, slot, out);
}

void icon_family_src(struct icon_src *s, const uint8_t *bytes, uint32_t size, struct icon_blob *holder)
{
    memset(s, 0, sizeof(*s));
    holder->bytes = (uint8_t *)bytes;
    holder->size = size;
    s->fetch = family_fetch;
    s->max_cls = ICLS_512;
    s->ctx = holder;
}

static const struct {
    uint32_t type, rgb, mask;
    int side;
} argb_types[] = {
    {'ic04', 'is32', 's8mk', 16}, {'ic05', 'il32', 'l8mk', 32}, {'ic06', 'ih32', 'h8mk', 48}, {'ic07', 'it32', 't8mk', 128}};

static int argb_index(uint32_t type)
{
    for (int k = 0; k < 4; ++k)
        if (argb_types[k].type == type) return k;
    return -1;
}

static int variant_type(uint32_t type)
{
    return type == 'tile' || type == 'over' || type == 'drop' || type == 'open' || type == 'odrp';
}

uint8_t *icon_family_put(const uint8_t *p, uint32_t total, uint32_t type, const uint8_t *data, uint32_t n, uint32_t *size)
{
    uint32_t room = 8 + 8 + total + 8 + n, count = 0, placed = 0;
    for (uint32_t at = 8; at + 8 <= total;) {
        uint32_t e = be32_at(p + at + 4);
        if (e < 8 || e > total - at) break;
        count += be32_at(p + at) != 'TOC ';
        at += e;
    }
    uint8_t *out = malloc(room + 8 * (count + 1));
    if (!out) return NULL;
    uint32_t offset, length, toc = 16, end = 16 + 8 * (count + !icon_family_find(p, total, type, &offset, &length));
    for (uint32_t at = 8; at + 8 <= total;) {
        uint32_t t = be32_at(p + at), e = be32_at(p + at + 4);
        if (e < 8 || e > total - at) break;
        if (t != 'TOC ' && !(t == type && placed)) {
            uint32_t bytes = t == type ? 8 + n : e;
            qt_put32(out + end, t);
            qt_put32(out + end + 4, bytes);
            memcpy(out + end + 8, t == type ? data : p + at + 8, bytes - 8);
            placed |= t == type;
            memcpy(out + toc, out + end, 8);
            toc += 8;
            end += bytes;
        }
        at += e;
    }
    if (!placed) {
        qt_put32(out + end, type);
        qt_put32(out + end + 4, 8 + n);
        if (n) memcpy(out + end + 8, data, n);
        memcpy(out + toc, out + end, 8);
        toc += 8;
        end += 8 + n;
    }
    qt_put32(out, 'icns');
    qt_put32(out + 4, end);
    qt_put32(out + 8, 'TOC ');
    qt_put32(out + 12, toc - 8);
    *size = end;
    return out;
}

static int32_t family_read(uint32_t family, uint8_t **bytes, uint32_t *total)
{
    *bytes = NULL;
    *total = 0;
    if (!family || !gr32(family)) return paramErr;
    uint32_t size = s32_handle_size(family);
    uint32_t t = icon_family_valid(g2h(gr32(family)), size);
    if (!t) return paramErr;
    if (!(*bytes = malloc(t))) return memFullErr;
    memcpy(*bytes, g2h(gr32(family)), t);
    *total = t;
    return noErr;
}

static int32_t family_write(uint32_t family, const uint8_t *bytes, uint32_t n)
{
    int32_t err = s32_handle_resize(family, n);
    if (!err) memcpy(g2h(gr32(family)), bytes, n);
    return err;
}

static int32_t family_set(uint32_t family, uint32_t type, const uint8_t *data, uint32_t n)
{
    uint8_t *p;
    uint32_t total;
    int32_t err = family_read(family, &p, &total);
    if (err) return err;
    uint32_t size;
    uint8_t *next = icon_family_put(p, total, type, data, n, &size);
    free(p);
    if (!next) return memFullErr;
    err = family_write(family, next, size);
    free(next);
    return err;
}

/* Programs begin a family with NewHandle(0) */
static void family_begin(uint32_t family)
{
    static const uint8_t none[8], begun[8] = {'i', 'c', 'n', 's', 0, 0, 0, 8};
    uint32_t n = gr32(family) ? s32_handle_size(family) : 0;
    if (!n || (n <= 8 && !memcmp(g2h(gr32(family)), none, n))) family_write(family, begun, sizeof(begun));
}

BRIDGE(b_SetIconFamilyData)
{
    uint32_t family = A(c, 0), type = A(c, 1), h = A(c, 2);
    if (!family || !h || !gr32(h)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    family_begin(family);
    uint8_t *p;
    uint32_t total;
    int32_t err = family_read(family, &p, &total);
    free(p);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    uint32_t n = s32_handle_size(h);
    uint8_t *data = malloc(n ? n : 1);
    if (!data) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    memcpy(data, g2h(gr32(h)), n);
    int slot = icon_slot_of(type), argb = argb_index(type);
    if (argb >= 0) {
        int side = argb_types[argb].side;
        uint32_t pixels = (uint32_t)(side * side);
        if (n != pixels * 4) {
            err = paramErr;
        } else {
            uint8_t *alpha = malloc(pixels);
            struct icon_blob packed;
            if (alpha && icon_pack32(argb_types[argb].rgb, data, n, &packed)) {
                for (uint32_t k = 0; k < pixels; ++k) alpha[k] = data[4 * k];
                err = family_set(family, argb_types[argb].rgb, packed.bytes, packed.size);
                if (!err) err = family_set(family, argb_types[argb].mask, alpha, pixels);
                icon_blob_free(&packed);
            } else {
                err = memFullErr;
            }
            free(alpha);
        }
    } else if (slot >= 0) {
        const struct icon_type *t = &icon_types[slot];
        if (t->kind != IK_ARGB && n != t->bytes) {
            err = paramErr;
        } else if (t->kind == IK_32) {
            struct icon_blob packed;
            err = icon_pack32(type, data, n, &packed) ? family_set(family, type, packed.bytes, packed.size) : memFullErr;
            icon_blob_free(&packed);
        } else {
            err = family_set(family, type, data, n);
        }
    } else if (variant_type(type) || type == 'PICT') {
        err = family_set(family, type, data, n);
    } else {
        err = paramErr;
    }
    free(data);
    R32(c, (uint32_t)err);
}

BRIDGE(b_GetIconFamilyData)
{
    uint32_t family = A(c, 0), type = A(c, 1), h = A(c, 2);
    if (!family || !h) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint8_t *p;
    uint32_t total;
    int32_t err = family_read(family, &p, &total);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    struct icon_blob b;
    memset(&b, 0, sizeof(b));
    int argb = argb_index(type), slot = icon_slot_of(type);
    if (argb >= 0) {
        struct icon_blob rgb, mask;
        if (icon_family_member(p, total, icon_slot_of(argb_types[argb].rgb), &rgb)) {
            int have_mask = icon_family_member(p, total, icon_slot_of(argb_types[argb].mask), &mask);
            uint32_t pixels = rgb.size / 4;
            for (uint32_t k = 0; k < pixels; ++k) rgb.bytes[4 * k] = have_mask && k < mask.size ? mask.bytes[k] : 0xff;
            if (have_mask) icon_blob_free(&mask);
            b = rgb;
        }
    } else if (slot >= 0) {
        icon_family_member(p, total, slot, &b);
    } else {
        uint32_t offset, length;
        if (icon_family_find(p, total, type, &offset, &length) && (b.bytes = malloc(length ? length : 1))) {
            memcpy(b.bytes, p + offset, length);
            b.size = length;
        }
    }
    free(p);
    if (!b.bytes) {
        s32_handle_resize(h, 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    err = s32_handle_resize(h, b.size);
    if (!err && b.size) memcpy(g2h(gr32(h)), b.bytes, b.size);
    icon_blob_free(&b);
    R32(c, (uint32_t)err);
}

BRIDGE(b_IconFamilyToIconSuite)
{
    uint32_t family = A(c, 0), which = A(c, 1);
    if (!A(c, 2)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint8_t *p;
    uint32_t total;
    int32_t err = family_read(family, &p, &total);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    uint32_t suite = icon_suite_new(SIG_SUITE);
    for (int k = 0; k < ICON_SLOTS; ++k) {
        struct icon_blob b;
        if (!(icon_types[k].selector & which) || !icon_family_member(p, total, k, &b)) continue;
        uint32_t h = suite ? icon_handle_from(b.bytes, b.size) : 0;
        if (h) icon_suite_set_slot(suite, k, h);
        icon_blob_free(&b);
    }
    free(p);
    gw32(A(c, 2), suite);
    R32(c, suite ? noErr : (uint32_t)memFullErr);
}

BRIDGE(b_IconSuiteToIconFamily)
{
    SUITE_ARG(suite, 0, paramErr);
    if (!A(c, 2)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t which = A(c, 1), size = 8;
    uint8_t *p = malloc(8);
    int any = 0;
    if (!p) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    qt_put32(p, 'icns');
    qt_put32(p + 4, 8);
    for (int k = 0; k < ICON_SLOTS; ++k) {
        struct icon_blob b;
        if (!(icon_types[k].selector & which) || !handle_blob(icon_suite_slot(suite, k), &b)) continue;
        struct icon_blob packed;
        int pack = icon_types[k].kind == IK_32 && b.size == icon_types[k].bytes && icon_pack32(icon_types[k].type, b.bytes, b.size, &packed);
        uint32_t next_size;
        uint8_t *next = icon_family_put(p, size, icon_types[k].type, pack ? packed.bytes : b.bytes, pack ? packed.size : b.size, &next_size);
        if (pack) icon_blob_free(&packed);
        icon_blob_free(&b);
        if (!next) continue;
        free(p);
        p = next;
        size = next_size;
        any = 1;
    }
    gw32(A(c, 2), any ? icon_handle_from(p, size) : 0);
    free(p);
    R32(c, noErr);
}

static int32_t read_icon_path(int16_t err, const char *path, uint32_t out)
{
    if (!out) return paramErr;
    if (err) return err;
    FILE *f = fopen(path, "rb");
    if (!f) return fnfErr;
    uint8_t header[8];
    struct stat st;
    int32_t result = paramErr;
    if (fstat(fileno(f), &st) == 0 && fread(header, 1, 8, f) == 8 && qt_be32(header) == 'icns') {
        uint32_t total = qt_be32(header + 4);
        if (total >= 8 && (off_t)total <= st.st_size) {
            uint32_t h = s32_handle_new(total, 0);
            if (!h) {
                result = memFullErr;
            } else {
                memcpy(g2h(gr32(h)), header, 8);
                if (total == 8 || fread(g2h(gr32(h) + 8), 1, total - 8, f) == total - 8) {
                    gw32(out, h);
                    result = noErr;
                } else {
                    s32_handle_dispose(h);
                    result = ioErr;
                }
            }
        }
    }
    fclose(f);
    return result;
}

BRIDGE(b_ReadIconFile)
{
    char path[PATH_MAX];
    int16_t err = A(c, 0) ? s32_spec_path(A(c, 0), path, sizeof(path)) : paramErr;
    R32(c, (uint32_t)read_icon_path(err, path, A(c, 1)));
}

BRIDGE(b_ReadIconFromFSRef)
{
    const char *path = A(c, 0) ? s32_fsref_path(A(c, 0)) : NULL;
    R32(c, (uint32_t)read_icon_path(path ? noErr : paramErr, path ? path : "", A(c, 1)));
}

BRIDGE(b_WriteIconFile)
{
    uint8_t *p;
    uint32_t total;
    int32_t err = family_read(A(c, 0), &p, &total);
    char path[PATH_MAX];
    int16_t ferr = A(c, 1) ? s32_spec_path(A(c, 1), path, sizeof(path)) : paramErr;
    if (!err && ferr && ferr != fnfErr) err = ferr;
    if (!err) {
        int created = ferr == fnfErr;
        FILE *f = fopen(path, "wb");
        if (!f) {
            err = s32_errno_oserr(errno);
        } else {
            if (fwrite(p, 1, total, f) != total) err = ioErr;
            fclose(f);
            if (created) {
                uint8_t finder[32] = {'i', 'c', 'n', 's', '?', '?', '?', '?'};
                s32_finder_info_write(path, finder);
            }
        }
    }
    free(p);
    R32(c, (uint32_t)err);
}

static int method_fetch(struct icon_src *s, int slot, struct icon_blob *out)
{
    if (slot >= ICON_SLOTS || !s->getter) return 0;
    uint32_t args[2] = {icon_types[slot].type, s->data};
    return handle_blob((uint32_t)cpu_call(s->getter, args, 2), out);
}

static void method_src(struct icon_src *s, uint32_t getter, uint32_t data, int masks)
{
    memset(s, 0, sizeof(*s));
    s->fetch = method_fetch;
    s->max_cls = ICLS_HUGE;
    s->getter = getter;
    s->data = data;
    s->method = masks;
}

BRIDGE(b_MakeIconCache)
{
    if (!A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t cache = icon_suite_new(SIG_CACHE);
    if (!cache) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    gw32(gr32(cache) + S_GETTER, A(c, 1));
    gw32(gr32(cache) + S_DATA, A(c, 2));
    gw32(A(c, 0), cache);
    R32(c, noErr);
}

BRIDGE(b_LoadIconCache)
{
    uint32_t cache = A(c, 3);
    if (suite_kind(cache) != SIG_CACHE || !A(c, 0)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 0), r);
    struct icon_src s;
    suite_src(&s, cache);
    struct icon_px member;
    int w = r[3] - r[1], h = r[2] - r[0];
    int found = icon_pick(&s, w > 0 ? w : 0, h > 0 ? h : 0, icon_port_depth(), &member);
    if (found) icon_free(&member);
    gw16(gr32(cache) + S_ALIGN, (uint16_t)A(c, 1));
    R32(c, found ? noErr : (uint32_t)noMaskFoundErr);
}

#define CACHE_ARG(var)                                                                                                 \
    uint32_t var = A(c, 0);                                                                                            \
    if (suite_kind(var) != SIG_CACHE) {                                                                                \
        R32(c, (uint32_t)paramErr);                                                                                    \
        return;                                                                                                        \
    }

BRIDGE(b_GetIconCacheData)
{
    CACHE_ARG(cache);
    if (A(c, 1)) gw32(A(c, 1), gr32(gr32(cache) + S_DATA));
    R32(c, A(c, 1) ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_SetIconCacheData)
{
    CACHE_ARG(cache);
    gw32(gr32(cache) + S_DATA, A(c, 1));
    R32(c, noErr);
}

BRIDGE(b_GetIconCacheProc)
{
    CACHE_ARG(cache);
    if (A(c, 1)) gw32(A(c, 1), gr32(gr32(cache) + S_GETTER));
    R32(c, A(c, 1) ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_SetIconCacheProc)
{
    CACHE_ARG(cache);
    gw32(gr32(cache) + S_GETTER, A(c, 1));
    R32(c, noErr);
}

BRIDGE(b_PlotIconMethod)
{
    if (!A(c, 0) || !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 0), r);
    struct icon_src s;
    method_src(&s, A(c, 3), A(c, 4), 0);
    R32(c, (uint32_t)plot_src(&s, r, (int16_t)A(c, 1), (int16_t)A(c, 2), 0));
}

BRIDGE(b_IconMethodToRgn)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 1), r);
    struct icon_src s;
    method_src(&s, A(c, 3), A(c, 4), 1);
    R32(c, (uint32_t)region_src(&s, A(c, 0), r, (int16_t)A(c, 2)));
}

BRIDGE(b_PtInIconMethod)
{
    if (!A(c, 1) || !A(c, 3)) {
        R32(c, 0);
        return;
    }
    int16_t r[4];
    read_rect(A(c, 1), r);
    struct icon_src s;
    method_src(&s, A(c, 3), A(c, 4), 1);
    R32(c, (uint32_t)point_src(&s, A(c, 0), r, (int16_t)A(c, 2)));
}

BRIDGE(b_RectInIconMethod)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 3)) {
        R32(c, 0);
        return;
    }
    int16_t t[4], r[4];
    read_rect(A(c, 0), t);
    read_rect(A(c, 1), r);
    struct icon_src s;
    method_src(&s, A(c, 3), A(c, 4), 1);
    R32(c, (uint32_t)rect_src(&s, t, r, (int16_t)A(c, 2)));
}

CGImageRef icon_handle_image(uint32_t kind, uint32_t h, int w, int height)
{
    struct icon_px member, px;
    int ok = 0;
    if (kind == 'suit') {
        if (!suite_kind(h)) return NULL;
        struct icon_src s;
        suite_src(&s, h);
        ok = icon_pick(&s, w > 0 ? w : 16, height > 0 ? height : 16, 32, &member);
    } else if (kind == 'cicn') {
        ok = cicon_member(h, 0, &member);
    } else {
        struct icon_blob b;
        int sicn = kind == 'SICN', full = sicn ? 32 : 128;
        if (handle_blob(h, &b) && b.size >= (uint32_t)full)
            ok = one_bit_member(b.bytes, sicn ? 16 : 32, sicn ? 16 : 32, b.size >= (uint32_t)(2 * full) ? b.bytes + full : NULL,
                                &member);
        icon_blob_free(&b);
    }
    if (!ok) return NULL;
    if (w <= 0 || height <= 0) {
        w = member.w;
        height = member.h;
    }
    ok = icon_stretch(&member, w, height, &px);
    icon_free(&member);
    return ok ? icon_px_image(&px) : NULL;
}

static int content_square(CGRect r, int scale, CGRect *out)
{
    if (scale) {
        *out = r;
        return 1;
    }
    double side = r.size.width < r.size.height ? r.size.width : r.size.height;
    static const double sizes[] = {128, 48, 32, 16};
    double pick = 16;
    for (int k = 0; k < 4; ++k)
        if (sizes[k] <= side) {
            pick = sizes[k];
            break;
        }
    *out = CGRectMake(floor(r.origin.x + (r.size.width - pick) / 2), floor(r.origin.y + (r.size.height - pick) / 2), pick,
                      pick);
    return 1;
}

int32_t icon_content_draw(CGContextRef cg, CGRect r, int16_t type, uint32_t ref, int16_t align, int16_t transform, int scale)
{
    CGRect at;
    content_square(r, scale, &at);
    if (type == kControlContentIconRef) {
        if (!ref) return paramErr;
        uint32_t fn = bridge_lookup("_PlotIconRefInContext"), rect = gcalloc(1, 16);
        float f[4] = {(float)at.origin.x, (float)at.origin.y, (float)at.size.width, (float)at.size.height};
        if (rect) memcpy(g2h(rect), f, 16);
        uint32_t args[7] = {s32_cf_to_guest(cg), rect, (uint32_t)(int32_t)align, (uint32_t)(int32_t)transform, 0, 0, ref};
        icon_ref_upright = 1;
        int32_t err = fn && rect ? (int32_t)cpu_call(fn, args, 7) : paramErr;
        icon_ref_upright = 0;
        gfree(rect);
        return err;
    }
    int w = (int)lround(at.size.width), h = (int)lround(at.size.height);
    if (w <= 0 || h <= 0) return noErr;
    struct icon_px member;
    int found = 0, label = 0;
    uint32_t suite = 0, cicon = 0;
    switch (type) {
    case kControlContentIconSuiteRes:
    case kControlContentIconSuiteHandle: {
        suite = type == kControlContentIconSuiteRes ? icon_suite_from_resources((int16_t)ref, kSelectorAllAvailableData) : ref;
        if (!suite_kind(suite)) break;
        struct icon_src s;
        suite_src(&s, suite);
        found = icon_pick(&s, w, h, 32, &member);
        label = suite_label(suite);
        if (type == kControlContentIconSuiteHandle) align = suite_alignment(suite, align);
        break;
    }
    case kControlContentCIconRes:
    case kControlContentCIconHandle:
        if (type == kControlContentCIconRes) {
            uint32_t id = (uint32_t)(int32_t)(int16_t)ref;
            cicon = guest("_GetCIcon", &id, 1);
        }
        found = cicon_member(type == kControlContentCIconRes ? cicon : ref, 0, &member);
        break;
    case kControlContentICONRes:
    case kControlContentICON: {
        uint32_t icon = type == kControlContentICONRes ? carbon_get_resource('ICON', (int16_t)ref) : ref;
        struct icon_blob b;
        if (handle_blob(icon, &b) && b.size >= 128)
            found = one_bit_member(b.bytes, 32, 32, b.size >= 256 ? b.bytes + 128 : NULL, &member);
        if (found && b.size < 256) memset(member.alpha, 255, 32 * 32);
        icon_blob_free(&b);
        break;
    }
    default:
        return paramErr;
    }
    if (type == kControlContentIconSuiteRes && suite) icon_suite_dispose(suite, 0);
    if (cicon) guest("_DisposeCIcon", &cicon, 1);
    if (!found) return noMaskFoundErr;
    struct icon_px px;
    if (icon_stretch(&member, w, h, &px)) {
        icon_align(&px, align);
        icon_transform(&px, transform, label);
        icon_draw_cg(cg, at, &px, 0, 1);
        icon_free(&px);
    }
    icon_free(&member);
    return noErr;
}

static const struct bridge_def defs[] = {
    BFN("_NewIconSuite", b_NewIconSuite),
    BFN("_AddIconToSuite", b_AddIconToSuite),
    BFN("_GetIconFromSuite", b_GetIconFromSuite),
    BFN("_ForEachIconDo", b_ForEachIconDo),
    BFN("_GetIconSuite", b_GetIconSuite),
    BFN("_DisposeIconSuite", b_DisposeIconSuite),
    BFN("_GetSuiteLabel", b_GetSuiteLabel),
    BFN("_SetSuiteLabel", b_SetSuiteLabel),
    BFN("_PlotIconSuite", b_PlotIconSuite),
    BFN("_PlotIconID", b_PlotIconID),
    BFN("_IconSuiteToRgn", b_IconSuiteToRgn),
    BFN("_IconIDToRgn", b_IconIDToRgn),
    BFN("_PtInIconSuite", b_PtInIconSuite),
    BFN("_PtInIconID", b_PtInIconID),
    BFN("_RectInIconSuite", b_RectInIconSuite),
    BFN("_RectInIconID", b_RectInIconID),
    BFN("_GetLabel", b_GetLabel),
    BFN("_GetIcon", b_GetIcon),
    BFN("_PlotIcon", b_PlotIcon),
    BFN("_PlotIconHandle", b_PlotIconHandle),
    BFN("_PlotSICNHandle", b_PlotSICNHandle),
    BFN("_GetCIcon", b_GetCIcon),
    BFN("_PlotCIcon", b_PlotCIcon),
    BFN("_PlotCIconHandle", b_PlotCIconHandle),
    BFN("_DisposeCIcon", b_DisposeCIcon),
    BFN("_SetIconFamilyData", b_SetIconFamilyData),
    BFN("_GetIconFamilyData", b_GetIconFamilyData),
    BFN("_IconFamilyToIconSuite", b_IconFamilyToIconSuite),
    BFN("_IconSuiteToIconFamily", b_IconSuiteToIconFamily),
    BFN("_ReadIconFile", b_ReadIconFile),
    BFN("_ReadIconFromFSRef", b_ReadIconFromFSRef),
    BFN("_WriteIconFile", b_WriteIconFile),
    BFN("_MakeIconCache", b_MakeIconCache),
    BFN("_LoadIconCache", b_LoadIconCache),
    BFN("_GetIconCacheData", b_GetIconCacheData),
    BFN("_SetIconCacheData", b_SetIconCacheData),
    BFN("_GetIconCacheProc", b_GetIconCacheProc),
    BFN("_SetIconCacheProc", b_SetIconCacheProc),
    BFN("_PlotIconMethod", b_PlotIconMethod),
    BFN("_IconMethodToRgn", b_IconMethodToRgn),
    BFN("_PtInIconMethod", b_PtInIconMethod),
    BFN("_RectInIconMethod", b_RectInIconMethod),
    BFN("_NewIconActionUPP", bridge_upp_new),
    BFN("_NewIconGetterUPP", bridge_upp_new),
    BFN("_DisposeIconActionUPP", bridge_upp_dispose),
    BFN("_DisposeIconGetterUPP", bridge_upp_dispose),
    BFN("_InvokeIconActionUPP", bridge_upp_invoke3),
    BFN("_InvokeIconGetterUPP", bridge_upp_invoke2),
};

void bridge_icons_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
    icon_refs_register();
}
