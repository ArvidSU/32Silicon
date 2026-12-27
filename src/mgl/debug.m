#include "mgl.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void s32_gl_write_png(const char *path, int w, int h, const uint8_t *rgba_bottom_up);

struct pending_dump {
    id<MTLBuffer> buffer;
    MTLPixelFormat format;
    int width, height, pass, slot;
};

static const char *dump_dir;
static int dump_frame = -1, dump_every, dump_count = 1;
static struct pending_dump *pending;
static int npending, pass_index;

static int enabled(struct mgl_ctx *ctx)
{
    static int checked;
    if (!checked) {
        checked = 1;
        dump_dir = getenv("S32_MGL_PASS_DUMP");
        const char *f = getenv("S32_MGL_DUMP_FRAME");
        dump_frame = f ? atoi(f) : -1;
        f = getenv("S32_MGL_DUMP_EVERY");
        dump_every = f ? atoi(f) : 0;
        f = getenv("S32_MGL_DUMP_COUNT");
        dump_count = f && atoi(f) > 0 ? atoi(f) : 1;
    }
    if (!dump_dir || dump_frame < 0 || (int)ctx->frames < dump_frame) return 0;
    int since = (int)ctx->frames - dump_frame;
    if (dump_every <= 0) return since == 0;
    return since % dump_every == 0 && since / dump_every < dump_count;
}

int mgl_debug_bytes(MTLPixelFormat f)
{
    switch (f) {
    case MTLPixelFormatR8Unorm: case MTLPixelFormatR8Uint: return 1;
    case MTLPixelFormatRG8Unorm: case MTLPixelFormatR16Float: case MTLPixelFormatR16Unorm: return 2;
    case MTLPixelFormatRGBA16Float: case MTLPixelFormatRG32Float: case MTLPixelFormatRGBA16Unorm: case MTLPixelFormatRGBA16Snorm: return 8;
    case MTLPixelFormatRGBA32Float: return 16;
    default: return 4;
    }
}

static float half(const uint8_t *p)
{
    __fp16 h;
    memcpy(&h, p, 2);
    return (float)h;
}

static float f11(uint32_t v, int mbits)
{
    int e = (int)(v >> mbits) & 31, m = (int)(v & ((1u << mbits) - 1));
    if (!e) return m / (float)(1 << mbits) / 16384.0f;
    if (e == 31) return 65504.0f;
    return (1.0f + m / (float)(1 << mbits)) * ldexpf(1.0f, e - 15);
}

void mgl_debug_decode(MTLPixelFormat f, const uint8_t *p, float out[4])
{
    out[0] = out[1] = out[2] = 0;
    out[3] = 1;
    switch (f) {
    case MTLPixelFormatRGBA16Float: for (int k = 0; k < 4; ++k) out[k] = half(p + 2 * k); break;
    case MTLPixelFormatRG16Float: out[0] = half(p); out[1] = half(p + 2); break;
    case MTLPixelFormatR16Float: out[0] = out[1] = out[2] = half(p); break;
    case MTLPixelFormatRGBA32Float: memcpy(out, p, 16); break;
    case MTLPixelFormatRG32Float: memcpy(out, p, 8); break;
    case MTLPixelFormatR32Float: case MTLPixelFormatDepth32Float: memcpy(out, p, 4); out[1] = out[2] = out[0]; break;
    case MTLPixelFormatRG11B10Float: {
        uint32_t v;
        memcpy(&v, p, 4);
        out[0] = f11(v & 0x7ff, 6);
        out[1] = f11((v >> 11) & 0x7ff, 6);
        out[2] = f11(v >> 22, 5);
        break;
    }
    case MTLPixelFormatRGB10A2Unorm: {
        uint32_t v;
        memcpy(&v, p, 4);
        out[0] = (v & 1023) / 1023.0f;
        out[1] = ((v >> 10) & 1023) / 1023.0f;
        out[2] = ((v >> 20) & 1023) / 1023.0f;
        out[3] = (v >> 30) / 3.0f;
        break;
    }
    case MTLPixelFormatBGRA8Unorm: case MTLPixelFormatBGRA8Unorm_sRGB:
        out[0] = p[2] / 255.0f; out[1] = p[1] / 255.0f; out[2] = p[0] / 255.0f; out[3] = p[3] / 255.0f;
        break;
    case MTLPixelFormatR8Unorm: out[0] = out[1] = out[2] = p[0] / 255.0f; break;
    case MTLPixelFormatR16Unorm: { uint16_t v; memcpy(&v, p, 2); out[0] = out[1] = out[2] = v / 65535.0f; break; }
    case MTLPixelFormatRG16Unorm: case MTLPixelFormatRGBA16Unorm: {
        uint16_t v[4] = {0, 0, 0, 65535};
        memcpy(v, p, f == MTLPixelFormatRG16Unorm ? 4 : 8);
        for (int k = 0; k < 4; ++k) out[k] = v[k] / 65535.0f;
        break;
    }
    case MTLPixelFormatRG8Unorm: out[0] = p[0] / 255.0f; out[1] = p[1] / 255.0f; break;
    case MTLPixelFormatR32Uint: { uint32_t v; memcpy(&v, p, 4); out[0] = out[1] = out[2] = (v & 255) / 255.0f; break; }
    default: for (int k = 0; k < 4; ++k) out[k] = p[k] / 255.0f; break;
    }
}

