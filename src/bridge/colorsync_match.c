#include "colorsync.h"
#include "cf.h"
#include "handles.h"
#include "../log.h"

#include <ColorSync/ColorSync.h>
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    cmRGBSpace = 1, cmCMYKSpace = 2, cmHSVSpace = 3, cmHLSSpace = 4, cmYXYSpace = 5, cmXYZSpace = 6, cmLUVSpace = 7,
    cmLABSpace = 8, cmGraySpace = 0x0a, cmGamutResultSpace = 0x0c, cmAlphaPmulSpace = 0x40, cmAlphaSpace = 0x80,
    PACK_MASK = 0x2f00, cmAlphaFirstPacking = 0x1000, cmLittleEndianPacking = 0x4000,
    cmReverseChannelPacking = 0x8000, BITMAP_SIZE = 32, FLOAT_BITMAP_SIZE = 92,
    kUseAtoB = 1, kUseBtoA = 2, kUseBtoB = 3, kUseProfileIntent = (int32_t)0xffffffff,
};

struct world {
    ColorSyncTransformRef t;
    uint32_t src_space, dst_space;
    unsigned src_channels, dst_channels;
    CFMutableArrayRef kept;
    struct world *next;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct world *worlds;

static unsigned space_channels(uint32_t space)
{
    switch (space) {
    case CS4('G', 'R', 'A', 'Y'): return 1;
    case CS4('C', 'M', 'Y', 'K'): return 4;
    case CS4('2', 'C', 'L', 'R'): return 2;
    case CS4('5', 'C', 'L', 'R'): return 5;
    case CS4('6', 'C', 'L', 'R'): return 6;
    case CS4('7', 'C', 'L', 'R'): return 7;
    case CS4('8', 'C', 'L', 'R'): return 8;
    default: return 3;
    }
}

static struct world *world_of(uint32_t guest)
{
    const void *host = guest ? s32_cf_from_guest(guest) : NULL;
    if (!host) return NULL;
    pthread_mutex_lock(&lock);
    struct world *w = worlds;
    while (w && w->t != host) w = w->next;
    pthread_mutex_unlock(&lock);
    return w;
}

static CFStringRef intent_name(uint32_t intent)
{
    switch (intent) {
    case 1: return kColorSyncRenderingIntentRelative;
    case 2: return kColorSyncRenderingIntentSaturation;
    case 3: return kColorSyncRenderingIntentAbsolute;
    default: return kColorSyncRenderingIntentPerceptual;
    }
}

struct step {
    struct cs_profile *profile;
    uint32_t intent;
    CFStringRef tag;
};

static void add_step(CFMutableArrayRef list, ColorSyncProfileRef profile, uint32_t intent, CFStringRef tag)
{
    const void *keys[3] = {kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag};
    const void *values[3] = {profile, intent_name(intent), tag};
    CFDictionaryRef d = CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
    CFArrayAppendValue(list, d);
    CFRelease(d);
}

static uint32_t profile_class(struct cs_profile *p)
{
    CFDataRef data = cs_profile_copy_data(p);
    uint32_t cls = 0;
    if (data && CFDataGetLength(data) >= 16) {
        const uint8_t *b = CFDataGetBytePtr(data);
        cls = (uint32_t)b[12] << 24 | (uint32_t)b[13] << 16 | (uint32_t)b[14] << 8 | b[15];
    }
    if (data) CFRelease(data);
    return cls;
}

static uint32_t profile_pcs(struct cs_profile *p)
{
    CFDataRef data = cs_profile_copy_data(p);
    uint32_t pcs = 0;
    if (data && CFDataGetLength(data) >= 24) {
        const uint8_t *b = CFDataGetBytePtr(data);
        pcs = (uint32_t)b[20] << 24 | (uint32_t)b[21] << 16 | (uint32_t)b[22] << 8 | b[23];
    }
    if (data) CFRelease(data);
    return pcs;
}

static CFArrayRef sequence(const struct step *steps, unsigned n, uint32_t *src_space, uint32_t *dst_space)
{
    CFMutableArrayRef list = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (unsigned k = 0; k < n; ++k) {
        CFDataRef data = cs_profile_copy_data(steps[k].profile);
        ColorSyncProfileRef host = data ? ColorSyncProfileCreate(data, NULL) : NULL;
        if (data) CFRelease(data);
        if (!host) {
            CFRelease(list);
            return NULL;
        }
        uint32_t cls = profile_class(steps[k].profile);
        CFStringRef tag = steps[k].tag;
        if (!tag) {
            if (cls == CS4('l', 'i', 'n', 'k')) tag = kColorSyncTransformDeviceToDevice;
            else if (cls == CS4('a', 'b', 's', 't')) tag = kColorSyncTransformPCSToPCS;
            else if (k == 0) tag = kColorSyncTransformDeviceToPCS;
            else if (k == n - 1) tag = kColorSyncTransformPCSToDevice;
        }
        if (tag) {
            add_step(list, host, steps[k].intent, tag);
        } else {
            add_step(list, host, steps[k].intent, kColorSyncTransformPCSToDevice);
            add_step(list, host, steps[k].intent, kColorSyncTransformDeviceToPCS);
        }
        CFRelease(host);
    }
    *src_space = cs_profile_space(steps[0].profile);
    uint32_t last_class = profile_class(steps[n - 1].profile);
    *dst_space = last_class == CS4('l', 'i', 'n', 'k') || last_class == CS4('a', 'b', 's', 't') ||
                         steps[n - 1].tag == kColorSyncTransformDeviceToPCS
                     ? profile_pcs(steps[n - 1].profile)
                     : cs_profile_space(steps[n - 1].profile);
    return list;
}

static int16_t new_world(const struct step *steps, unsigned n, uint32_t out)
{
    uint32_t src = 0, dst = 0;
    CFArrayRef list = sequence(steps, n, &src, &dst);
    if (!list) return cmProfileError_;
    ColorSyncTransformRef t = ColorSyncTransformCreate(list, NULL);
    CFRelease(list);
    if (!t) return cmProfileError_;
    struct world *w = calloc(1, sizeof(*w));
    if (!w) {
        CFRelease(t);
        return cs_memFullErr;
    }
    w->t = t;
    w->src_space = src;
    w->dst_space = dst;
    w->src_channels = space_channels(src);
    w->dst_channels = space_channels(dst);
    w->kept = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    pthread_mutex_lock(&lock);
    w->next = worlds;
    worlds = w;
    pthread_mutex_unlock(&lock);
    gw32(out, s32_cf_to_guest(t));
    return cs_noErr;
}

BRIDGE(b_NCWNewColorWorld)
{
    uint32_t out = A(c, 0), src = A(c, 1), dst = A(c, 2), sys_src = 0, sys_dst = 0;
    if (!out) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    gw32(out, 0);
    int16_t err = cs_noErr;
    if (!src) err = cs_system_profile(&sys_src), src = sys_src;
    if (!err && !dst) err = cs_system_profile(&sys_dst), dst = sys_dst;
    struct cs_profile *a = err ? NULL : cs_profile_of(src), *b = err ? NULL : cs_profile_of(dst);
    if (!err && (!a || !b)) err = cs_paramErr;
    if (!err) {
        struct step steps[2] = {{a, cs_profile_intent(a), kColorSyncTransformDeviceToPCS},
                                {b, cs_profile_intent(a), kColorSyncTransformPCSToDevice}};
        err = new_world(steps, 2, out);
    }
    if (sys_src) cs_profile_close(sys_src);
    if (sys_dst) cs_profile_close(sys_dst);
    R32(c, (uint32_t)(int32_t)err);
}

static int16_t concat_steps(uint32_t set, int extended, struct step **out, unsigned *count)
{
    if (!set) return cs_paramErr;
    unsigned n = extended ? gr32(set + 12) : gr16(set + 2), key = extended ? 0 : gr16(set);
    if (!n || n > 64) return cs_paramErr;
    struct step *steps = calloc(n, sizeof(*steps));
    if (!steps) return cs_memFullErr;
    for (unsigned k = 0; k < n; ++k) {
        uint32_t ref = extended ? gr32(set + 16 + 12 * k + 8) : gr32(set + 4 + 4 * k);
        steps[k].profile = cs_profile_of(ref);
        if (!steps[k].profile) {
            free(steps);
            return cs_paramErr;
        }
        if (extended) {
            uint32_t intent = gr32(set + 16 + 12 * k), tag = gr32(set + 16 + 12 * k + 4);
            steps[k].intent = (int32_t)intent == kUseProfileIntent ? cs_profile_intent(steps[k].profile) : intent;
            steps[k].tag = tag == kUseAtoB   ? kColorSyncTransformDeviceToPCS
                           : tag == kUseBtoA ? kColorSyncTransformPCSToDevice
                           : tag == kUseBtoB ? kColorSyncTransformPCSToPCS
                                             : NULL;
        }
    }
    if (!extended) {
        uint32_t intent = cs_profile_intent(steps[key < n ? key : 0].profile);
        for (unsigned k = 0; k < n; ++k) steps[k].intent = intent;
    }
    *out = steps;
    *count = n;
    return cs_noErr;
}

static void concat(struct gcall *c, int extended)
{
    uint32_t out = A(c, 0);
    struct step *steps = NULL;
    unsigned n = 0;
    if (out) gw32(out, 0);
    int16_t err = out ? concat_steps(A(c, 1), extended, &steps, &n) : cs_paramErr;
    if (!err) err = new_world(steps, n, out);
    free(steps);
    R32(c, (uint32_t)(int32_t)err);
}

BRIDGE(b_CWConcatColorWorld) { concat(c, 0); }
BRIDGE(b_NCWConcatColorWorld) { concat(c, 1); }

BRIDGE(b_CWDisposeColorWorld)
{
    struct world *w = world_of(A(c, 0));
    if (!w) return;
    pthread_mutex_lock(&lock);
    for (struct world **at = &worlds; *at; at = &(*at)->next) {
        if (*at == w) {
            *at = w->next;
            break;
        }
    }
    pthread_mutex_unlock(&lock);
    CFRelease(w->kept);
    CFRelease(w->t);
    free(w);
}

BRIDGE(b_CMGetCWInfo)
{
    struct world *w = world_of(A(c, 0));
    uint32_t info = A(c, 1);
    if (!w || !info) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    memset(g2h(info), 0, 20);
    gw32(info, 1);
    gw32(info + 4, CS4('a', 'p', 'p', 'l'));
    gw32(info + 8, cs_version());
    R32(c, 0);
}

static float to_float(uint32_t space, unsigned channel, uint32_t raw, unsigned bits)
{
    double max = bits == 8 ? 255.0 : 65535.0;
    if (space == CS4('L', 'a', 'b', ' ')) {
        if (!channel) return (float)(raw * 100.0 / max);
        return (float)(bits == 8 ? (double)raw - 128.0 : raw / 256.0 - 128.0);
    }
    if (space == CS4('X', 'Y', 'Z', ' ')) return (float)(bits == 8 ? raw / 255.0 : raw / 32768.0);
    return (float)(raw / max);
}

static uint32_t from_float(uint32_t space, unsigned channel, float v, unsigned bits)
{
    double max = bits == 8 ? 255.0 : 65535.0, x;
    if (space == CS4('L', 'a', 'b', ' ')) x = !channel ? v * max / 100.0 : bits == 8 ? v + 128.0 : (v + 128.0) * 256.0;
    else if (space == CS4('X', 'Y', 'Z', ' ')) x = bits == 8 ? v * 255.0 : v * 32768.0;
    else x = v * max;
    x = floor(x + 0.5);
    return x < 0 ? 0 : x > max ? (uint32_t)max : (uint32_t)x;
}

static int convert_floats(struct world *w, const float *in, float *out, size_t n)
{
    if (!n) return 1;
    return ColorSyncTransformConvert(w->t, n, 1, out, kColorSync32BitFloat,
                                     kCGImageAlphaNone | kCGBitmapByteOrder32Host, n * w->dst_channels * 4, in,
                                     kColorSync32BitFloat, kCGImageAlphaNone | kCGBitmapByteOrder32Host,
                                     n * w->src_channels * 4, NULL);
}

static int out_of_gamut(const struct world *w, const float *v)
{
    if (w->dst_space == CS4('L', 'a', 'b', ' ') || w->dst_space == CS4('X', 'Y', 'Z', ' ')) return 0;
    for (unsigned k = 0; k < w->dst_channels; ++k)
        if (v[k] < -0.002f || v[k] > 1.002f) return 1;
    return 0;
}

static int16_t match_colors(struct world *w, uint32_t colors, uint32_t count, uint32_t result)
{
    if (!count) return cs_noErr;
    if (!colors || count > (1u << 24) || !gmem_is_mapped(colors, count * 8)) return cs_paramErr;
    if (w->src_channels > 4 || w->dst_channels > 4) return cmInvalidColorSpace_;
    float *in = malloc((size_t)count * w->src_channels * sizeof(float));
    float *out = malloc((size_t)count * w->dst_channels * sizeof(float));
    int ok = in && out;
    for (uint32_t k = 0; ok && k < count; ++k)
        for (unsigned ch = 0; ch < w->src_channels; ++ch)
            in[k * w->src_channels + ch] = to_float(w->src_space, ch, gr16(colors + 8 * k + 2 * ch), 16);
    ok = ok && convert_floats(w, in, out, count);
    for (uint32_t k = 0; ok && k < count; ++k) {
        const float *v = out + (size_t)k * w->dst_channels;
        if (result) {
            uint32_t at = result + k / 8;
            uint8_t bit = (uint8_t)(0x80 >> (k % 8));
            gw8(at, (uint8_t)(out_of_gamut(w, v) ? gr8(at) | bit : gr8(at) & ~bit));
        } else {
            for (unsigned ch = 0; ch < w->dst_channels; ++ch)
                gw16(colors + 8 * k + 2 * ch, (uint16_t)from_float(w->dst_space, ch, v[ch], 16));
        }
    }
    free(in);
    free(out);
    return ok ? cs_noErr : cmInvalidColorSpace_;
}

BRIDGE(b_CWMatchColors)
{
    struct world *w = world_of(A(c, 0));
    R32(c, (uint32_t)(int32_t)(w ? match_colors(w, A(c, 1), A(c, 2), 0) : cs_paramErr));
}

BRIDGE(b_CWCheckColors)
{
    struct world *w = world_of(A(c, 0));
    R32(c, (uint32_t)(int32_t)(w && A(c, 3) ? match_colors(w, A(c, 1), A(c, 2), A(c, 3)) : cs_paramErr));
}

struct layout {
    uint32_t space;
    unsigned channels, bits, bytes;
    int alpha, alpha_first, pad, little, reverse, packed;
};

static uint32_t icc_of_base(unsigned base)
{
    switch (base) {
    case cmRGBSpace: return CS4('R', 'G', 'B', ' ');
    case cmCMYKSpace: return CS4('C', 'M', 'Y', 'K');
    case cmHSVSpace: return CS4('H', 'S', 'V', ' ');
    case cmHLSSpace: return CS4('H', 'L', 'S', ' ');
    case cmYXYSpace: return CS4('Y', 'x', 'y', ' ');
    case cmXYZSpace: return CS4('X', 'Y', 'Z', ' ');
    case cmLUVSpace: return CS4('L', 'u', 'v', ' ');
    case cmLABSpace: return CS4('L', 'a', 'b', ' ');
    case cmGraySpace: return CS4('G', 'R', 'A', 'Y');
    default: return 0;
    }
}

static int layout_of(uint32_t space, struct layout *l)
{
    memset(l, 0, sizeof(*l));
    unsigned base = space & 0x3f;
    l->space = icc_of_base(base);
    if (!l->space) return 0;
    l->channels = space_channels(l->space);
    l->alpha = (space & cmAlphaSpace) != 0;
    l->alpha_first = (space & cmAlphaFirstPacking) != 0;
    l->little = (space & cmLittleEndianPacking) != 0;
    l->reverse = (space & cmReverseChannelPacking) != 0;
    unsigned slots = l->channels + l->alpha;
    switch (space & PACK_MASK) {
    case 0x0000: l->bits = 16; break;
    case 0x2800: case 0x2000: case 0x2100: case 0x0800: case 0x2200: case 0x2300: case 0x2400: case 0x2500: l->bits = 8; break;
    case 0x2600: case 0x2900: case 0x2a00: l->bits = 16; break;
    case 0x0500: case 0x0600:
        if (l->space != CS4('R', 'G', 'B', ' ')) return 0;
        l->packed = (space & PACK_MASK) == 0x0500 ? 555 : 565;
        l->bytes = 2;
        return 1;
    default: return 0;
    }
    unsigned declared = 0;
    switch (space & PACK_MASK) {
    case 0x2800: declared = 1; break;
    case 0x2000: declared = 2; break;
    case 0x2100: declared = 3; break;
    case 0x0800: declared = 4; break;
    case 0x2200: declared = 5; break;
    case 0x2300: declared = 6; break;
    case 0x2400: declared = 7; break;
    case 0x2500: declared = 8; break;
    case 0x2600: declared = 2; break;
    case 0x2900: declared = 3; break;
    case 0x2a00: declared = 4; break;
    default: declared = slots; break;
    }
    if (declared < slots) return 0;
    l->pad = (int)(declared - slots);
    l->bytes = declared * l->bits / 8;
    return 1;
}

static unsigned slot_of(const struct layout *l, unsigned channel, int alpha)
{
    unsigned slots = l->channels + l->alpha + (unsigned)l->pad;
    unsigned first_color = l->alpha && l->alpha_first ? 1 : (unsigned)(l->pad && !l->alpha);
    if (alpha) return l->alpha_first ? 0 : l->channels;
    unsigned c = l->reverse ? l->channels - 1 - channel : channel;
    unsigned s = first_color + c;
    if (l->little && l->bits == 8) s = slots - 1 - s;
    return s;
}

static uint32_t read_slot(const struct layout *l, const uint8_t *px, unsigned slot)
{
    if (l->bits == 8) return px[slot];
    const uint8_t *p = px + 2 * slot;
    return l->little ? (uint32_t)(p[0] | p[1] << 8) : (uint32_t)(p[0] << 8 | p[1]);
}

static void write_slot(const struct layout *l, uint8_t *px, unsigned slot, uint32_t v)
{
    if (l->bits == 8) {
        px[slot] = (uint8_t)v;
        return;
    }
    uint8_t *p = px + 2 * slot;
    if (l->little) p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8);
    else p[0] = (uint8_t)(v >> 8), p[1] = (uint8_t)v;
}

