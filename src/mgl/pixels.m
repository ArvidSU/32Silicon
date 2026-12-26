#define GL_DO_NOT_WARN_IF_MULTI_GL_VERSION_HEADERS_INCLUDED
#include "fixed.h"

#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "api.h"

void mgl_shader_source(GLuint name, GLsizei count, const char *const *strings, const GLint *lengths);

/* Pixel rectangles and bitmaps, drawn as polygons in window coordinates. */

#define CTX                                                                                                            \
    struct mgl_ctx *ctx = mgl_current;                                                                                 \
    if (!ctx || !ctx->ffp) return

struct window_space {
    struct mgl_list *compiling;
    struct mgl_program *program;
    struct mgl_pipeline_obj *pipeline;
    struct mgl_sampler *sampler;
    int arb[MGL_STAGES];
};

static void enter_window_space(struct mgl_ctx *ctx, struct window_space *w, float x0, float y0, float x1, float y1)
{
    struct mgl_ffp *f = ctx->ffp;
    struct mgl_fixed_state *s = &f->s;
    mgl_imm_sync();
    w->compiling = mgl_list_pause(ctx);
    mgl_glPushAttrib(GL_ALL_ATTRIB_BITS);
    w->program = ctx->program;
    w->pipeline = ctx->pipeline_obj;
    w->sampler = ctx->unit_samplers[0];
    memcpy(w->arb, ctx->arb_enabled, sizeof(w->arb));
    ctx->program = NULL;
    ctx->pipeline_obj = NULL;
    ctx->unit_samplers[0] = NULL;
    memset(ctx->arb_enabled, 0, sizeof(ctx->arb_enabled));
    if (ctx->arb) mgl_arb_enable_changed(ctx);
    s->fog = s->lighting = s->color_sum = s->polygon_stipple = 0;
    mgl_variants_changed(ctx);
    s->clip_enabled = 0;
    memset(s->tex_enabled, 0, sizeof(s->tex_enabled));
    memset(s->gen_enabled, 0, sizeof(s->gen_enabled));
    ctx->cull = ctx->polygon_offset_fill = ctx->polygon_smooth = 0;
    ctx->polygon_mode = ctx->polygon_mode_back = GL_FILL;
    ctx->active_unit = 0;
    mgl_glMatrixMode(GL_TEXTURE);
    mgl_glPushMatrix();
    mgl_glLoadIdentity();
    mgl_glMatrixMode(GL_MODELVIEW);
    mgl_glPushMatrix();
    mgl_glLoadIdentity();
    mgl_glMatrixMode(GL_PROJECTION);
    mgl_glPushMatrix();
    mgl_glLoadIdentity();
    float left = floorf(fminf(x0, x1)), right = ceilf(fmaxf(x0, x1)), bottom = floorf(fminf(y0, y1)), top = ceilf(fmaxf(y0, y1));
    if (right <= left) right = left + 1;
    if (top <= bottom) top = bottom + 1;
    mgl_glOrtho(left, right, bottom, top, -1, 1);
    mgl_glViewport((GLint)left, (GLint)bottom, (GLsizei)(right - left), (GLsizei)(top - bottom));
    mgl_glDepthRange(s->raster[2], s->raster[2]);
    ctx->dirty = MGL_DIRTY_ALL;
}

static void leave_window_space(struct mgl_ctx *ctx, struct window_space *w)
{
    mgl_imm_sync();
    mgl_glMatrixMode(GL_PROJECTION);
    mgl_glPopMatrix();
    mgl_glMatrixMode(GL_MODELVIEW);
    mgl_glPopMatrix();
    ctx->active_unit = 0;
    mgl_glMatrixMode(GL_TEXTURE);
    mgl_glPopMatrix();
    ctx->program = w->program;
    ctx->pipeline_obj = w->pipeline;
    ctx->unit_samplers[0] = w->sampler;
    memcpy(ctx->arb_enabled, w->arb, sizeof(w->arb));
    if (ctx->arb) mgl_arb_enable_changed(ctx);
    mgl_glPopAttrib();
    mgl_list_resume(ctx, w->compiling);
    ctx->dirty = MGL_DIRTY_ALL;
}

