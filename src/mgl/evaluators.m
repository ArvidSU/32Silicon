#define GL_DO_NOT_WARN_IF_MULTI_GL_VERSION_HEADERS_INCLUDED
#include "fixed.h"

#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "api.h"

enum { COLOR, INDEX, NORMAL, TEXCOORD1, TEXCOORD2, TEXCOORD3, TEXCOORD4, VERTEX3, VERTEX4, AUTO_NORMAL = 1 << 18, MAX_ORDER = 30 };

static const int components[9] = {4, 1, 3, 1, 2, 3, 4, 3, 4};

#define CTX                                                                                                            \
    struct mgl_ctx *ctx = mgl_current;                                                                                 \
    if (!ctx || !ctx->ffp) return

unsigned mgl_map_bit(GLenum cap)
{
    if (cap >= GL_MAP1_COLOR_4 && cap <= GL_MAP1_VERTEX_4) return 1u << (cap - GL_MAP1_COLOR_4);
    if (cap >= GL_MAP2_COLOR_4 && cap <= GL_MAP2_VERTEX_4) return 1u << (9 + cap - GL_MAP2_COLOR_4);
    return cap == GL_AUTO_NORMAL ? AUTO_NORMAL : 0;
}

static struct mgl_map *map_named(struct mgl_ctx *ctx, int dimension, GLenum target)
{
    GLenum first = dimension == 1 ? GL_MAP1_COLOR_4 : GL_MAP2_COLOR_4;
    if (target < first || target > first + VERTEX4) {
        mgl_error(ctx, GL_INVALID_ENUM);
        return NULL;
    }
    return &ctx->ffp->maps[dimension - 1][target - first];
}

static void fill(struct mgl_ctx *ctx, struct mgl_map *m, int n, const double domain[4], GLint ustride, GLint uorder, GLint vstride,
                 GLint vorder, const void *points, int doubles)
{
    if (domain[0] == domain[1] || domain[2] == domain[3] || ustride < n || vstride < n || uorder < 1 || vorder < 1 ||
        uorder > MAX_ORDER || vorder > MAX_ORDER) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return;
    }
    float *copy = malloc(sizeof(float) * (size_t)(n * uorder * vorder)), *out = copy;
    for (int i = 0; i < uorder; ++i)
        for (int j = 0; j < vorder; ++j)
            for (int k = 0; k < n; ++k) {
                int at = i * ustride + j * vstride + k;
                *out++ = doubles ? (float)((const double *)points)[at] : ((const float *)points)[at];
            }
    free(m->points);
    m->points = copy;
    m->size = n;
    m->order[0] = uorder;
    m->order[1] = vorder;
    for (int k = 0; k < 4; ++k) m->domain[k] = (float)domain[k];
}

static void define(struct mgl_ctx *ctx, int dimension, GLenum target, const double domain[4], GLint ustride, GLint uorder,
                   GLint vstride, GLint vorder, const void *points, int doubles)
{
    struct mgl_map *m = map_named(ctx, dimension, target);
    if (m) fill(ctx, m, components[m - ctx->ffp->maps[dimension - 1]], domain, ustride, uorder, vstride, vorder, points, doubles);
}

static void define_attrib(struct mgl_ctx *ctx, int dimension, GLuint index, GLuint size, const double domain[4], GLint ustride,
                          GLint uorder, GLint vstride, GLint vorder, const void *points, int doubles)
{
    if (index >= MGL_ATTRIBS || size < 1 || size > 4) mgl_error(ctx, GL_INVALID_VALUE);
    else fill(ctx, &ctx->ffp->attrib_maps[dimension - 1][index], (int)size, domain, ustride, uorder, vstride, vorder, points, doubles);
}

void mgl_glMap1f(GLenum target, GLfloat u1, GLfloat u2, GLint stride, GLint order, const GLfloat *points)
{
    CTX;
    define(ctx, 1, target, (double[4]){u1, u2, 0, 1}, stride, order, MAX_ORDER, 1, points, 0);
}