static unsigned alpha_slot(const struct layout *l)
{
    unsigned slots = l->channels + l->alpha + (unsigned)l->pad, s = l->alpha_first ? 0 : l->channels;
    if (l->little && l->bits == 8) s = slots - 1 - s;
    return s;
}

static void unpack(const struct layout *l, const uint8_t *px, float *color, float *alpha)
{
    *alpha = 1;
    if (l->packed) {
        uint16_t w = l->little ? (uint16_t)(px[0] | px[1] << 8) : (uint16_t)(px[0] << 8 | px[1]);
        if (l->packed == 555) {
            color[0] = ((w >> 10) & 31) / 31.0f, color[1] = ((w >> 5) & 31) / 31.0f, color[2] = (w & 31) / 31.0f;
        } else {
            color[0] = ((w >> 11) & 31) / 31.0f, color[1] = ((w >> 5) & 63) / 63.0f, color[2] = (w & 31) / 31.0f;
        }
        return;
    }
    for (unsigned ch = 0; ch < l->channels; ++ch) color[ch] = to_float(l->space, ch, read_slot(l, px, slot_of(l, ch, 0)), l->bits);
    if (l->alpha) *alpha = read_slot(l, px, alpha_slot(l)) / (l->bits == 8 ? 255.0f : 65535.0f);
}