static int outside_begin(struct mgl_ctx *ctx, GLsizei w, GLsizei h)
{
    if (ctx->ffp->imm.active) mgl_error(ctx, GL_INVALID_OPERATION);
    else if (w < 0 || h < 0) mgl_error(ctx, GL_INVALID_VALUE);
    else return 1;
    return 0;
}

static int drawn_elsewhere(struct mgl_ctx *ctx, GLenum token)
{
    if (!ctx->render_mode) return 0;
    mgl_feedback_pixels(ctx, token);
    return 1;
}

/* bitmaps in the pixel store modes */

static size_t bit_row(GLint row_length, GLint alignment, GLsizei w)
{
    size_t bytes = ((size_t)(row_length > 0 ? row_length : w) + 7) / 8, align = (size_t)(alignment > 0 ? alignment : 1);
    return (bytes + align - 1) / align * align;
}

static int bit_at(struct mgl_ctx *ctx, const GLubyte *bits, GLsizei w, int x, int y)
{
    const GLubyte *row = bits + bit_row(ctx->unpack_row_length, ctx->unpack_alignment, w) * (size_t)(y + ctx->unpack_skip_rows);
    x += ctx->unpack_skip_pixels;
    return row[x / 8] >> (ctx->unpack_lsb ? x % 8 : 7 - x % 8) & 1;
}

void mgl_polygon_stipple(struct mgl_ctx *ctx, const void *words)
{
    memcpy(ctx->ffp->s.stipple, words, sizeof(ctx->ffp->s.stipple));
    mgl_variants_changed(ctx);
}

void mgl_glPolygonStipple(const GLubyte *mask)
{
    CTX;
    if (!outside_begin(ctx, 0, 0)) return;
    const GLubyte *bits = mgl_unpack_source(ctx, mask);
    if (!bits) return;
    uint32_t words[32] = {0};
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) words[y] |= (uint32_t)bit_at(ctx, bits, 32, x, y) << (31 - x);
    if (!mgl_list_record(ctx, MGL_OP_POLYGON_STIPPLE, (const float *)words, 32)) mgl_polygon_stipple(ctx, words);
}

void mgl_glGetPolygonStipple(GLubyte *mask)
{
    CTX;
    if (!outside_begin(ctx, 0, 0)) return;
    size_t length = bit_row(ctx->pack_row_length, ctx->pack_alignment, 32), skip = length * (size_t)ctx->pack_skip_rows;
    GLubyte *out = mgl_pack_target(ctx, mask, skip + length * 31 + (size_t)(ctx->pack_skip_pixels + 39) / 8);
    if (!out) return;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            int at = x + ctx->pack_skip_pixels;
            GLubyte bit = (GLubyte)(1u << (ctx->pack_lsb ? at % 8 : 7 - at % 8)), *byte = out + skip + length * (size_t)y + at / 8;
            *byte = ctx->ffp->s.stipple[y] >> (31 - x) & 1 ? *byte | bit : *byte & (GLubyte)~bit;
        }
}