void mgl_glMap1d(GLenum target, GLdouble u1, GLdouble u2, GLint stride, GLint order, const GLdouble *points)
{
    CTX;
    define(ctx, 1, target, (double[4]){u1, u2, 0, 1}, stride, order, MAX_ORDER, 1, points, 1);
}

void mgl_glMap2f(GLenum target, GLfloat u1, GLfloat u2, GLint ustride, GLint uorder, GLfloat v1, GLfloat v2, GLint vstride,
                 GLint vorder, const GLfloat *points)
{
    CTX;
    define(ctx, 2, target, (double[4]){u1, u2, v1, v2}, ustride, uorder, vstride, vorder, points, 0);
}

void mgl_glMap2d(GLenum target, GLdouble u1, GLdouble u2, GLint ustride, GLint uorder, GLdouble v1, GLdouble v2, GLint vstride,
                 GLint vorder, const GLdouble *points)
{
    CTX;
    define(ctx, 2, target, (double[4]){u1, u2, v1, v2}, ustride, uorder, vstride, vorder, points, 1);
}

void mgl_glMapVertexAttrib1fAPPLE(GLuint index, GLuint size, GLfloat u1, GLfloat u2, GLint stride, GLint order, const GLfloat *points)
{
    CTX;
    define_attrib(ctx, 1, index, size, (double[4]){u1, u2, 0, 1}, stride, order, MAX_ORDER, 1, points, 0);
}

void mgl_glMapVertexAttrib1dAPPLE(GLuint index, GLuint size, GLdouble u1, GLdouble u2, GLint stride, GLint order, const GLdouble *points)
{
    CTX;
    define_attrib(ctx, 1, index, size, (double[4]){u1, u2, 0, 1}, stride, order, MAX_ORDER, 1, points, 1);
}

void mgl_glMapVertexAttrib2fAPPLE(GLuint index, GLuint size, GLfloat u1, GLfloat u2, GLint ustride, GLint uorder, GLfloat v1, GLfloat v2,
                                  GLint vstride, GLint vorder, const GLfloat *points)
{
    CTX;
    define_attrib(ctx, 2, index, size, (double[4]){u1, u2, v1, v2}, ustride, uorder, vstride, vorder, points, 0);
}

void mgl_glMapVertexAttrib2dAPPLE(GLuint index, GLuint size, GLdouble u1, GLdouble u2, GLint ustride, GLint uorder, GLdouble v1, GLdouble v2,
                                  GLint vstride, GLint vorder, const GLdouble *points)
{
    CTX;
    define_attrib(ctx, 2, index, size, (double[4]){u1, u2, v1, v2}, ustride, uorder, vstride, vorder, points, 1);
}

static unsigned *attrib_maps_on(struct mgl_ctx *ctx, GLuint index, GLenum pname)
{
    if (index < MGL_ATTRIBS && (pname == GL_VERTEX_ATTRIB_MAP1_APPLE || pname == GL_VERTEX_ATTRIB_MAP2_APPLE))
        return &ctx->ffp->s.attrib_maps[pname - GL_VERTEX_ATTRIB_MAP1_APPLE];
    mgl_error(ctx, index < MGL_ATTRIBS ? GL_INVALID_ENUM : GL_INVALID_VALUE);
    return NULL;
}

void mgl_glEnableVertexAttribAPPLE(GLuint index, GLenum pname)
{
    CTX;
    MGL_LISTED(ctx, mgl_glEnableVertexAttribAPPLE(index, pname));
    unsigned *on = attrib_maps_on(ctx, index, pname);
    if (on) *on |= 1u << index;
}

void mgl_glDisableVertexAttribAPPLE(GLuint index, GLenum pname)
{
    CTX;
    MGL_LISTED(ctx, mgl_glDisableVertexAttribAPPLE(index, pname));
    unsigned *on = attrib_maps_on(ctx, index, pname);
    if (on) *on &= ~(1u << index);
}