static void pack(const struct layout *l, uint8_t *px, const float *color, float alpha, int keep_alpha)
{
    if (l->packed) {
        unsigned r = (unsigned)lrintf(fminf(fmaxf(color[0], 0), 1) * 31), b = (unsigned)lrintf(fminf(fmaxf(color[2], 0), 1) * 31);
        unsigned g = (unsigned)lrintf(fminf(fmaxf(color[1], 0), 1) * (l->packed == 555 ? 31 : 63));
        uint16_t old = l->little ? (uint16_t)(px[0] | px[1] << 8) : (uint16_t)(px[0] << 8 | px[1]);
        uint16_t w = l->packed == 555 ? (uint16_t)((old & 0x8000) | r << 10 | g << 5 | b) : (uint16_t)(r << 11 | g << 5 | b);
        if (l->little) px[0] = (uint8_t)w, px[1] = (uint8_t)(w >> 8);
        else px[0] = (uint8_t)(w >> 8), px[1] = (uint8_t)w;
        return;
    }
    for (unsigned ch = 0; ch < l->channels; ++ch) write_slot(l, px, slot_of(l, ch, 0), from_float(l->space, ch, color[ch], l->bits));
    if (l->alpha && !keep_alpha) write_slot(l, px, alpha_slot(l), (uint32_t)lrintf(alpha * (l->bits == 8 ? 255.0f : 65535.0f)));
}

struct image {
    uint8_t *base;
    uint32_t width, height, row_bytes;
    struct layout l;
};

static int16_t bitmap_image(uint32_t bm, struct image *im, uint32_t want_space)
{
    if (!bm || !gr32(bm)) return cs_paramErr;
    im->base = g2h(gr32(bm));
    im->width = gr32(bm + 4);
    im->height = gr32(bm + 8);
    im->row_bytes = gr32(bm + 12);
    if (!layout_of(gr32(bm + 20), &im->l)) return cmInvalidColorSpace_;
    if (want_space && im->l.space != want_space) return cmInvalidColorSpace_;
    if ((uint64_t)im->width * im->l.bytes > im->row_bytes && im->height) return cmInvalidSrcMap_;
    if (im->height && !gmem_is_mapped(gr32(bm), im->row_bytes * (im->height - 1) + im->width * im->l.bytes))
        return cmInvalidSrcMap_;
    return cs_noErr;
}

static int progress(uint32_t proc, uint32_t refcon, uint32_t left)
{
    if (!proc) return 0;
    uint32_t args[2] = {left, refcon};
    return (uint8_t)cpu_call(proc, args, 2) != 0;
}

static int16_t match_image(struct world *w, struct image *src, struct image *dst, uint8_t *gamut, uint32_t gamut_row,
                           uint32_t proc, uint32_t refcon)
{
    uint32_t width = src->width;
    float *in = malloc(((size_t)width + 1) * (w->src_channels + 1) * sizeof(float));
    float *out = malloc(((size_t)width + 1) * (w->dst_channels + 1) * sizeof(float));
    float *alpha = malloc(((size_t)width + 1) * sizeof(float));
    int16_t err = in && out && alpha ? cs_noErr : cs_memFullErr;
    uint32_t step = src->height / 64 + 1;
    for (uint32_t y = 0; !err && y < src->height; ++y) {
        if (y % step == 0 && progress(proc, refcon, src->height - y)) {
            err = -128;
            break;
        }
        const uint8_t *row = src->base + (size_t)y * src->row_bytes;
        for (uint32_t x = 0; x < width; ++x) unpack(&src->l, row + (size_t)x * src->l.bytes, in + (size_t)x * w->src_channels, alpha + x);
        if (!convert_floats(w, in, out, width)) {
            err = cmInvalidColorSpace_;
            break;
        }
        if (gamut) {
            uint8_t *bits = gamut + (size_t)y * gamut_row;
            for (uint32_t x = 0; x < width; ++x) {
                uint8_t bit = (uint8_t)(0x80 >> (x % 8));
                if (out_of_gamut(w, out + (size_t)x * w->dst_channels)) bits[x / 8] |= bit;
                else bits[x / 8] &= (uint8_t)~bit;
            }
            continue;
        }
        uint8_t *drow = dst->base + (size_t)y * dst->row_bytes;
        int keep = dst == src;
        for (uint32_t x = 0; x < width; ++x)
            pack(&dst->l, drow + (size_t)x * dst->l.bytes, out + (size_t)x * w->dst_channels, alpha[x], keep && dst->l.alpha);
    }
    if (!err) progress(proc, refcon, 0);
    free(in);
    free(out);
    free(alpha);
    return err;
}