static void draw_bitmap(struct mgl_ctx *ctx, const float *a)
{
    struct mgl_fixed_state *s = &ctx->ffp->s;
    if (!s->raster_valid) return;
    mgl_feedback_pixels(ctx, GL_BITMAP_TOKEN);
    int w = (int)a[0], h = (int)a[1], stride = (w + 15) / 16;
    const float *bits = a + 6;
    float x0 = floorf(s->raster[0] - a[2]), y0 = floorf(s->raster[1] - a[3]);
    if (w > 0 && h > 0 && !ctx->render_mode) {
        struct window_space keep;
        enter_window_space(ctx, &keep, x0, y0, x0 + (float)w, y0 + (float)h);
        mgl_glColor4fv(s->raster_color);
        mgl_glBegin(GL_QUADS);
        for (int y = 0; y < h; ++y) {
            const float *row = bits + y * stride;
            for (int x = 0; x < w;) {
                if (!((unsigned)row[x / 16] >> (15 - x % 16) & 1)) {
                    ++x;
                    continue;
                }
                int start = x;
                while (x < w && (unsigned)row[x / 16] >> (15 - x % 16) & 1) ++x;
                float l = x0 + (float)start, r = x0 + (float)x, b = y0 + (float)y;
                mgl_glVertex2f(l, b);
                mgl_glVertex2f(r, b);
                mgl_glVertex2f(r, b + 1);
                mgl_glVertex2f(l, b + 1);
            }
        }
        mgl_glEnd();
        leave_window_space(ctx, &keep);
    }
    s->raster[0] += a[4];
    s->raster[1] += a[5];
}

void mgl_glBitmap(GLsizei w, GLsizei h, GLfloat xorig, GLfloat yorig, GLfloat xmove, GLfloat ymove, const GLubyte *bits)
{
    CTX;
    if (!outside_begin(ctx, w, h)) return;
    bits = bits || ctx->unpack_buffer ? mgl_unpack_source(ctx, bits) : NULL;
    if (!bits) w = h = 0;
    int stride = (w + 15) / 16;
    float *a = calloc(6 + (size_t)stride * (size_t)h, sizeof(float));
    a[0] = (float)w;
    a[1] = (float)h;
    a[2] = xorig;
    a[3] = yorig;
    a[4] = xmove;
    a[5] = ymove;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (bit_at(ctx, bits, w, x, y)) a[6 + y * stride + x / 16] += (float)(1 << (15 - x % 16));
    if (!mgl_list_record(ctx, MGL_OP_BITMAP, a, 6 + stride * h)) draw_bitmap(ctx, a);
    free(a);
}

static struct mgl_texture **private_unit(struct mgl_ctx *ctx)
{
    if (!ctx->pixels) {
        ctx->pixels = mgl_new_texture(ctx, 0, GL_TEXTURE_RECTANGLE_ARB);
        ctx->pixels->created = 1;
        ctx->pixels->target = GL_TEXTURE_RECTANGLE_ARB;
        mgl_sampler_defaults(&ctx->pixels->sampler, GL_TEXTURE_RECTANGLE_ARB);
        ctx->pixels->sampler.min_filter = ctx->pixels->sampler.mag_filter = GL_NEAREST;
    }
    return &ctx->units[ctx->active_unit][mgl_target_slot(GL_TEXTURE_RECTANGLE_ARB)];
}

void mgl_list_bitmap(struct mgl_ctx *ctx, const float *args) { draw_bitmap(ctx, args); }

static void draw_corners(float x0, float y0, float x1, float y1, float w, float h)
{
    mgl_glBegin(GL_QUADS);
    mgl_glTexCoord2f(0, 0);
    mgl_glVertex2f(x0, y0);
    mgl_glTexCoord2f(w, 0);
    mgl_glVertex2f(x1, y0);
    mgl_glTexCoord2f(w, h);
    mgl_glVertex2f(x1, y1);
    mgl_glTexCoord2f(0, h);
    mgl_glVertex2f(x0, y1);
    mgl_glEnd();
}

static void draw_private(struct mgl_ctx *ctx, float w, float h)
{
    struct mgl_fixed_state *s = &ctx->ffp->s;
    float x0 = s->raster[0], y0 = s->raster[1], x1 = x0 + w * s->zoom[0], y1 = y0 + h * s->zoom[1];
    struct window_space keep;
    enter_window_space(ctx, &keep, x0, y0, x1, y1);
    *private_unit(ctx) = ctx->pixels;
    mgl_glEnable(GL_TEXTURE_RECTANGLE_ARB);
    mgl_glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    draw_corners(x0, y0, x1, y1, w, h);
    leave_window_space(ctx, &keep);
}