void mgl_debug_pass(struct mgl_ctx *ctx, const char *what, id<MTLTexture> const *colors, int ncolors, id<MTLTexture> depth,
                    int draws)
{
    if (!enabled(ctx)) return;
    char line[1536];
    char line2[1024];
    snprintf(line2, sizeof(line2), "%s", ctx->dbg_label);
    int at = snprintf(line, sizeof(line), "mgl pass %d (%s) draws %d targets %s [%s]:", pass_index, what, draws, ctx->dbg_targets, line2);
    ctx->dbg_label[0] = 0;
    for (int k = 0; k < ncolors; ++k)
        if (colors[k]) at += snprintf(line + at, sizeof(line) - (size_t)at, " c%d %lux%lu fmt %lu", k, (unsigned long)colors[k].width,
                                      (unsigned long)colors[k].height, (unsigned long)colors[k].pixelFormat);
    if (depth) snprintf(line + at, sizeof(line) - (size_t)at, " d %lux%lu fmt %lu", (unsigned long)depth.width, (unsigned long)depth.height,
                        (unsigned long)depth.pixelFormat);
    fprintf(stderr, "%s\n", line);
    for (int k = 0; k <= ncolors; ++k) {
        id<MTLTexture> t = k < ncolors ? colors[k] : depth;
        if (!t || t.sampleCount > 1 || t.textureType == MTLTextureType3D) continue;
        MTLPixelFormat f = t.pixelFormat;
        if (f == MTLPixelFormatDepth32Float_Stencil8 || f == MTLPixelFormatStencil8) continue;
        int bpp = mgl_debug_bytes(f);
        NSUInteger row = t.width * (NSUInteger)bpp;
        id<MTLBuffer> b = [ctx->device newBufferWithLength:row * t.height options:MTLResourceStorageModeShared];
        [mgl_blit_encoder(ctx) copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
                                    sourceSize:MTLSizeMake(t.width, t.height, 1) toBuffer:b destinationOffset:0
                        destinationBytesPerRow:row destinationBytesPerImage:row * t.height];
        pending = realloc(pending, sizeof(*pending) * (size_t)(npending + 1));
        pending[npending] = (struct pending_dump){b, f, (int)t.width, (int)t.height, pass_index, k < ncolors ? k : 9};
        ++npending;
    }
    ++pass_index;
}

void mgl_debug_frame_end(struct mgl_ctx *ctx)
{
    if (!npending) return;
    mgl_finish(ctx);
    for (int k = 0; k < npending; ++k) {
        struct pending_dump *d = &pending[k];
        int bpp = mgl_debug_bytes(d->format);
        int step = (d->width + 959) / 960;
        if (step < 1) step = 1;
        int ow = d->width / step, oh = d->height / step;
        if (ow < 1) ow = 1;
        if (oh < 1) oh = 1;
        uint8_t *rgba = malloc((size_t)ow * (size_t)oh * 4);
        const uint8_t *src = d->buffer.contents;
        for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) {
                int i = y * ow + x;
                float c[4];
                mgl_debug_decode(d->format, src + ((size_t)(y * step) * (size_t)d->width + (size_t)(x * step)) * (size_t)bpp, c);
                for (int j = 0; j < 3; ++j) {
                    float v = c[j] / (1.0f + (c[j] > 1 ? c[j] - 1 : 0));
                    rgba[i * 4 + j] = (uint8_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255.0f + 0.5f);
                }
                rgba[i * 4 + 3] = 255;
            }
        char path[1024];
        snprintf(path, sizeof(path), "%s/f%u-p%03d-%c%d-fmt%lu.png", dump_dir, ctx->frames, d->pass, d->slot == 9 ? 'd' : 'c',
                 d->slot == 9 ? 0 : d->slot, (unsigned long)d->format);
        s32_gl_write_png(path, ow, oh, rgba);
        free(rgba);
        [d->buffer release];
    }
    free(pending);
    pending = NULL;
    npending = 0;
    fprintf(stderr, "mgl: wrote the passes of frame %u to %s\n", ctx->frames, dump_dir);
}