GLboolean mgl_glIsVertexAttribEnabledAPPLE(GLuint index, GLenum pname)
{
    struct mgl_ctx *ctx = mgl_current;
    if (!ctx || !ctx->ffp) return 0;
    unsigned *on = attrib_maps_on(ctx, index, pname);
    return on && *on >> index & 1;
}

/* Returns how many values there are, or 0 when the name is not about maps. */
int mgl_attrib_map_get(struct mgl_ctx *ctx, GLuint index, GLenum pname, float *out)
{
    if (!ctx->ffp || pname < GL_VERTEX_ATTRIB_MAP1_SIZE_APPLE || pname > GL_VERTEX_ATTRIB_MAP2_DOMAIN_APPLE) return 0;
    int k = (int)(pname - GL_VERTEX_ATTRIB_MAP1_SIZE_APPLE), dimension = k / 4 + 1;
    const struct mgl_map *m = &ctx->ffp->attrib_maps[dimension - 1][index];
    int size = m->points ? m->size : 4, count = m->points ? size * m->order[0] * m->order[1] : 4;
    static const float none[4] = {0, 0, 0, 1};
    switch (k % 4) {
    case 0: *out = (float)size; return 1;
    case 1: memcpy(out, m->points ? m->points : none, sizeof(float) * (size_t)count); return count;
    case 2:
        for (int d = 0; d < dimension; ++d) out[d] = m->points ? (float)m->order[d] : 1;
        return dimension;
    default:
        for (int d = 0; d < 2 * dimension; ++d) out[d] = m->points ? m->domain[d] : (float)(d & 1);
        return 2 * dimension;
    }
}

/* Bernstein weights of one order at t, and their derivatives. */
static void weights(int order, float t, float *w, float *d)
{
    float lower[MAX_ORDER + 1] = {1};
    w[0] = 1;
    for (int k = 1; k < order; ++k) {
        memcpy(lower, w, sizeof(float) * (size_t)k);
        w[k] = 0;
        for (int i = k; i >= 0; --i) w[i] = (i < k ? lower[i] * (1 - t) : 0) + (i ? lower[i - 1] * t : 0);
    }
    for (int i = 0; i < order; ++i)
        d[i] = order < 2 ? 0 : (float)(order - 1) * ((i ? lower[i - 1] : 0) - (i < order - 1 ? lower[i] : 0));
}

static void evaluate(const struct mgl_map *m, int n, float u, float v, float *out, float *du, float *dv)
{
    float wu[MAX_ORDER], wv[MAX_ORDER], gu[MAX_ORDER], gv[MAX_ORDER];
    weights(m->order[0], (u - m->domain[0]) / (m->domain[1] - m->domain[0]), wu, gu);
    weights(m->order[1], (v - m->domain[2]) / (m->domain[3] - m->domain[2]), wv, gv);
    for (int k = 0; k < n; ++k) {
        out[k] = du[k] = dv[k] = 0;
        for (int i = 0; i < m->order[0]; ++i)
            for (int j = 0; j < m->order[1]; ++j) {
                float p = m->points[(i * m->order[1] + j) * n + k];
                out[k] += wu[i] * wv[j] * p;
                du[k] += gu[i] * wv[j] * p;
                dv[k] += wu[i] * gv[j] * p;
            }
    }
}

static int programmed(const struct mgl_ctx *ctx)
{
    if (ctx->program) return !ctx->program->made[MGL_VERTEX];
    return ctx->pipeline_obj || ctx->arb_enabled[MGL_VERTEX];
}