static void load_private(struct mgl_ctx *ctx, GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid *pixels)
{
    struct mgl_texture **unit = private_unit(ctx), *before = *unit;
    *unit = ctx->pixels;
    mgl_glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, w, h, 0, format, type, pixels);
    *unit = before;
    ctx->dirty |= MGL_DIRTY_TEXTURES;
}

/* Depths go through every test that a polygon in the raster color would. */
static void draw_depths(struct mgl_ctx *ctx, const float *depths, GLsizei w, GLsizei h)
{
    if (!ctx->depth_program) {
        const char *text = "#version 110\n#extension GL_ARB_texture_rectangle : enable\nuniform sampler2DRect image;\n"
                           "void main() { gl_FragColor = gl_Color; gl_FragDepth = texture2DRect(image, gl_TexCoord[0].st).r; }\n";
        GLuint shader = mgl_glCreateShader(GL_FRAGMENT_SHADER), name = mgl_glCreateProgram();
        mgl_shader_source(shader, 1, &text, NULL);
        mgl_glCompileShader(shader);
        mgl_glAttachShader(name, shader);
        mgl_glLinkProgram(name);
        mgl_glDeleteShader(shader);
        ctx->depth_program = mgl_names_remove(&ctx->share->programs, name);
    }
    struct mgl_fixed_state *s = &ctx->ffp->s;
    float x0 = s->raster[0], y0 = s->raster[1], x1 = x0 + (float)w * s->zoom[0], y1 = y0 + (float)h * s->zoom[1];
    struct window_space keep;
    struct mgl_store_modes modes;
    enter_window_space(ctx, &keep, x0, y0, x1, y1);
    mgl_unpack_plainly(ctx, &modes);
    ctx->transfer_touched = 0;
    ctx->program = ctx->depth_program;
    *private_unit(ctx) = ctx->pixels;
    mgl_glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, depths);
    mgl_unpack_restore(ctx, &modes);
    mgl_glColor4fv(s->raster_color);
    draw_corners(x0, y0, x1, y1, (float)w, (float)h);
    leave_window_space(ctx, &keep);
}

static void put_values(struct mgl_ctx *ctx, GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid *pixels, const GLint *from)
{
    struct mgl_fixed_state *s = &ctx->ffp->s;
    float *depths = NULL, *stencils = NULL;
    int both = format == GL_DEPTH_STENCIL_EXT;
    if (both && from) {
        depths = mgl_transfer_values(ctx, w, h, GL_DEPTH_COMPONENT, GL_FLOAT, NULL, from);
        stencils = mgl_transfer_values(ctx, w, h, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, NULL, from);
    } else if (both) {
        uint32_t *packed = mgl_keep_image(ctx, w, h, format, &type, pixels);
        size_t n = (size_t)w * (size_t)h;
        float *all = malloc(n * sizeof(float));
        uint8_t *low = malloc(n);
        for (size_t k = 0; k < n; ++k) {
            all[k] = (float)((packed[k] >> 8) / 16777215.0);
            low[k] = (uint8_t)packed[k];
        }
        struct mgl_store_modes modes;
        mgl_unpack_plainly(ctx, &modes);
        depths = mgl_transfer_values(ctx, w, h, GL_DEPTH_COMPONENT, GL_FLOAT, all, NULL);
        stencils = mgl_transfer_values(ctx, w, h, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, low, NULL);
        mgl_unpack_restore(ctx, &modes);
        free(packed);
        free(all);
        free(low);
    } else {
        float *values = mgl_transfer_values(ctx, w, h, format, type, pixels, from);
        if (format == GL_DEPTH_COMPONENT) depths = values;
        else stencils = values;
    }
    if (depths && !both) draw_depths(ctx, depths, w, h);
    else if (stencils && !mgl_draw_values(ctx, depths, stencils, w, h, s->raster, s->zoom)) mgl_error(ctx, GL_INVALID_OPERATION);
    free(depths);
    free(stencils);
}

static int holds_values(GLenum format) { return format == GL_DEPTH_COMPONENT || format == GL_STENCIL_INDEX || format == GL_DEPTH_STENCIL_EXT; }