static void shader_name(struct mgl_program *p, char *out, size_t size)
{
    out[0] = 0;
    if (!p) return;
    for (int k = 0; k < p->nshaders; ++k) {
        const char *src = p->shaders[k]->source;
        const char *name = src ? strstr(src, "Name: ") : NULL;
        if (!name) continue;
        name += 6;
        size_t n = strcspn(name, "\r\n");
        if (n >= size) n = size - 1;
        memcpy(out, name, n);
        out[n] = 0;
        return;
    }
    snprintf(out, size, "program %u", p->name);
}

void mgl_debug_targets(struct mgl_ctx *ctx, const char *names)
{
    if (!enabled(ctx)) return;
    snprintf(ctx->dbg_targets, sizeof(ctx->dbg_targets), "%s", names);
}

static int sampler_target_slot(GLenum target)
{
    switch (target) {
    case GL_TEXTURE_1D: return 0;
    case GL_TEXTURE_3D: return 2;
    case GL_TEXTURE_CUBE_MAP: return 3;
    case GL_TEXTURE_RECTANGLE: return 4;
    case GL_TEXTURE_2D_ARRAY: return 5;
    case GL_TEXTURE_BUFFER: return 6;
    case GL_TEXTURE_2D_MULTISAMPLE: return 7;
    default: return 1;
    }
}

void mgl_debug_draw(struct mgl_ctx *ctx, struct mgl_program *vp, struct mgl_program *fp)
{
    if (!enabled(ctx)) return;
    char a[120], b[120];
    shader_name(vp, a, sizeof(a));
    shader_name(fp, b, sizeof(b));
    unsigned arb[2] = {0, 0};
    mgl_arb_debug(ctx, arb, dump_dir);
    if (arb[0] || arb[1]) {
        snprintf(a, sizeof(a), "vp %u", arb[0]);
        snprintf(b, sizeof(b), "fp %u", arb[1]);
    }
    {
        char line[2048];
        int at = snprintf(line, sizeof(line), "mgl draw %d: %s | %s | blend %d %x %x depth %d %x mask %d | reads", pass_index, a, b,
                          ctx->blend[0].enabled, ctx->blend[0].src_rgb, ctx->blend[0].dst_rgb, ctx->depth_test, ctx->depth_func,
                          ctx->depth_mask);
        struct mgl_program *ps[2] = {vp, fp};
        for (int s = 0; s < 2; ++s) {
            struct mgl_program *p = ps[s];
            if (!p || (s == 1 && p == vp)) continue;
            for (int k = 0; k < p->sl.nuniforms && at < (int)sizeof(line) - 160; ++k) {
                struct mgl_sl_uniform *u = &p->sl.uniforms[k];
                if (!u->sampled) continue;
                GLint unit = p->sampler_units[u->slot];
                struct mgl_texture *t = unit >= 0 && unit < MGL_UNITS ? ctx->units[unit][sampler_target_slot(u->target)] : NULL;
                at += snprintf(line + at, sizeof(line) - (size_t)at, " u%d:%x(%x %dx%d %x%s cmp %x %x decode %x levels %d-%d of %d filter %x %x)",
                               unit, t ? t->name : 0, t ? t->target : 0, t ? t->levels[0].width : 0, t ? t->levels[0].height : 0,
                               t ? t->internal : 0, u->shadow ? " shadow" : "", t ? t->sampler.compare_mode : 0,
                               t ? t->sampler.compare_func : 0, t ? t->sampler.srgb_decode : 0, t ? t->base_level : 0, t ? t->max_level : 0,
                               t ? t->mtl_levels : 0, t ? t->sampler.min_filter : 0, t ? t->sampler.mag_filter : 0);
            }
        }
        fprintf(stderr, "%s\n", line);
    }
    if (ctx->dbg_label[0]) return;
    int at = snprintf(ctx->dbg_label, sizeof(ctx->dbg_label), "%s | %s | reads", a, b);
    struct mgl_program *ps[2] = {vp, fp};
    for (int s = 0; s < 2; ++s) {
        struct mgl_program *p = ps[s];
        if (!p || (s == 1 && p == vp)) continue;
        for (int k = 0; k < p->sl.nuniforms && at < (int)sizeof(ctx->dbg_label) - 24; ++k) {
            struct mgl_sl_uniform *u = &p->sl.uniforms[k];
            if (!u->sampled) continue;
            GLint unit = p->sampler_units[u->slot];
            struct mgl_texture *t = unit >= 0 && unit < MGL_UNITS ? ctx->units[unit][sampler_target_slot(u->target)] : NULL;
            at += snprintf(ctx->dbg_label + at, sizeof(ctx->dbg_label) - (size_t)at, " u%d:%x", unit, t ? t->name : 0);
        }
    }
}
