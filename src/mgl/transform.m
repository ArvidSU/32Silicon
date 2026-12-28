#define GL_DO_NOT_WARN_IF_MULTI_GL_VERSION_HEADERS_INCLUDED
#include "fixed.h"

#include <OpenGL/gl.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Transform feedback: the vertex stage runs once more into a buffer (capture.m), and the primitives are put together here. */

enum { MOST_INTERLEAVED = 64, MOST_SEPARATE = 4 };

#define CTX                                                                                                            \
    struct mgl_ctx *ctx = mgl_current;                                                                                 \
    if (!ctx) return

struct part {
    int output, components, buffer;
};

struct varying {
    char *name;
    GLenum type;
    GLsizei size;
};

struct mgl_transform_link {
    int count, nparts, stride[MGL_TRANSFORM_BINDINGS];
    struct varying *varyings;
    struct part *parts;
};

static void release_names(char **names, int count)
{
    for (int k = 0; k < count; ++k) free(names[k]);
    free(names);
}

void mgl_transform_unlink(struct mgl_program *p)
{
    struct mgl_transform_link *t = p->transform;
    if (!t) return;
    for (int k = 0; k < t->count; ++k) free(t->varyings[k].name);
    free(t->varyings);
    free(t->parts);
    free(t);
    p->transform = NULL;
}

void mgl_transform_release(struct mgl_program *p)
{
    release_names(p->transform_names, p->transform_count);
    p->transform_names = NULL;
    p->transform_count = 0;
}

/* varyings */

static const struct {
    const char *word;
    GLenum type;
    int columns;
} types[] = {
    {"float", GL_FLOAT, 1}, {"vec2", GL_FLOAT_VEC2, 1}, {"vec3", GL_FLOAT_VEC3, 1}, {"vec4", GL_FLOAT_VEC4, 1},
    {"int", GL_INT, 1}, {"ivec2", GL_INT_VEC2, 1}, {"ivec3", GL_INT_VEC3, 1}, {"ivec4", GL_INT_VEC4, 1},
    {"uint", GL_UNSIGNED_INT, 1}, {"unsigned", GL_UNSIGNED_INT, 1}, {"uvec2", GL_UNSIGNED_INT_VEC2, 1}, {"uvec3", GL_UNSIGNED_INT_VEC3, 1},
    {"uvec4", GL_UNSIGNED_INT_VEC4, 1}, {"mat2", GL_FLOAT_MAT2, 2}, {"mat3", GL_FLOAT_MAT3, 3}, {"mat4", GL_FLOAT_MAT4, 4},
    {"mat2x2", GL_FLOAT_MAT2, 2}, {"mat3x3", GL_FLOAT_MAT3, 3}, {"mat4x4", GL_FLOAT_MAT4, 4}, {"mat2x3", GL_FLOAT_MAT2x3, 2},
    {"mat2x4", GL_FLOAT_MAT2x4, 2}, {"mat3x2", GL_FLOAT_MAT3x2, 3}, {"mat3x4", GL_FLOAT_MAT3x4, 3}, {"mat4x2", GL_FLOAT_MAT4x2, 4},
    {"mat4x3", GL_FLOAT_MAT4x3, 4},
};

static int letter(char c) { return isalnum((unsigned char)c) || c == '_'; }

/* The type in the declaration of a varying: the first type word of the statement that has "varying" or "out" and the name. */
static int declared(const char *source, const char *name)
{
    int found = -1, varies = 0;
    for (const char *p = source; *p;) {
        if (p[0] == '/' && (p[1] == '/' || p[1] == '*')) {
            const char *end = strstr(p + 2, p[1] == '/' ? "\n" : "*/");
            if (!end) return -1;
            p = end + (p[1] == '/' ? 0 : 2);
        } else if (letter(*p)) {
            size_t n = 0;
            while (letter(p[n])) ++n;
            if (varies && found >= 0 && n == strlen(name) && !strncmp(p, name, n)) return found;
            if ((n == 7 && !strncmp(p, "varying", n)) || (n == 3 && !strncmp(p, "out", n))) varies = 1;
            for (int k = 0; found < 0 && k < (int)(sizeof(types) / sizeof(types[0])); ++k)
                if (n == strlen(types[k].word) && !strncmp(p, types[k].word, n)) found = k;
            p += n;
        } else {
            if (strchr(";{}()#", *p)) found = -1, varies = 0;
            ++p;
        }
    }
    return -1;
}