static void coord_attribs(struct mgl_ctx *ctx, int dimension, unsigned on, float u, float v)
{
    const struct mgl_map *maps = ctx->ffp->attrib_maps[dimension - 1];
    float keep[MGL_ATTRIBS][4], at[4] = {0, 0, 0, 1}, du[4], dv[4];
    for (int k = 1; k < MGL_ATTRIBS; ++k) {
        if (!(on >> k & 1) || !maps[k].points) continue;
        float value[4] = {0, 0, 0, 1};
        memcpy(keep[k], ctx->current_attrib[k], 16);
        evaluate(&maps[k], maps[k].size, u, v, value, du, dv);
        mgl_glVertexAttrib4f((GLuint)k, value[0], value[1], value[2], value[3]);
    }
    evaluate(&maps[0], maps[0].size, u, v, at, du, dv);
    mgl_glVertex4f(at[0], at[1], at[2], at[3]);
    for (int k = 1; k < MGL_ATTRIBS; ++k)
        if (on >> k & 1 && maps[k].points) mgl_glVertexAttrib4f((GLuint)k, keep[k][0], keep[k][1], keep[k][2], keep[k][3]);
}

static void coord(struct mgl_ctx *ctx, int dimension, float u, float v)
{
    unsigned attribs = ctx->ffp->s.attrib_maps[dimension - 1];
    if (attribs & 1 && ctx->ffp->attrib_maps[dimension - 1][0].points && programmed(ctx)) {
        coord_attribs(ctx, dimension, attribs, u, v);
        return;
    }
    const struct mgl_map *maps = ctx->ffp->maps[dimension - 1];
    unsigned on = ctx->ffp->s.maps;
    unsigned enabled = dimension == 1 ? on & 0x1ff : on >> 9 & 0x1ff;
    int position = enabled >> VERTEX4 & 1 ? VERTEX4 : enabled >> VERTEX3 & 1 ? VERTEX3 : -1;
    if (position < 0 || !maps[position].points) return;
    float keep[3][4], at[4] = {0, 0, 0, 1}, value[4], du[4], dv[4];
    memcpy(keep[0], ctx->current_attrib[MGL_ATTRIB_COLOR], 16);
    memcpy(keep[1], ctx->current_attrib[MGL_ATTRIB_NORMAL], 16);
    memcpy(keep[2], ctx->current_attrib[MGL_ATTRIB_TEXCOORD0], 16);
    evaluate(&maps[position], components[position], u, v, at, du, dv);
    if (enabled & 1u << COLOR && maps[COLOR].points) {
        evaluate(&maps[COLOR], 4, u, v, value, (float[4]){0}, (float[4]){0});
        mgl_glColor4fv(value);
    }
    if (dimension == 2 && on & AUTO_NORMAL) {
        float n[3] = {du[1] * dv[2] - du[2] * dv[1], du[2] * dv[0] - du[0] * dv[2], du[0] * dv[1] - du[1] * dv[0]};
        float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (length > 0) mgl_glNormal3f(n[0] / length, n[1] / length, n[2] / length);
    } else if (enabled & 1u << NORMAL && maps[NORMAL].points) {
        evaluate(&maps[NORMAL], 3, u, v, value, (float[4]){0}, (float[4]){0});
        mgl_glNormal3f(value[0], value[1], value[2]);
    }
    for (int k = TEXCOORD4; k >= TEXCOORD1; --k) {
        if (!(enabled & 1u << k) || !maps[k].points) continue;
        float t[4] = {0, 0, 0, 1};
        evaluate(&maps[k], components[k], u, v, t, (float[4]){0}, (float[4]){0});
        mgl_glTexCoord4f(t[0], t[1], t[2], t[3]);
        break;
    }
    mgl_glVertex4f(at[0], at[1], at[2], at[3]);
    if (memcmp(keep[0], ctx->current_attrib[MGL_ATTRIB_COLOR], 16)) mgl_glColor4fv(keep[0]);
    if (memcmp(keep[1], ctx->current_attrib[MGL_ATTRIB_NORMAL], 16)) mgl_glNormal3f(keep[1][0], keep[1][1], keep[1][2]);
    if (memcmp(keep[2], ctx->current_attrib[MGL_ATTRIB_TEXCOORD0], 16))
        mgl_glTexCoord4f(keep[2][0], keep[2][1], keep[2][2], keep[2][3]);
}