BRIDGE(b_CWMatchBitmap)
{
    struct world *w = world_of(A(c, 0));
    if (!w) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    struct image src, dst;
    int16_t err = bitmap_image(A(c, 1), &src, w->src_space);
    if (!err && A(c, 4)) {
        err = bitmap_image(A(c, 4), &dst, w->dst_space);
        if (err == cmInvalidSrcMap_) err = cmInvalidDstMap_;
        if (!err && (dst.width < src.width || dst.height < src.height)) err = cmInvalidDstMap_;
    } else if (!err) {
        dst = src;
        if (w->dst_space != src.l.space) err = cmInvalidColorSpace_;
    }
    if (!err) err = match_image(w, &src, A(c, 4) ? &dst : &src, NULL, 0, A(c, 2), A(c, 3));
    R32(c, (uint32_t)(int32_t)err);
}

BRIDGE(b_CWCheckBitmap)
{
    struct world *w = world_of(A(c, 0));
    uint32_t result = A(c, 4);
    if (!w || !result || !gr32(result)) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    struct image src;
    int16_t err = bitmap_image(A(c, 1), &src, w->src_space);
    uint32_t rows = gr32(result + 8), row_bytes = gr32(result + 12);
    if (!err && ((gr32(result + 20) & 0xff) != cmGamutResultSpace || rows < src.height || row_bytes * 8 < src.width))
        err = cmInvalidDstMap_;
    if (!err && src.height && !gmem_is_mapped(gr32(result), row_bytes * src.height)) err = cmInvalidDstMap_;
    if (!err) err = match_image(w, &src, NULL, g2h(gr32(result)), row_bytes, A(c, 2), A(c, 3));
    R32(c, (uint32_t)(int32_t)err);
}

static uint32_t float_channels(uint32_t space)
{
    switch (space) {
    case CS4('G', 'R', 'A', 'Y'): return 1;
    case CS4('C', 'M', 'Y', 'K'): return 4;
    default: return 3;
    }
}

struct fbitmap {
    uint32_t buffers[16];
    uint32_t height, width;
    int32_t row, col;
    uint32_t space;
};

static int read_fbitmap(uint32_t at, struct fbitmap *f)
{
    if (!at) return 0;
    for (int k = 0; k < 16; ++k) f->buffers[k] = gr32(at + 4 + 4 * (uint32_t)k);
    f->height = gr32(at + 68);
    f->width = gr32(at + 72);
    f->row = (int32_t)gr32(at + 76);
    f->col = (int32_t)gr32(at + 80);
    f->space = gr32(at + 84);
    return 1;
}

static uint32_t fb_address(const struct fbitmap *f, unsigned ch, uint32_t y, uint32_t x)
{
    return f->buffers[ch] + 4u * (uint32_t)((int32_t)y * f->row + (int32_t)x * f->col);
}

static float fb_get(const struct fbitmap *f, unsigned ch, uint32_t y, uint32_t x)
{
    uint32_t v = gr32(fb_address(f, ch, y, x));
    float r;
    memcpy(&r, &v, 4);
    return r;
}

static void fb_set(const struct fbitmap *f, unsigned ch, uint32_t y, uint32_t x, float value)
{
    uint32_t v;
    memcpy(&v, &value, 4);
    gw32(fb_address(f, ch, y, x), v);
}

BRIDGE(b_CMMatchFloatBitmap)
{
    struct world *w = world_of(A(c, 0));
    struct fbitmap src, dst;
    if (!w || !read_fbitmap(A(c, 1), &src) || !read_fbitmap(A(c, 2), &dst)) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    if (src.space != w->src_space || dst.space != w->dst_space || dst.width < src.width || dst.height < src.height) {
        R32(c, (uint32_t)(int32_t)cmInvalidColorSpace_);
        return;
    }
    float in[16], out[16];
    for (uint32_t y = 0; y < src.height; ++y)
        for (uint32_t x = 0; x < src.width; ++x) {
            for (unsigned ch = 0; ch < w->src_channels; ++ch) in[ch] = fb_get(&src, ch, y, x);
            if (!convert_floats(w, in, out, 1)) {
                R32(c, (uint32_t)(int32_t)cmInvalidColorSpace_);
                return;
            }
            for (unsigned ch = 0; ch < w->dst_channels; ++ch) fb_set(&dst, ch, y, x, out[ch]);
        }
    R32(c, 0);
}

BRIDGE(b_CMFloatBitmapMakeChunky)
{
    uint32_t result = A(c, 0), buffer = A(c, 1), height = A(c, 2), width = A(c, 3), space = A(c, 4);
    uint32_t n = float_channels(space);
    memset(g2h(result), 0, FLOAT_BITMAP_SIZE);
    for (uint32_t k = 0; k < n; ++k) gw32(result + 4 + 4 * k, buffer + 4 * k);
    gw32(result + 68, height);
    gw32(result + 72, width);
    gw32(result + 76, width * n);
    gw32(result + 80, n);
    gw32(result + 84, space);
    c->pop = 4;
    R32(c, result);
}

struct tristim {
    double v[3];
};

static double lab_f(double t) { return t > 216.0 / 24389.0 ? cbrt(t) : 841.0 / 108.0 * t + 4.0 / 29.0; }
static double lab_finv(double t) { return t > 6.0 / 29.0 ? t * t * t : 108.0 / 841.0 * (t - 4.0 / 29.0); }

static const double D50[3] = {0.9642, 1.0, 0.8249};

static void xyz_to_lab(const double *xyz, const double *white, double *lab)
{
    double fx = lab_f(xyz[0] / white[0]), fy = lab_f(xyz[1] / white[1]), fz = lab_f(xyz[2] / white[2]);
    lab[0] = 116 * fy - 16;
    lab[1] = 500 * (fx - fy);
    lab[2] = 200 * (fy - fz);
}

static void lab_to_xyz(const double *lab, const double *white, double *xyz)
{
    double fy = (lab[0] + 16) / 116, fx = fy + lab[1] / 500, fz = fy - lab[2] / 200;
    xyz[0] = white[0] * lab_finv(fx);
    xyz[1] = white[1] * lab_finv(fy);
    xyz[2] = white[2] * lab_finv(fz);
}

static void uv_prime(const double *xyz, double *u, double *v)
{
    double d = xyz[0] + 15 * xyz[1] + 3 * xyz[2];
    *u = d > 0 ? 4 * xyz[0] / d : 0;
    *v = d > 0 ? 9 * xyz[1] / d : 0;
}

static void xyz_to_luv(const double *xyz, const double *white, double *luv)
{
    double u, v, un, vn;
    uv_prime(xyz, &u, &v);
    uv_prime(white, &un, &vn);
    double L = 116 * lab_f(xyz[1] / white[1]) - 16;
    int black = xyz[0] + 15 * xyz[1] + 3 * xyz[2] <= 0;
    luv[0] = L;
    luv[1] = black ? 0 : 13 * L * (u - un);
    luv[2] = black ? 0 : 13 * L * (v - vn);
}

static void luv_to_xyz(const double *luv, const double *white, double *xyz)
{
    double un, vn;
    uv_prime(white, &un, &vn);
    double Y = white[1] * lab_finv((luv[0] + 16) / 116);
    if (luv[0] <= 0) {
        xyz[0] = xyz[1] = xyz[2] = 0;
        return;
    }
    double u = luv[1] / (13 * luv[0]) + un, v = luv[2] / (13 * luv[0]) + vn;
    if (v == 0) {
        xyz[0] = xyz[1] = xyz[2] = 0;
        return;
    }
    xyz[1] = Y;
    xyz[0] = Y * 9 * u / (4 * v);
    xyz[2] = Y * (12 - 3 * u - 20 * v) / (4 * v);
}