static int plain(char kind, int components)
{
    int first = kind == 'i' ? 4 : kind == 'u' ? 8 : 0;
    return first + components - 1 + (kind == 'u' && components > 1);
}

/* gl_TexCoord is as long as the highest index in the shader needs. */
static int texture_coordinates(const char *source)
{
    int most = 1;
    for (const char *p = source; (p = strstr(p, "gl_TexCoord")); ++p) {
        const char *q = p + strlen("gl_TexCoord");
        while (isspace((unsigned char)*q)) ++q;
        if (*q++ != '[') continue;
        while (isspace((unsigned char)*q)) ++q;
        if (!isdigit((unsigned char)*q)) return 256;
        if (atoi(q) >= most) most = atoi(q) + 1;
    }
    return most;
}

static int resolve(struct mgl_transform_link *t, const struct mgl_capture *c, const char *source, const char *name, int buffer)
{
    char base[256];
    const char *bracket = strchr(name, '[');
    int element = bracket ? atoi(bracket + 1) : -1, outputs[256], n = 0;
    snprintf(base, sizeof(base), "%.*s", (int)strcspn(name, "["), name);
    int type = declared(source, base);
    if (!strncmp(base, "gl_", 3) && mgl_capture_find(c, base, -1) < 0) snprintf(base, sizeof(base), "mgl_%.*s", (int)strcspn(name, "[") - 3, name + 3);
    int at = mgl_capture_find(c, base, -1);
    if (at >= 0 && c->outputs[at].element < 0 && !strcmp(c->outputs[at].name, base)) {
        outputs[n++] = at;
    } else {
        int most = strcmp(base, "mgl_TexCoord") || element >= 0 ? 256 : texture_coordinates(source);
        while (n < most && (at = mgl_capture_find(c, base, n)) >= 0) outputs[n++] = at;
    }
    if (!n) return 0;
    if (type < 0) type = plain(c->outputs[outputs[0]].kind, c->outputs[outputs[0]].components);
    int columns = types[type].columns, first = element > 0 ? element * columns : 0, last = element < 0 ? n : first + columns;
    if (last > n) return 0;
    for (int k = first; k < last; ++k) {
        struct part part = {outputs[k], c->outputs[outputs[k]].components, buffer};
        t->parts = realloc(t->parts, sizeof(part) * (size_t)(t->nparts + 1));
        t->parts[t->nparts++] = part;
        t->stride[buffer] += part.components;
    }
    t->varyings = realloc(t->varyings, sizeof(*t->varyings) * (size_t)(t->count + 1));
    t->varyings[t->count++] = (struct varying){strdup(name), types[type].type, (last - first) / columns};
    return 1;
}

/* Returns the message for the program's log if the varyings cannot be recorded. */
char *mgl_transform_link(struct mgl_ctx *ctx, struct mgl_program *p, const char *source)
{
    if (!p->transform_count) return NULL;
    char text[400];
    const struct mgl_capture *c = mgl_program_capture(ctx, p);
    struct mgl_transform_link *t = p->transform = calloc(1, sizeof(*t));
    int separate = p->transform_mode == GL_SEPARATE_ATTRIBS;
    for (int k = 0; k < p->transform_count; ++k) {
        const char *name = p->transform_names[k];
        for (int j = 0; j < k; ++j)
            if (!strcmp(name, p->transform_names[j])) {
                snprintf(text, sizeof(text), "ERROR: '%s' is recorded twice.\n", name);
                return strdup(text);
            }
        if (!c || !resolve(t, c, source, name, separate ? k : 0)) {
            snprintf(text, sizeof(text), "ERROR: Could not find transform feedback binding for '%s.'\n", name);
            return strdup(text);
        }
        int most = separate ? MOST_SEPARATE : MOST_INTERLEAVED, used = t->stride[separate ? k : 0];
        if (used > most) {
            snprintf(text, sizeof(text), "ERROR: Exceeded max transform feedback %s components of %d, with %d.\n", separate ? "separate" : "interleaved", most, used);
            return strdup(text);
        }
    }
    return NULL;
}