void mgl_glEvalCoord1f(GLfloat u) { CTX; MGL_LISTED(ctx, mgl_glEvalCoord1f(u)); coord(ctx, 1, u, 0); }
void mgl_glEvalCoord1d(GLdouble u) { mgl_glEvalCoord1f((GLfloat)u); }
void mgl_glEvalCoord1fv(const GLfloat *u) { mgl_glEvalCoord1f(u[0]); }
void mgl_glEvalCoord1dv(const GLdouble *u) { mgl_glEvalCoord1f((GLfloat)u[0]); }
void mgl_glEvalCoord2f(GLfloat u, GLfloat v) { CTX; MGL_LISTED(ctx, mgl_glEvalCoord2f(u, v)); coord(ctx, 2, u, v); }
void mgl_glEvalCoord2d(GLdouble u, GLdouble v) { mgl_glEvalCoord2f((GLfloat)u, (GLfloat)v); }
void mgl_glEvalCoord2fv(const GLfloat *u) { mgl_glEvalCoord2f(u[0], u[1]); }
void mgl_glEvalCoord2dv(const GLdouble *u) { mgl_glEvalCoord2f((GLfloat)u[0], (GLfloat)u[1]); }

static void grid(struct mgl_ctx *ctx, struct mgl_grid *g, GLint n, float from, float to)
{
    if (n < 1) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return;
    }
    g->segments = n;
    g->from = from;
    g->to = to;
}

void mgl_glMapGrid1f(GLint n, GLfloat u1, GLfloat u2) { CTX; MGL_LISTS(mgl_glMapGrid1f(n, u1, u2)); grid(ctx, &ctx->ffp->s.grids[0], n, u1, u2); }
void mgl_glMapGrid1d(GLint n, GLdouble u1, GLdouble u2) { mgl_glMapGrid1f(n, (GLfloat)u1, (GLfloat)u2); }

void mgl_glMapGrid2f(GLint un, GLfloat u1, GLfloat u2, GLint vn, GLfloat v1, GLfloat v2)
{
    CTX;
    MGL_LISTS(mgl_glMapGrid2f(un, u1, u2, vn, v1, v2));
    if (un < 1 || vn < 1) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return;
    }
    grid(ctx, &ctx->ffp->s.grids[1], un, u1, u2);
    grid(ctx, &ctx->ffp->s.grids[2], vn, v1, v2);
}

void mgl_glMapGrid2d(GLint un, GLdouble u1, GLdouble u2, GLint vn, GLdouble v1, GLdouble v2)
{
    mgl_glMapGrid2f(un, (GLfloat)u1, (GLfloat)u2, vn, (GLfloat)v1, (GLfloat)v2);
}

static float step(const struct mgl_grid *g, int k)
{
    int n = g->segments;
    float to = g->to;
    return k == n ? to : g->from + (float)k * (to - g->from) / (float)n;
}

void mgl_glEvalPoint1(GLint i) { CTX; MGL_LISTED(ctx, mgl_glEvalPoint1(i)); coord(ctx, 1, step(&ctx->ffp->s.grids[0], i), 0); }
void mgl_glEvalPoint2(GLint i, GLint j) { CTX; MGL_LISTED(ctx, mgl_glEvalPoint2(i, j)); coord(ctx, 2, step(&ctx->ffp->s.grids[1], i), step(&ctx->ffp->s.grids[2], j)); }