static void draw_loaded(struct mgl_ctx *ctx)
{
    const struct mgl_level *l = &ctx->pixels->levels[0];
    if (!mgl_transfer_sinks(ctx) && l->width && l->height) draw_private(ctx, (float)l->width, (float)l->height);
}

void mgl_glDrawPixels(GLsizei w, GLsizei h, GLenum format, GLenum type, const GLvoid *pixels)
{
    CTX;
    if (!outside_begin(ctx, w, h) || !w || !h || (!pixels && !ctx->unpack_buffer)) return;
    if (mgl_list_compiling(ctx)) {
        GLenum kept_type = type;
        void *image = mgl_keep_image(ctx, w, h, format, &kept_type, pixels);
        NSData *kept = [[NSData alloc] initWithBytesNoCopy:image length:(NSUInteger)w * (NSUInteger)h freeWhenDone:YES];
        mgl_list_call(ctx, ^{
            struct mgl_store_modes modes;
            struct mgl_ctx *now = mgl_current;
            mgl_unpack_plainly(now, &modes);
            now->transfer_touched = modes.touched;
            mgl_glDrawPixels(w, h, format, kept_type, kept.bytes);
            mgl_unpack_restore(now, &modes);
        });
        [kept release];
        return;
    }
    if (!ctx->ffp->s.raster_valid || drawn_elsewhere(ctx, GL_DRAW_PIXEL_TOKEN)) return;
    if (holds_values(format)) {
        put_values(ctx, w, h, format, type, pixels, NULL);
        return;
    }
    load_private(ctx, w, h, format, type, pixels);
    draw_loaded(ctx);
}

void mgl_glCopyPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum type)
{
    CTX;
    if (!outside_begin(ctx, w, h) || !w || !h || x < 0 || y < 0) return;
    MGL_LISTED(ctx, mgl_glCopyPixels(x, y, w, h, type));
    if (!ctx->ffp->s.raster_valid || drawn_elsewhere(ctx, GL_COPY_PIXEL_TOKEN)) return;
    if (type == GL_DEPTH || type == GL_STENCIL || type == GL_DEPTH_STENCIL_EXT) {
        const GLint from[2] = {x, y};
        put_values(ctx, w, h, type == GL_DEPTH ? GL_DEPTH_COMPONENT : type == GL_STENCIL ? GL_STENCIL_INDEX : type, 0, NULL, from);
        return;
    }
    if (type != GL_COLOR) {
        mgl_error(ctx, GL_INVALID_ENUM);
        return;
    }
    struct mgl_texture **unit = private_unit(ctx), *before = *unit;
    *unit = ctx->pixels;
    mgl_glCopyTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, x, y, w, h, 0);
    *unit = before;
    ctx->dirty |= MGL_DIRTY_TEXTURES;
    draw_loaded(ctx);
}

/* The bias is in units of the whole depth range here, not of its smallest step. */
void mgl_glPolygonOffsetEXT(GLfloat factor, GLfloat bias) { mgl_glPolygonOffset(factor, bias * 16777216.0f); }

GLboolean mgl_glAreTexturesResident(GLsizei n, const GLuint *names, GLboolean *residences) { return GL_TRUE; }

void mgl_glTexSubImage1D(GLenum target, GLint level, GLint x, GLsizei w, GLenum format, GLenum type, const GLvoid *pixels)
{
    mgl_glTexSubImage2D(target, level, x, 0, w, 1, format, type, pixels);
}

void mgl_glCopyTexImage1D(GLenum target, GLint level, GLenum internal, GLint x, GLint y, GLsizei w, GLint border)
{
    mgl_glCopyTexImage2D(target, level, internal, x, y, w, 1, border);
}

void mgl_glCopyTexSubImage1D(GLenum target, GLint level, GLint xoff, GLint x, GLint y, GLsizei w)
{
    mgl_glCopyTexSubImage2D(target, level, xoff, 0, x, y, w, 1);
}