int mgl_transform_program_get(struct mgl_program *p, GLenum pname, GLint *out)
{
    const struct mgl_transform_link *t = p->transform;
    size_t longest = 0;
    switch (pname) {
    case GL_TRANSFORM_FEEDBACK_VARYINGS: *out = t ? t->count : 0; return 1;
    case GL_TRANSFORM_FEEDBACK_BUFFER_MODE: *out = (GLint)(p->transform_mode ? p->transform_mode : GL_INTERLEAVED_ATTRIBS); return 1;
    case GL_TRANSFORM_FEEDBACK_VARYING_MAX_LENGTH:
        for (int k = 0; t && k < t->count; ++k)
            if (strlen(t->varyings[k].name) + 1 > longest) longest = strlen(t->varyings[k].name) + 1;
        *out = (GLint)longest;
        return 1;
    default: return 0;
    }
}

void mgl_glTransformFeedbackVaryings(GLuint program, GLsizei count, const GLchar *const *names, GLenum mode)
{
    CTX;
    struct mgl_program *p = mgl_program_named(ctx, program);
    if (mode != GL_INTERLEAVED_ATTRIBS && mode != GL_SEPARATE_ATTRIBS) {
        mgl_error(ctx, GL_INVALID_ENUM);
        return;
    }
    if (!p || count < 0 || (mode == GL_SEPARATE_ATTRIBS && count > MGL_TRANSFORM_BINDINGS)) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return;
    }
    char **copy = calloc((size_t)count + 1, sizeof(char *));
    for (GLsizei k = 0; k < count; ++k) copy[k] = strdup(names[k] ? names[k] : "");
    mgl_transform_release(p);
    p->transform_names = copy;
    p->transform_count = count;
    p->transform_mode = mode;
}

void mgl_glGetTransformFeedbackVarying(GLuint program, GLuint index, GLsizei room, GLsizei *length, GLsizei *size, GLenum *type, GLchar *name)
{
    CTX;
    struct mgl_program *p = mgl_program_named(ctx, program);
    if (!p || !p->transform || index >= (GLuint)p->transform->count) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return;
    }
    const struct varying *v = &p->transform->varyings[index];
    if (name && room > 0) snprintf(name, (size_t)room, "%s", v->name);
    if (length) *length = room > 0 ? (GLsizei)MIN(strlen(v->name), (size_t)room - 1) : 0;
    if (size) *size = v->size;
    if (type) *type = v->type;
}

void mgl_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const GLvoid *data);

/* recording */

void mgl_transform_query(struct mgl_ctx *ctx)
{
    int on = ctx->transform.mode || ctx->active_query[2];
    ctx->detour = (ctx->detour & ~(unsigned)MGL_DETOUR_TRANSFORM) | (on ? MGL_DETOUR_TRANSFORM : 0);
}

void mgl_glBeginTransformFeedback(GLenum mode)
{
    CTX;
    if (mode != GL_POINTS && mode != GL_LINES && mode != GL_TRIANGLES) {
        mgl_error(ctx, GL_INVALID_ENUM);
        return;
    }
    struct mgl_transform *t = &ctx->transform;
    struct mgl_program *p = ctx->program;
    const struct mgl_transform_link *l = p ? p->transform : NULL;
    int ok = !t->mode && l && p->linked;
    for (int k = 0; ok && k < MGL_TRANSFORM_BINDINGS; ++k)
        if (l->stride[k] && !t->bindings[k].buffer) ok = 0;
    if (!ok) {
        mgl_error(ctx, GL_INVALID_OPERATION);
        return;
    }
    memset(t->used, 0, sizeof(t->used));
    t->mode = mode == GL_POINTS ? 1 : mode == GL_LINES ? 2 : 3;
    mgl_transform_query(ctx);
}

void mgl_glEndTransformFeedback(void)
{
    CTX;
    if (!ctx->transform.mode) {
        mgl_error(ctx, GL_INVALID_OPERATION);
        return;
    }
    ctx->transform.mode = 0;
    mgl_transform_query(ctx);
}

void mgl_transform_bind(struct mgl_ctx *ctx, GLuint index, struct mgl_buffer *b, GLintptr offset, GLsizeiptr size)
{
    struct mgl_transform *t = &ctx->transform;
    if (t->mode) {
        mgl_error(ctx, GL_INVALID_OPERATION);
        return;
    }
    if (index >= MGL_TRANSFORM_BINDINGS || offset < 0 || offset % 4 || (size != -1 && (size <= 0 || size % 4))) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return;
    }
    t->bindings[index].buffer = t->buffer = b;
    t->bindings[index].offset = offset;
    t->bindings[index].size = size;
}