void mgl_glEvalMesh1(GLenum mode, GLint i1, GLint i2)
{
    CTX;
    if (mode != GL_POINT && mode != GL_LINE) {
        mgl_error(ctx, GL_INVALID_ENUM);
        return;
    }
    MGL_LISTED(ctx, mgl_glEvalMesh1(mode, i1, i2));
    mgl_glBegin(mode == GL_POINT ? GL_POINTS : GL_LINE_STRIP);
    for (GLint i = i1; i <= i2; ++i) mgl_glEvalPoint1(i);
    mgl_glEnd();
}

void mgl_glEvalMesh2(GLenum mode, GLint i1, GLint i2, GLint j1, GLint j2)
{
    CTX;
    if (mode != GL_POINT && mode != GL_LINE && mode != GL_FILL) {
        mgl_error(ctx, GL_INVALID_ENUM);
        return;
    }
    MGL_LISTED(ctx, mgl_glEvalMesh2(mode, i1, i2, j1, j2));
    if (mode == GL_POINT) {
        mgl_glBegin(GL_POINTS);
        for (GLint j = j1; j <= j2; ++j)
            for (GLint i = i1; i <= i2; ++i) mgl_glEvalPoint2(i, j);
        mgl_glEnd();
        return;
    }
    for (GLint j = j1; j <= j2 - (mode == GL_FILL); ++j) {
        mgl_glBegin(mode == GL_FILL ? GL_QUAD_STRIP : GL_LINE_STRIP);
        for (GLint i = i1; i <= i2; ++i) {
            mgl_glEvalPoint2(i, j);
            if (mode == GL_FILL) mgl_glEvalPoint2(i, j + 1);
        }
        mgl_glEnd();
    }
    for (GLint i = i1; mode == GL_LINE && i <= i2; ++i) {
        mgl_glBegin(GL_LINE_STRIP);
        for (GLint j = j1; j <= j2; ++j) mgl_glEvalPoint2(i, j);
        mgl_glEnd();
    }
}

static int map_values(struct mgl_ctx *ctx, GLenum target, GLenum query, const float **out, float scratch[4])
{
    int dimension = target >= GL_MAP2_COLOR_4 ? 2 : 1;
    const struct mgl_map *m = map_named(ctx, dimension, target);
    if (!m) return 0;
    int n = components[m - ctx->ffp->maps[dimension - 1]];
    *out = scratch;
    switch (query) {
    case GL_COEFF: *out = m->points; return m->points ? n * m->order[0] * m->order[1] : 0;
    case GL_ORDER:
        for (int k = 0; k < dimension; ++k) scratch[k] = m->points ? (float)m->order[k] : 1;
        return dimension;
    case GL_DOMAIN:
        for (int k = 0; k < 2 * dimension; ++k) scratch[k] = m->points ? m->domain[k] : (float)(k & 1);
        return 2 * dimension;
    default: mgl_error(ctx, GL_INVALID_ENUM); return 0;
    }
}

void mgl_glGetMapfv(GLenum target, GLenum query, GLfloat *v)
{
    CTX;
    const float *from;
    float scratch[4];
    int n = map_values(ctx, target, query, &from, scratch);
    for (int k = 0; k < n; ++k) v[k] = from[k];
}

void mgl_glGetMapdv(GLenum target, GLenum query, GLdouble *v)
{
    CTX;
    const float *from;
    float scratch[4];
    int n = map_values(ctx, target, query, &from, scratch);
    for (int k = 0; k < n; ++k) v[k] = from[k];
}

void mgl_glGetMapiv(GLenum target, GLenum query, GLint *v)
{
    CTX;
    const float *from;
    float scratch[4];
    int n = map_values(ctx, target, query, &from, scratch);
    for (int k = 0; k < n; ++k) v[k] = (GLint)lroundf(from[k]);
}

void mgl_maps_release(struct mgl_ctx *ctx)
{
    for (int d = 0; d < 2; ++d)
    {
        for (int k = 0; k < 9; ++k) free(ctx->ffp->maps[d][k].points);
        for (int k = 0; k < MGL_ATTRIBS; ++k) free(ctx->ffp->attrib_maps[d][k].points);
    }
}