static void rgb_to_hsv(const double *rgb, double *hsv)
{
    double mx = fmax(rgb[0], fmax(rgb[1], rgb[2])), mn = fmin(rgb[0], fmin(rgb[1], rgb[2])), d = mx - mn, h = 0;
    if (d > 0) {
        if (mx == rgb[0]) h = (rgb[1] - rgb[2]) / d;
        else if (mx == rgb[1]) h = 2 + (rgb[2] - rgb[0]) / d;
        else h = 4 + (rgb[0] - rgb[1]) / d;
        h /= 6;
        if (h < 0) h += 1;
    }
    hsv[0] = h;
    hsv[1] = mx > 0 ? d / mx : 0;
    hsv[2] = mx;
}

static void hsv_to_rgb(const double *hsv, double *rgb)
{
    double h = hsv[0] * 6, s = hsv[1], v = hsv[2];
    if (s <= 0) {
        rgb[0] = rgb[1] = rgb[2] = v;
        return;
    }
    h = fmod(h, 6);
    if (h < 0) h += 6;
    int i = (int)floor(h);
    double f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    double table[6][3] = {{v, t, p}, {q, v, p}, {p, v, t}, {p, q, v}, {t, p, v}, {v, p, q}};
    memcpy(rgb, table[i % 6], sizeof(table[0]));
}

static void rgb_to_hls(const double *rgb, double *hls)
{
    double mx = fmax(rgb[0], fmax(rgb[1], rgb[2])), mn = fmin(rgb[0], fmin(rgb[1], rgb[2])), d = mx - mn;
    double l = (mx + mn) / 2, s = 0, h = 0;
    if (d > 0) {
        s = l <= 0.5 ? d / (mx + mn) : d / (2 - mx - mn);
        if (mx == rgb[0]) h = (rgb[1] - rgb[2]) / d;
        else if (mx == rgb[1]) h = 2 + (rgb[2] - rgb[0]) / d;
        else h = 4 + (rgb[0] - rgb[1]) / d;
        h /= 6;
        if (h < 0) h += 1;
    }
    hls[0] = h;
    hls[1] = l;
    hls[2] = s;
}

static double hls_value(double n1, double n2, double h)
{
    h = fmod(h, 1);
    if (h < 0) h += 1;
    if (h < 1.0 / 6) return n1 + (n2 - n1) * h * 6;
    if (h < 0.5) return n2;
    if (h < 2.0 / 3) return n1 + (n2 - n1) * (2.0 / 3 - h) * 6;
    return n1;
}

static void hls_to_rgb(const double *hls, double *rgb)
{
    double h = hls[0], l = hls[1], s = hls[2];
    if (s <= 0) {
        rgb[0] = rgb[1] = rgb[2] = l;
        return;
    }
    double m2 = l <= 0.5 ? l * (1 + s) : l + s - l * s, m1 = 2 * l - m2;
    rgb[0] = hls_value(m1, m2, h + 1.0 / 3);
    rgb[1] = hls_value(m1, m2, h);
    rgb[2] = hls_value(m1, m2, h - 1.0 / 3);
}