int mgl_transform_get(struct mgl_ctx *ctx, GLenum pname, GLuint index, int indexed, GLint *out)
{
    const struct mgl_transform *t = &ctx->transform;
    switch (pname) {
    case GL_MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS: *out = MOST_INTERLEAVED; return 1;
    case GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS: *out = MGL_TRANSFORM_BINDINGS; return 1;
    case GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_COMPONENTS: *out = MOST_SEPARATE; return 1;
    case GL_TRANSFORM_FEEDBACK_BUFFER_BINDING: case GL_TRANSFORM_FEEDBACK_BUFFER_START: case GL_TRANSFORM_FEEDBACK_BUFFER_SIZE: break;
    default: return 0;
    }
    if (!indexed) {
        *out = pname == GL_TRANSFORM_FEEDBACK_BUFFER_BINDING && t->buffer ? (GLint)t->buffer->name : 0;
        return 1;
    }
    if (index >= MGL_TRANSFORM_BINDINGS) {
        mgl_error(ctx, GL_INVALID_VALUE);
        return 1;
    }
    if (pname == GL_TRANSFORM_FEEDBACK_BUFFER_BINDING) *out = t->bindings[index].buffer ? (GLint)t->bindings[index].buffer->name : 0;
    if (pname == GL_TRANSFORM_FEEDBACK_BUFFER_START) *out = (GLint)t->bindings[index].offset;
    if (pname == GL_TRANSFORM_FEEDBACK_BUFFER_SIZE) *out = t->bindings[index].size < 0 ? 0 : (GLint)t->bindings[index].size;
    return 1;
}

/* drawing */

struct sink {
    const struct mgl_transform_link *link;
    const float *from;
    size_t vertex;
    float *to[MGL_TRANSFORM_BINDINGS];
    size_t room[MGL_TRANSFORM_BINDINGS], used[MGL_TRANSFORM_BINDINGS];
    uint64_t generated, written;
};

static void primitive(struct sink *s, int n, const uint32_t *corners)
{
    ++s->generated;
    if (!s->link) return;
    for (int b = 0; b < MGL_TRANSFORM_BINDINGS; ++b)
        if (s->used[b] + (size_t)(n * s->link->stride[b]) > s->room[b]) return;
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < s->link->nparts; ++j) {
            const struct part *p = &s->link->parts[j];
            memcpy(s->to[p->buffer] + s->used[p->buffer], s->from + (size_t)corners[k] * s->vertex + 4 * p->output, sizeof(float) * (size_t)p->components);
            s->used[p->buffer] += (size_t)p->components;
        }
    ++s->written;
}

static void assemble(struct sink *s, GLenum mode, const uint32_t *v, GLsizei n)
{
#define PUT(...) primitive(s, (int)(sizeof((uint32_t[]){__VA_ARGS__}) / 4), (uint32_t[]){__VA_ARGS__})
    switch (mode) {
    case GL_POINTS:
        for (GLsizei i = 0; i < n; ++i) PUT(v[i]);
        break;
    case GL_LINES:
        for (GLsizei i = 0; i + 1 < n; i += 2) PUT(v[i], v[i + 1]);
        break;
    case GL_LINE_STRIP: case GL_LINE_LOOP:
        for (GLsizei i = 0; i + 1 < n; ++i) PUT(v[i], v[i + 1]);
        if (mode == GL_LINE_LOOP && n > 1) PUT(v[n - 1], v[0]);
        break;
    case GL_TRIANGLES:
        for (GLsizei i = 0; i + 2 < n; i += 3) PUT(v[i], v[i + 1], v[i + 2]);
        break;
    case GL_TRIANGLE_STRIP:
        for (GLsizei i = 0; i + 2 < n; ++i) PUT(v[i + (i & 1)], v[i + !(i & 1)], v[i + 2]);
        break;
    case GL_TRIANGLE_FAN:
        for (GLsizei i = 1; i + 1 < n; ++i) PUT(v[0], v[i], v[i + 1]);
        break;
    case GL_POLYGON:
        for (GLsizei i = 1; i + 1 < n; ++i) PUT(v[i], v[i + 1], v[0]);
        break;
    case GL_QUADS:
        for (GLsizei i = 0; i + 3 < n; i += 4) {
            PUT(v[i], v[i + 1], v[i + 3]);
            PUT(v[i + 1], v[i + 2], v[i + 3]);
        }
        break;
    case GL_QUAD_STRIP:
        for (GLsizei i = 0; i + 3 < n; i += 2) {
            PUT(v[i], v[i + 1], v[i + 3]);
            PUT(v[i + 2], v[i], v[i + 3]);
        }
        break;
    default: break;
    }
#undef PUT
}

