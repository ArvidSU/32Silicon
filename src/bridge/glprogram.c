#include "glcontext.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_arb_program(const char *source, size_t size)
{
    return size >= 10 && (!memcmp(source, "!!ARBvp1.0", 10) || !memcmp(source, "!!ARBfp1.0", 10));
}

static const char *skip_blank(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t')) ++p;
    return p;
}

static const char *trim_end(const char *start, const char *p)
{
    while (p > start && (p[-1] == ' ' || p[-1] == '\t')) --p;
    return p;
}

struct unary {
    const char *dst;
    size_t dst_size;
    const char *src;
    size_t src_size;
};

static int parse_unary(const char *line, const char *end, const char *opcode, struct unary *out)
{
    const char *p = skip_blank(line, end);
    if (end - p < 4 || memcmp(p, opcode, 3) || (p[3] != ' ' && p[3] != '\t')) return 0;
    p = skip_blank(p + 4, end);
    const char *dst = p;
    while (p < end && *p != ',') ++p;
    const char *dst_end = trim_end(dst, p);
    if (p == end || dst_end == dst) return 0;
    p = skip_blank(p + 1, end);
    const char *src = p;
    while (p < end && *p != ';') ++p;
    const char *src_end = trim_end(src, p);
    if (p == end || src_end == src) return 0;
    out->dst = dst;
    out->dst_size = (size_t)(dst_end - dst);
    out->src = src;
    out->src_size = (size_t)(src_end - src);
    return 1;
}

struct text {
    char *data;
    size_t size;
    size_t capacity;
};

static void append(struct text *t, const char *data, size_t size)
{
    if (t->size + size + 1 > t->capacity) {
        t->capacity = (t->size + size + 1) * 2;
        t->data = realloc(t->data, t->capacity);
    }
    memcpy(t->data + t->size, data, size);
    t->size += size;
    t->data[t->size] = '\0';
}

static void appendf(struct text *t, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void appendf(struct text *t, const char *format, ...)
{
    char buffer[1024];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (n > 0) append(t, buffer, (size_t)n < sizeof(buffer) ? (size_t)n : sizeof(buffer) - 1);
}

static size_t header_size(const char *source, size_t size)
{
    const char *end = source + size;
    const char *newline = memchr(source, '\n', size);
    const char *p = newline ? newline + 1 : end;
    while (p < end) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        if (!line_end) line_end = end;
        const char *q = skip_blank(p, line_end);
        if (line_end - q < 7 || memcmp(q, "OPTION ", 7)) break;
        p = line_end < end ? line_end + 1 : end;
    }
    return (size_t)(p - source);
}

char *s32_arb_guard_math(const char *source, size_t size, size_t *out_size)
{
    if (!source || !is_arb_program(source, size)) return NULL;
    const char *end = source + size;
    struct unary u;
    int found = 0;
    for (const char *p = source; p < end && !found;) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        if (!line_end) line_end = end;
        found = parse_unary(p, line_end, "RSQ", &u) || parse_unary(p, line_end, "RCP", &u);
        p = line_end < end ? line_end + 1 : end;
    }
    if (!found) return NULL;
    struct text t = {0};
    size_t head = header_size(source, size);
    append(&t, source, head);
    static const char declarations[] = "PARAM s32_math_guard = { 1e-20, -2, 1, 0 };\nTEMP s32_math_scratch;\n";
    append(&t, declarations, sizeof(declarations) - 1);
    for (const char *p = source + head; p < end;) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        if (!line_end) line_end = end;
        const char *next = line_end < end ? line_end + 1 : end;
        if (parse_unary(p, line_end, "RSQ", &u)) {
            appendf(&t,
                    "ABS s32_math_scratch.x, %.*s;\n"
                    "MAX s32_math_scratch.x, s32_math_scratch.x, s32_math_guard.x;\n"
                    "RSQ %.*s, s32_math_scratch.x;\n",
                    (int)u.src_size, u.src, (int)u.dst_size, u.dst);
        } else if (parse_unary(p, line_end, "RCP", &u)) {
            appendf(&t,
                    "MOV s32_math_scratch.x, %.*s;\n"
                    "SLT s32_math_scratch.y, s32_math_scratch.x, s32_math_guard.w;\n"
                    "ABS s32_math_scratch.x, s32_math_scratch.x;\n"
                    "MAX s32_math_scratch.x, s32_math_scratch.x, s32_math_guard.x;\n"
                    "RCP s32_math_scratch.x, s32_math_scratch.x;\n"
                    "MAD s32_math_scratch.y, s32_math_scratch.y, s32_math_guard.y, s32_math_guard.z;\n"
                    "MUL %.*s, s32_math_scratch.x, s32_math_scratch.y;\n",
                    (int)u.src_size, u.src, (int)u.dst_size, u.dst);
        } else {
            append(&t, p, (size_t)(next - p));
        }
        p = next;
    }
    *out_size = t.size;
    return t.data;
}

char *s32_arb_plain_shadow_targets(const char *source, size_t size, size_t *out_size)
{
    if (!source || size < 10 || memcmp(source, "!!ARBfp1.0", 10)) return NULL;
    char *out = malloc(size + 1);
    size_t used = 0;
    int rewrites = 0;
    for (size_t k = 0; k < size;) {
        if (size - k > 8 && !memcmp(source + k, "SHADOW", 6) &&
            (!memcmp(source + k + 6, "1D", 2) || !memcmp(source + k + 6, "2D", 2) ||
             (size - k >= 10 && !memcmp(source + k + 6, "RECT", 4)))) {
            size_t back = used;
            while (back > 0 && (out[back - 1] == ' ' || out[back - 1] == '\t')) --back;
            if (back > 0 && out[back - 1] == ',') {
                k += 6;
                ++rewrites;
                continue;
            }
        }
        out[used++] = source[k++];
    }
    out[used] = '\0';
    if (!rewrites) {
        free(out);
        return NULL;
    }
    *out_size = used;
    return out;
}