static int adapt(const double *in, const double *from, const double *to, uint32_t method, double *out)
{
    static const double bradford[3][3] = {{0.8951, 0.2664, -0.1614}, {-0.7502, 1.7135, 0.0367}, {0.0389, -0.0685, 1.0296}};
    static const double kries[3][3] = {{0.40024, 0.70760, -0.08081}, {-0.22630, 1.16532, 0.04570}, {0, 0, 0.91822}};
    if (method == 1) {
        for (int k = 0; k < 3; ++k) out[k] = from[k] > 0 ? in[k] * to[k] / from[k] : in[k];
        return 1;
    }
    if (method != 0 && method != 2 && method != 3) return 0;
    const double(*m)[3] = method == 3 ? bradford : kries;
    double inv[3][3];
    double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                 m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    inv[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det;
    inv[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det;
    inv[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det;
    inv[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) / det;
    inv[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det;
    inv[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det;
    inv[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det;
    inv[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det;
    inv[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det;
    double a[3], b[3], cone[3];
    for (int r = 0; r < 3; ++r) {
        a[r] = m[r][0] * from[0] + m[r][1] * from[1] + m[r][2] * from[2];
        b[r] = m[r][0] * to[0] + m[r][1] * to[1] + m[r][2] * to[2];
        cone[r] = (m[r][0] * in[0] + m[r][1] * in[1] + m[r][2] * in[2]) * (a[r] != 0 ? b[r] / a[r] : 1);
    }
    for (int r = 0; r < 3; ++r) out[r] = inv[r][0] * cone[0] + inv[r][1] * cone[1] + inv[r][2] * cone[2];
    return 1;
}

static int clip(double v, double max, uint16_t *out)
{
    double x = floor(v + 0.5);
    int over = x < 0 || x > max;
    *out = (uint16_t)(x < 0 ? 0 : x > max ? max : x);
    return over;
}

enum conversion {
    XYZ_LAB, LAB_XYZ, XYZ_LUV, LUV_XYZ, XYZ_YXY, YXY_XYZ, RGB_HLS, HLS_RGB, RGB_HSV, HSV_RGB, RGB_GRAY,
};

static void decode(enum conversion k, uint32_t at, double *v)
{
    uint16_t r[3] = {gr16(at), gr16(at + 2), gr16(at + 4)};
    switch (k) {
    case XYZ_LAB: case XYZ_LUV: case XYZ_YXY:
        for (int i = 0; i < 3; ++i) v[i] = r[i] / 32768.0;
        break;
    case LAB_XYZ: case LUV_XYZ:
        v[0] = r[0] * 100.0 / 65535.0, v[1] = r[1] / 256.0 - 128, v[2] = r[2] / 256.0 - 128;
        break;
    case HLS_RGB: case HSV_RGB:
        v[0] = r[0] / 65536.0, v[1] = r[1] / 65535.0, v[2] = r[2] / 65535.0;
        break;
    default:
        for (int i = 0; i < 3; ++i) v[i] = r[i] / 65535.0;
    }
}

static int encode(enum conversion k, const double *v, uint32_t at)
{
    uint16_t r[3] = {0};
    int over = 0;
    switch (k) {
    case LAB_XYZ: case LUV_XYZ: case YXY_XYZ:
        for (int i = 0; i < 3; ++i) over |= clip(v[i] * 32768.0, 65535, &r[i]);
        break;
    case XYZ_LAB: case XYZ_LUV:
        over |= clip(v[0] * 65535.0 / 100.0, 65535, &r[0]);
        over |= clip((v[1] + 128) * 256.0, 65535, &r[1]);
        over |= clip((v[2] + 128) * 256.0, 65535, &r[2]);
        break;
    case RGB_HLS: case RGB_HSV: {
        double h = v[0] * 65536.0;
        if (h >= 65535.5) h -= 65536.0;
        over |= clip(h, 65535, &r[0]);
        over |= clip(v[1] * 65535.0, 65535, &r[1]);
        over |= clip(v[2] * 65535.0, 65535, &r[2]);
        break;
    }
    case XYZ_YXY:
        over |= v[0] >= 1;
        for (int i = 0; i < 3; ++i) over |= clip(v[i] * 65535.0, 65535, &r[i]);
        break;
    case RGB_GRAY:
        over |= clip(v[0] * 65535.0, 65535, &r[0]);
        gw16(at, r[0]);
        return over;
    default:
        for (int i = 0; i < 3; ++i) over |= clip(v[i] * 65535.0, 65535, &r[i]);
    }
    for (int i = 0; i < 3; ++i) gw16(at + 2 * (uint32_t)i, r[i]);
    return over;
}

static void white_of(uint32_t at, double *white)
{
    if (!at) {
        memcpy(white, D50, sizeof(D50));
        return;
    }
    for (int i = 0; i < 3; ++i) white[i] = gr16(at + 2 * (uint32_t)i) / 32768.0;
}

static void run_conversion(struct gcall *c, enum conversion k)
{
    int has_white = k == XYZ_LAB || k == LAB_XYZ || k == XYZ_LUV || k == LUV_XYZ;
    uint32_t src = A(c, 0), white = has_white ? A(c, 1) : 0, dst = A(c, has_white ? 2 : 1), count = A(c, has_white ? 3 : 2);
    if (!count) {
        R32(c, 0);
        return;
    }
    if (!src || !dst || count > (1u << 24)) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    double w[3];
    white_of(white, w);
    int over = 0;
    for (uint32_t i = 0; i < count; ++i) {
        double in[3], out[3] = {0};
        decode(k, src + 8 * i, in);
        switch (k) {
        case XYZ_LAB: xyz_to_lab(in, w, out); break;
        case LAB_XYZ: lab_to_xyz(in, w, out); break;
        case XYZ_LUV: xyz_to_luv(in, w, out); break;
        case LUV_XYZ: luv_to_xyz(in, w, out); break;
        case XYZ_YXY: {
            double s = in[0] + in[1] + in[2];
            out[0] = in[1], out[1] = s > 0 ? in[0] / s : 0, out[2] = s > 0 ? in[1] / s : 0;
            break;
        }
        case YXY_XYZ:
            if (in[2] > 0) out[0] = in[1] * in[0] / in[2], out[1] = in[0], out[2] = (1 - in[1] - in[2]) * in[0] / in[2];
            break;
        case RGB_HLS: rgb_to_hls(in, out); break;
        case HLS_RGB: hls_to_rgb(in, out); break;
        case RGB_HSV: rgb_to_hsv(in, out); break;
        case HSV_RGB: hsv_to_rgb(in, out); break;
        case RGB_GRAY: out[0] = (77 * in[0] + 151 * in[1] + 28 * in[2]) / 256; break;
        }
        over |= encode(k, out, dst + 8 * i);
    }
    R32(c, (uint32_t)(int32_t)(over ? cmRangeOverFlow_ : cs_noErr));
}

#define CONVERSION(name, kind) \
    BRIDGE(b_##name) { run_conversion(c, kind); }

CONVERSION(CMConvertXYZToLab, XYZ_LAB)
CONVERSION(CMConvertLabToXYZ, LAB_XYZ)
CONVERSION(CMConvertXYZToLuv, XYZ_LUV)
CONVERSION(CMConvertLuvToXYZ, LUV_XYZ)
CONVERSION(CMConvertXYZToYxy, XYZ_YXY)
CONVERSION(CMConvertYxyToXYZ, YXY_XYZ)
CONVERSION(CMConvertRGBToHLS, RGB_HLS)
CONVERSION(CMConvertHLSToRGB, HLS_RGB)
CONVERSION(CMConvertRGBToHSV, RGB_HSV)
CONVERSION(CMConvertHSVToRGB, HSV_RGB)
CONVERSION(CMConvertRGBToGray, RGB_GRAY)

BRIDGE(b_CMConvertXYZToFixedXYZ)
{
    uint32_t src = A(c, 0), dst = A(c, 1), count = A(c, 2);
    for (uint32_t i = 0; src && dst && i < count; ++i) {
        uint16_t v[3] = {gr16(src + 6 * i), gr16(src + 6 * i + 2), gr16(src + 6 * i + 4)};
        for (int k = 0; k < 3; ++k) gw32(dst + 12 * i + 4 * (uint32_t)k, (uint32_t)v[k] * 2 + (v[k] & 1));
    }
    R32(c, count && (!src || !dst) ? (uint32_t)(int32_t)cs_paramErr : 0);
}

BRIDGE(b_CMConvertFixedXYZToXYZ)
{
    uint32_t src = A(c, 0), dst = A(c, 1), count = A(c, 2);
    int over = 0;
    for (uint32_t i = 0; src && dst && i < count; ++i) {
        int32_t v[3] = {(int32_t)gr32(src + 12 * i), (int32_t)gr32(src + 12 * i + 4), (int32_t)gr32(src + 12 * i + 8)};
        for (int k = 0; k < 3; ++k) {
            uint16_t r;
            over |= clip(v[k] == 0x1ffff ? 65535 : v[k] / 2.0, 65535, &r);
            gw16(dst + 6 * i + 2 * (uint32_t)k, r);
        }
    }
    R32(c, count && (!src || !dst) ? (uint32_t)(int32_t)cs_paramErr : over ? (uint32_t)(int32_t)cmRangeOverFlow_ : 0);
}

BRIDGE(b_CMConvertXYZToXYZ)
{
    uint32_t src = A(c, 0), from = A(c, 1), dst = A(c, 2), to = A(c, 3), method = A(c, 4), count = A(c, 5);
    if (!count) {
        R32(c, 0);
        return;
    }
    if (!src || !dst || !from || !to || method > 3) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    double a[3], b[3];
    white_of(from, a);
    white_of(to, b);
    int over = 0;
    for (uint32_t i = 0; i < count; ++i) {
        double in[3], out[3];
        for (int k = 0; k < 3; ++k) in[k] = gr16(src + 8 * i + 2 * (uint32_t)k) / 32768.0;
        if (!memcmp(a, b, sizeof(a))) memcpy(out, in, sizeof(in));
        else adapt(in, a, b, method, out);
        for (int k = 0; k < 3; ++k) {
            uint16_t r;
            over |= clip(out[k] * 32768.0, 65535, &r);
            gw16(dst + 8 * i + 2 * (uint32_t)k, r);
        }
    }
    R32(c, over ? (uint32_t)(int32_t)cmRangeOverFlow_ : 0);
}

static int xyz_family(uint32_t space)
{
    return space == CS4('X', 'Y', 'Z', ' ') || space == CS4('L', 'a', 'b', ' ') || space == CS4('L', 'u', 'v', ' ') ||
           space == CS4('Y', 'x', 'y', ' ');
}

static void to_xyz(uint32_t space, const double *in, const double *white, double *xyz)
{
    if (space == CS4('L', 'a', 'b', ' ')) lab_to_xyz(in, white, xyz);
    else if (space == CS4('L', 'u', 'v', ' ')) luv_to_xyz(in, white, xyz);
    else if (space == CS4('Y', 'x', 'y', ' ')) {
        if (in[2] > 0) xyz[0] = in[1] * in[0] / in[2], xyz[1] = in[0], xyz[2] = (1 - in[1] - in[2]) * in[0] / in[2];
        else xyz[0] = xyz[1] = xyz[2] = 0;
    } else memcpy(xyz, in, 3 * sizeof(double));
}

static void from_xyz(uint32_t space, const double *xyz, const double *white, double *out)
{
    if (space == CS4('L', 'a', 'b', ' ')) xyz_to_lab(xyz, white, out);
    else if (space == CS4('L', 'u', 'v', ' ')) xyz_to_luv(xyz, white, out);
    else if (space == CS4('Y', 'x', 'y', ' ')) {
        double s = xyz[0] + xyz[1] + xyz[2];
        out[0] = xyz[1], out[1] = s > 0 ? xyz[0] / s : 0, out[2] = s > 0 ? xyz[1] / s : 0;
    } else memcpy(out, xyz, 3 * sizeof(double));
}

static void float_white(uint32_t at, double *w)
{
    if (!at) {
        memcpy(w, D50, sizeof(D50));
        return;
    }
    for (int k = 0; k < 3; ++k) {
        uint32_t v = gr32(at + 4 * (uint32_t)k);
        float f;
        memcpy(&f, &v, 4);
        w[k] = f;
    }
}

BRIDGE(b_CMConvertXYZFloatBitmap)
{
    struct fbitmap src, dst;
    if (!read_fbitmap(A(c, 0), &src) || !read_fbitmap(A(c, 2), &dst) || !xyz_family(src.space) || !xyz_family(dst.space) ||
        A(c, 4) > 3 || dst.width < src.width || dst.height < src.height) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    double from[3], to[3];
    float_white(A(c, 1), from);
    float_white(A(c, 3), to);
    for (uint32_t y = 0; y < src.height; ++y)
        for (uint32_t x = 0; x < src.width; ++x) {
            double in[3], xyz[3], adapted[3], out[3];
            for (int k = 0; k < 3; ++k) in[k] = fb_get(&src, (unsigned)k, y, x);
            to_xyz(src.space, in, from, xyz);
            if (memcmp(from, to, sizeof(from))) adapt(xyz, from, to, A(c, 4), adapted);
            else memcpy(adapted, xyz, sizeof(xyz));
            from_xyz(dst.space, adapted, to, out);
            for (int k = 0; k < 3; ++k) fb_set(&dst, (unsigned)k, y, x, (float)out[k]);
        }
    R32(c, 0);
}

BRIDGE(b_CMConvertRGBFloatBitmap)
{
    struct fbitmap src, dst;
    static const uint32_t rgbish[3] = {CS4('R', 'G', 'B', ' '), CS4('H', 'S', 'V', ' '), CS4('H', 'L', 'S', ' ')};
    int a = -1, b = -1;
    if (read_fbitmap(A(c, 0), &src) && read_fbitmap(A(c, 1), &dst))
        for (int k = 0; k < 3; ++k) {
            if (src.space == rgbish[k]) a = k;
            if (dst.space == rgbish[k]) b = k;
        }
    if (a < 0 || b < 0 || dst.width < src.width || dst.height < src.height) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    for (uint32_t y = 0; y < src.height; ++y)
        for (uint32_t x = 0; x < src.width; ++x) {
            double in[3], rgb[3], out[3];
            for (int k = 0; k < 3; ++k) in[k] = fb_get(&src, (unsigned)k, y, x);
            if (a) in[0] /= 360;
            if (a == 1) hsv_to_rgb(in, rgb);
            else if (a == 2) hls_to_rgb(in, rgb);
            else memcpy(rgb, in, sizeof(in));
            if (b == 1) rgb_to_hsv(rgb, out);
            else if (b == 2) rgb_to_hls(rgb, out);
            else memcpy(out, rgb, sizeof(rgb));
            if (b) out[0] *= 360;
            for (int k = 0; k < 3; ++k) fb_set(&dst, (unsigned)k, y, x, (float)out[k]);
        }
    R32(c, 0);
}

static void link_profile(struct gcall *c, int extended)
{
    uint32_t out = A(c, 0), loc = A(c, 1);
    if (out) gw32(out, 0);
    int16_t type = loc ? (int16_t)gr16(loc) : 0;
    if (!out) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    if (!loc || type == 0) {
        R32(c, (uint32_t)(int32_t)cmInvalidProfileLocation_);
        return;
    }
    struct step *steps = NULL;
    unsigned n = 0;
    int16_t err = concat_steps(A(c, 2), extended, &steps, &n);
    CFArrayRef list = NULL;
    uint32_t src = 0, dst = 0;
    if (!err && !(list = sequence(steps, n, &src, &dst))) err = cmProfileError_;
    ColorSyncProfileRef made = list ? ColorSyncProfileCreateLink(list, NULL) : NULL;
    if (!err && !made) err = cmProfileError_;
    CFDataRef data = made ? ColorSyncProfileCopyData(made, NULL) : NULL;
    if (!err && !data) err = cmProfileError_;
    if (!err) err = cs_store_at_location(loc, data, &dst), gw32(out, err ? 0 : dst);
    if (data) CFRelease(data);
    if (made) CFRelease(made);
    if (list) CFRelease(list);
    free(steps);
    R32(c, (uint32_t)(int32_t)err);
}

BRIDGE(b_CWNewLinkProfile) { link_profile(c, 0); }
BRIDGE(b_NCWNewLinkProfile) { link_profile(c, 1); }

BRIDGE(b_CWColorWorldGetProperty)
{
    struct world *w = world_of(A(c, 0));
    CFTypeRef key = CFA(c, 1);
    CFTypeRef v = w && key ? ColorSyncTransformCopyProperty(w->t, key, NULL) : NULL;
    if (v) {
        CFArrayAppendValue(w->kept, v);
        CFRelease(v);
    }
    R32(c, v ? s32_cf_to_guest(v) : 0);
}

BRIDGE(b_CWColorWorldSetProperty)
{
    struct world *w = world_of(A(c, 0));
    CFTypeRef key = CFA(c, 1);
    if (w && key) ColorSyncTransformSetProperty(w->t, key, CFA(c, 2));
}

BRIDGE(b_CWFillLookupTexture)
{
    struct world *w = world_of(A(c, 0));
    uint32_t grid = A(c, 1), format = A(c, 2), size = A(c, 3), data = A(c, 4);
    unsigned bytes = format == 0 ? 1 : format == 1 ? 2 : format == 2 ? 4 : 0;
    uint64_t need = (uint64_t)grid * grid * grid * 4 * bytes;
    if (!w || !bytes || grid < 2 || grid > 256 || !data || need > size || !gmem_is_mapped(data, (uint32_t)need) ||
        w->src_channels != 3 || w->dst_channels != 3) {
        R32(c, (uint32_t)(int32_t)cs_paramErr);
        return;
    }
    float *in = malloc((size_t)grid * 3 * sizeof(float)), *out = malloc((size_t)grid * 3 * sizeof(float));
    for (uint32_t b = 0; in && out && b < grid; ++b)
        for (uint32_t g = 0; g < grid; ++g) {
            for (uint32_t r = 0; r < grid; ++r) {
                in[3 * r] = r / (float)(grid - 1), in[3 * r + 1] = g / (float)(grid - 1), in[3 * r + 2] = b / (float)(grid - 1);
            }
            convert_floats(w, in, out, grid);
            for (uint32_t r = 0; r < grid; ++r) {
                uint32_t at = data + (uint32_t)(((b * grid + g) * grid + r) * 4 * bytes);
                for (int k = 0; k < 4; ++k) {
                    float v = k < 3 ? fminf(fmaxf(out[3 * r + (uint32_t)k], 0), 1) : 1.0f;
                    if (bytes == 1) gw8(at + (uint32_t)k, (uint8_t)lrintf(v * 255));
                    else if (bytes == 2) gw16(at + 2 * (uint32_t)k, (uint16_t)lrintf(v * 65535));
                    else {
                        uint32_t bits;
                        memcpy(&bits, &v, 4);
                        gw32(at + 4 * (uint32_t)k, bits);
                    }
                }
            }
        }
    free(in);
    free(out);
    R32(c, 0);
}

BRIDGE(b_CGColorSpaceCreateWithPlatformColorSpace)
{
    struct cs_profile *p = cs_profile_of(A(c, 0));
    CFDataRef data = p ? cs_profile_copy_data(p) : NULL;
    CGColorSpaceRef space = data ? CGColorSpaceCreateWithICCData(data) : NULL;
    if (data) CFRelease(data);
    R32(c, space ? cf_give(space) : 0);
}

static int pixmap_image(uint32_t pm, struct image *im, uint32_t *table)
{
    *table = 0;
    if (!pm || !gr32(pm)) return 0;
    int16_t top = (int16_t)gr16(pm + 6), left = (int16_t)gr16(pm + 8), bottom = (int16_t)gr16(pm + 10),
            right = (int16_t)gr16(pm + 12);
    uint16_t size = gr16(pm + 32);
    uint32_t format = gr32(pm + 38), space;
    im->base = g2h(gr32(pm));
    im->width = right > left ? (uint32_t)(right - left) : 0;
    im->height = bottom > top ? (uint32_t)(bottom - top) : 0;
    im->row_bytes = gr16(pm + 4) & 0x3fff;
    if (size == 32) space = format == CS4('B', 'G', 'R', 'A') ? 0x1081 | 0x0800 | cmLittleEndianPacking : 0x1081 | 0x0800;
    else if (size == 16) space = format == CS4('L', '5', '5', '5') ? 0x0501 | cmLittleEndianPacking : 0x0501;
    else if (size <= 8 && gr32(pm + 42)) {
        *table = gr32(pm + 42);
        return 2;
    } else return 0;
    if (!layout_of(space, &im->l)) return 0;
    return 1;
}

static int16_t match_table(struct world *w, uint32_t table, uint8_t *gamut)
{
    uint32_t ct = table ? gr32(table) : 0;
    if (!ct) return cs_paramErr;
    uint32_t n = (uint32_t)(int16_t)gr16(ct + 6) + 1;
    if (n > 4096) return cs_paramErr;
    uint32_t colors = gcalloc(n, 8), result = gamut ? gcalloc((n + 7) / 8, 1) : 0;
    for (uint32_t k = 0; k < n; ++k)
        for (int ch = 0; ch < 3; ++ch) gw16(colors + 8 * k + 2 * (uint32_t)ch, gr16(ct + 8 + 8 * k + 2 + 2 * (uint32_t)ch));
    int16_t err = match_colors(w, colors, n, result);
    for (uint32_t k = 0; !err && k < n; ++k) {
        if (gamut) gamut[k] = (gr8(result + k / 8) >> (7 - k % 8)) & 1;
        else
            for (int ch = 0; ch < 3; ++ch) gw16(ct + 8 + 8 * k + 2 + 2 * (uint32_t)ch, gr16(colors + 8 * k + 2 * (uint32_t)ch));
    }
    gfree(colors);
    if (result) gfree(result);
    return err;
}

BRIDGE(b_CWMatchPixMap)
{
    struct world *w = world_of(A(c, 0));
    if (!A(c, 0) || !w) {
        R32(c, A(c, 0) ? (uint32_t)(int32_t)cs_paramErr : 0);
        return;
    }
    if (w->src_space != CS4('R', 'G', 'B', ' ') || w->dst_space != CS4('R', 'G', 'B', ' ')) {
        R32(c, (uint32_t)(int32_t)cmInvalidColorSpace_);
        return;
    }
    struct image im;
    uint32_t table;
    int kind = pixmap_image(A(c, 1), &im, &table);
    int16_t err = !kind ? cmInvalidSrcMap_ : kind == 2 ? match_table(w, table, NULL)
                                                       : match_image(w, &im, &im, NULL, 0, A(c, 2), A(c, 3));
    R32(c, (uint32_t)(int32_t)err);
}

BRIDGE(b_CWCheckPixMap)
{
    struct world *w = world_of(A(c, 0));
    uint32_t bm = A(c, 4);
    if (!A(c, 0) || !w) {
        if (bm && gr32(bm)) {
            int16_t top = (int16_t)gr16(bm + 6), bottom = (int16_t)gr16(bm + 10);
            uint32_t rb = gr16(bm + 4) & 0x3fff;
            if (bottom > top) memset(g2h(gr32(bm)), 0, (size_t)rb * (size_t)(bottom - top));
        }
        R32(c, A(c, 0) ? (uint32_t)(int32_t)cs_paramErr : 0);
        return;
    }
    if (w->src_space != CS4('R', 'G', 'B', ' ') || w->dst_space != CS4('R', 'G', 'B', ' ') || !bm || !gr32(bm)) {
        R32(c, (uint32_t)(int32_t)(bm ? cmInvalidColorSpace_ : cs_paramErr));
        return;
    }
    struct image im;
    uint32_t table;
    int kind = pixmap_image(A(c, 1), &im, &table);
    uint32_t rb = gr16(bm + 4) & 0x3fff;
    int16_t err;
    if (!kind) {
        err = cmInvalidSrcMap_;
    } else if (kind == 2) {
        uint8_t flags[4096];
        err = match_table(w, table, flags);
        uint32_t pm = A(c, 1), size = gr16(pm + 32);
        int16_t top = (int16_t)gr16(pm + 6), left = (int16_t)gr16(pm + 8), bottom = (int16_t)gr16(pm + 10),
                right = (int16_t)gr16(pm + 12);
        uint32_t width = right > left ? (uint32_t)(right - left) : 0, height = bottom > top ? (uint32_t)(bottom - top) : 0;
        uint8_t *base = g2h(gr32(pm)), *bits = g2h(gr32(bm));
        uint32_t row = gr16(pm + 4) & 0x3fff;
        for (uint32_t y = 0; !err && y < height; ++y)
            for (uint32_t x = 0; x < width; ++x) {
                uint32_t bit = x * size, index = (base[y * row + bit / 8] >> (8 - size - bit % 8)) & ((1u << size) - 1);
                uint8_t mask = (uint8_t)(0x80 >> (x % 8));
                if (flags[index]) bits[y * rb + x / 8] |= mask;
                else bits[y * rb + x / 8] &= (uint8_t)~mask;
            }
    } else {
        err = match_image(w, &im, NULL, g2h(gr32(bm)), rb, A(c, 2), A(c, 3));
    }
    R32(c, (uint32_t)(int32_t)err);
}

static const struct bridge_def defs[] = {
    BFN("_NCWNewColorWorld", b_NCWNewColorWorld),
    BFN("_CWConcatColorWorld", b_CWConcatColorWorld),
    BFN("_NCWConcatColorWorld", b_NCWConcatColorWorld),
    BFN("_CWDisposeColorWorld", b_CWDisposeColorWorld),
    BFN("_CMGetCWInfo", b_CMGetCWInfo),
    BFN("_CWMatchColors", b_CWMatchColors),
    BFN("_CWCheckColors", b_CWCheckColors),
    BFN("_CWMatchBitmap", b_CWMatchBitmap),
    BFN("_CWCheckBitmap", b_CWCheckBitmap),
    BFN("_CMMatchFloatBitmap", b_CMMatchFloatBitmap),
    BFN("_CMFloatBitmapMakeChunky", b_CMFloatBitmapMakeChunky),
    BFN("_CMConvertXYZFloatBitmap", b_CMConvertXYZFloatBitmap),
    BFN("_CMConvertRGBFloatBitmap", b_CMConvertRGBFloatBitmap),
    BFN("_CWNewLinkProfile", b_CWNewLinkProfile),
    BFN("_NCWNewLinkProfile", b_NCWNewLinkProfile),
    BFN("_CWColorWorldGetProperty", b_CWColorWorldGetProperty),
    BFN("_CWColorWorldSetProperty", b_CWColorWorldSetProperty),
    BFN("_CWFillLookupTexture", b_CWFillLookupTexture),
    BFN("_CGColorSpaceCreateWithPlatformColorSpace", b_CGColorSpaceCreateWithPlatformColorSpace),
    BFN("_CWMatchPixMap", b_CWMatchPixMap),
    BFN("_CWCheckPixMap", b_CWCheckPixMap),
    BFN("_CMConvertXYZToLab", b_CMConvertXYZToLab),
    BFN("_CMConvertLabToXYZ", b_CMConvertLabToXYZ),
    BFN("_CMConvertXYZToLuv", b_CMConvertXYZToLuv),
    BFN("_CMConvertLuvToXYZ", b_CMConvertLuvToXYZ),
    BFN("_CMConvertXYZToYxy", b_CMConvertXYZToYxy),
    BFN("_CMConvertYxyToXYZ", b_CMConvertYxyToXYZ),
    BFN("_CMConvertRGBToHLS", b_CMConvertRGBToHLS),
    BFN("_CMConvertHLSToRGB", b_CMConvertHLSToRGB),
    BFN("_CMConvertRGBToHSV", b_CMConvertRGBToHSV),
    BFN("_CMConvertHSVToRGB", b_CMConvertHSVToRGB),
    BFN("_CMConvertRGBToGray", b_CMConvertRGBToGray),
    BFN("_CMConvertXYZToFixedXYZ", b_CMConvertXYZToFixedXYZ),
    BFN("_CMConvertFixedXYZToXYZ", b_CMConvertFixedXYZToXYZ),
    BFN("_CMConvertXYZToXYZ", b_CMConvertXYZToXYZ),
};

void bridge_colorsync_match_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