static int corners_of(GLenum mode)
{
    return mode == GL_POINTS ? 1 : mode == GL_LINES || mode == GL_LINE_STRIP || mode == GL_LINE_LOOP ? 2 : 3;
}

static void store(struct mgl_ctx *ctx, struct sink *s)
{
    struct mgl_transform *t = &ctx->transform;
    struct mgl_buffer *keep = ctx->copy_write;
    for (int b = 0; b < MGL_TRANSFORM_BINDINGS; ++b) {
        if (s->used[b]) {
            ctx->copy_write = t->bindings[b].buffer;
            mgl_glBufferSubData(GL_COPY_WRITE_BUFFER, t->bindings[b].offset + (GLintptr)t->used[b] * 4, (GLsizeiptr)s->used[b] * 4, s->to[b]);
            t->used[b] += s->used[b];
        }
        free(s->to[b]);
    }
    ctx->copy_write = keep;
}

#define RESTART UINT32_MAX

int mgl_transform_draw(struct mgl_ctx *ctx, GLenum mode, GLint first, GLsizei count, GLenum type, const void *indices, GLsizei instances)
{
    struct mgl_transform *t = &ctx->transform;
    struct sink s = {0};
    if (t->mode && t->mode != corners_of(mode)) {
        mgl_error(ctx, GL_INVALID_OPERATION);
        return 1;
    }
    uint32_t lo = UINT32_MAX, hi = 0, *v = malloc(sizeof(uint32_t) * (size_t)count);
    for (GLsizei k = 0; k < count; ++k) {
        v[k] = indices ? mgl_index_at(indices, type, k) : (uint32_t)k;
        if (indices && ctx->primitive_restart && v[k] == ctx->primitive_restart_index) {
            v[k] = RESTART;
            continue;
        }
        if (v[k] < lo) lo = v[k];
        if (v[k] > hi) hi = v[k];
    }
    if (lo > hi) {
        free(v);
        return 0;
    }
    float *made = NULL;
    GLsizei span = (GLsizei)(hi - lo + 1);
    uint32_t *picks = t->mode && indices && mgl_scattered(ctx, lo, hi, count) ? malloc(sizeof(uint32_t) * (size_t)count) : NULL;
    if (picks) span = mgl_pick_vertices(v, count, picks);
    else
        for (GLsizei k = 0; k < count; ++k)
            if (v[k] != RESTART) v[k] -= lo;
    if (t->mode) {
        int shadow = picks ? mgl_picked_arrays(ctx, first, picks, span) : mgl_client_arrays(ctx, (GLint)lo + first, (GLint)hi + first);
        free(picks);
        int clamps = ctx->clamp_vertex_color;
        ctx->clamp_vertex_color = 0;
        made = mgl_capture_vertices(ctx, ctx->program, shadow ? 0 : (GLint)lo + first, span, instances);
        ctx->clamp_vertex_color = clamps;
        if (shadow) mgl_client_arrays_done(ctx);
        s.link = made ? ctx->program->transform : NULL;
        s.vertex = made ? 4 * (size_t)ctx->program->capture->count : 0;
        for (int b = 0; s.link && b < MGL_TRANSFORM_BINDINGS; ++b) {
            if (!s.link->stride[b]) continue;
            const __auto_type to = &t->bindings[b];
            GLsizeiptr bytes = to->buffer ? to->buffer->size - to->offset : 0;
            if (to->size >= 0 && to->size < bytes) bytes = to->size;
            size_t left = bytes > 0 ? (size_t)bytes / 4 : 0, need = (size_t)count * (size_t)instances * 3 * (size_t)s.link->stride[b];
            s.room[b] = left > t->used[b] ? left - t->used[b] : 0;
            if (s.room[b] > need) s.room[b] = need;
            s.to[b] = malloc(s.room[b] * 4 + 4);
        }
    }
    for (GLsizei i = 0; i < instances; ++i) {
        s.from = made ? made + (size_t)i * (size_t)span * s.vertex : NULL;
        GLsizei start = 0;
        for (GLsizei k = 0; k <= count; ++k) {
            if (k < count && v[k] != RESTART) continue;
            assemble(&s, mode, v + start, k - start);
            start = k + 1;
        }
    }
    store(ctx, &s);
    if (ctx->active_query[2]) ctx->active_query[2]->value += s.generated;
    if (ctx->active_query[3]) ctx->active_query[3]->value += s.written;
    free(made);
    free(v);
    return 0;
}
