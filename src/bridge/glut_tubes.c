#include "glut_draw.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"

/* tubing and extrusions */

enum { JOIN_RAW = 1, JOIN_ANGLE, JOIN_CUT, JOIN_ROUND, JOIN_MASK = 0xf, JOIN_CAP = 0x10,
       NORMAL_FACET = 0x100, NORMAL_EDGE = 0x200, NORMAL_PATH_EDGE = 0x400, CLOSED = 0x1000 };

struct contour { int count; double (*at)[2], (*normals)[2]; int closed; };
struct point { double raw[2], normal2[2], at[3], normal[3], offset[3]; };
typedef double affine[2][3];

static int join_style = JOIN_ANGLE | JOIN_CAP | NORMAL_FACET, slices = 20;
static uint32_t texture_mode;

static double dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void add_scaled(double *v, const double *by, double scale) { for (int k = 0; k < 3; ++k) v[k] += by[k] * scale; }
static void cross(const double *a, const double *b, double *out)
{
    for (int k = 0; k < 3; ++k) out[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
}
static double normalize(double *v)
{
    double length = sqrt(dot(v, v));
    if (length > 0)
        for (int k = 0; k < 3; ++k) v[k] /= length;
    return length;
}

struct frame { double along[3], x[3], y[3]; };

static void set_y(struct frame *f, const double *y)
{
    memcpy(f->y, y, sizeof(f->y));
    add_scaled(f->y, f->along, -dot(f->y, f->along));
    if (normalize(f->y) < 1e-6) {
        const double *other = fabs(f->along[1]) < 0.9 ? (double[]){0, 1, 0} : (double[]){1, 0, 0};
        memcpy(f->y, other, sizeof(f->y));
        add_scaled(f->y, f->along, -dot(f->y, f->along));
        normalize(f->y);
    }
    cross(f->along, f->y, f->x);
}

static void texture_point(const struct point *p, double z, double length)
{
    if (!(texture_mode & 0x10000)) return;
    uint32_t mode = texture_mode & 0xff;
    if (mode < 1 || mode > 12) return;
    int model = mode > 6, kind = (int)(mode - 1) % 6;
    double u = kind & 1 ? p->normal2[0] : p->raw[0], v = kind & 1 ? p->normal2[1] : p->raw[1];
    if (!model && !(kind & 1)) u = p->offset[0], v = p->offset[1];
    if (kind < 2) {
        gg_texcoord(u, length);
        return;
    }
    double s = 0.5 + 0.5 * atan2(u, v) / M_PI;
    if (kind < 4) {
        gg_texcoord(s, length);
        return;
    }
    double r = sqrt(u * u + v * v + z * z);
    gg_texcoord(s, kind & 1 || r <= 0 ? 0.5 : 1 - acos(z / r) / M_PI);
}

static void put(const struct point *p, const double *normal, const double *middle, double z, double length)
{
    texture_point(p, z, length);
    if (normal) gg_normal(normal);
    double at[3] = {p->at[0] + middle[0], p->at[1] + middle[1], p->at[2] + middle[2]};
    gg_vertex(at);
}

static void color(const float (*colors)[3], int index)
{
    if (colors) GUEST_GL(glColor3f, glut_word(colors[index][0]), glut_word(colors[index][1]), glut_word(colors[index][2]));
}

/* the contour as it stands across a path in one frame */
static void place(const struct contour *shape, const affine transform, const struct frame *f, struct point *out)
{
    for (int k = 0; k < shape->count; ++k) {
        struct point *p = &out[k];
        double u = shape->at[k][0], v = shape->at[k][1];
        memcpy(p->raw, shape->at[k], sizeof(p->raw));
        if (transform) {
            double w = transform[0][0] * u + transform[0][1] * v + transform[0][2];
            v = transform[1][0] * u + transform[1][1] * v + transform[1][2];
            u = w;
        }
        p->offset[0] = u, p->offset[1] = v, p->offset[2] = 0;
        for (int a = 0; a < 3; ++a) p->at[a] = f->x[a] * u + f->y[a] * v;
        memset(p->normal, 0, sizeof(p->normal));
        if (!shape->normals) continue;
        u = shape->normals[k][0], v = shape->normals[k][1];
        memcpy(p->normal2, shape->normals[k], sizeof(p->normal2));
        if (transform) {
            double w = transform[1][1] * u - transform[1][0] * v;
            v = transform[0][0] * v - transform[0][1] * u;
            double sign = transform[0][0] * transform[1][1] - transform[0][1] * transform[1][0] < 0 ? -1 : 1;
            u = w * sign, v *= sign;
        }
        for (int a = 0; a < 3; ++a) p->normal[a] = f->x[a] * u + f->y[a] * v;
        normalize(p->normal);
    }
}

static void between(const struct point *a, const struct point *b, double t, struct point *out)
{
    const double *from = (const double *)a, *to = (const double *)b;
    for (size_t k = 0; k < sizeof(*a) / sizeof(double); ++k) ((double *)out)[k] = from[k] + (to[k] - from[k]) * t;
    normalize(out->normal);
}

/* slides a point along its edge to the plane where two pieces of the path meet */
static void meet(struct point *p, const double *along, const double *other, int front, int style, double room)
{
    if (style == JOIN_RAW) return;
    const double *before = front ? other : along, *after = front ? along : other;
    double middle[3], away[3];
    for (int k = 0; k < 3; ++k) middle[k] = before[k] + after[k], away[k] = before[k] - after[k];
    double slant = dot(along, middle);
    double slide = fabs(slant) > 1e-9 ? -dot(p->at, middle) / slant : 0;
    if (style != JOIN_ANGLE && (front ? slide < 0 : slide > 0)) {
        slant = dot(along, away);
        slide = style == JOIN_CUT && fabs(slant) > 1e-9 ? fmax(-room, fmin(room, -dot(p->at, away) / slant)) : 0;
    }
    add_scaled(p->at, along, slide);
}

/* fills a flat outline that may be hollowed out */
static void fill(const struct point *points, int count, const double *normal, const double *middle)
{
    if (count < 3) return;
    int *left = malloc(sizeof(int) * (size_t)count), remaining = 0;
    for (int k = 0; k < count; ++k) {
        double step[3];
        for (int a = 0; a < 3; ++a) step[a] = points[k].at[a] - points[remaining ? left[remaining - 1] : count - 1].at[a];
        if (dot(step, step) > 1e-20) left[remaining++] = k;
    }
    double area[3] = {0, 0, 0}, part[3];
    for (int k = 0; k < remaining; ++k) {
        cross(points[left[k]].at, points[left[(k + 1) % remaining]].at, part);
        add_scaled(area, part, 1);
    }
    double facing = dot(area, normal) < 0 ? -1 : 1;
    normalize(area);
    gg_begin(GL_TRIANGLES);
    gg_normal(normal);
    for (int guard = remaining * remaining, k = 0; remaining >= 3 && guard > 0; --guard, k = (k + 1) % remaining) {
        const double *a = points[left[(k + remaining - 1) % remaining]].at, *b = points[left[k]].at, *c = points[left[(k + 1) % remaining]].at;
        double ab[3], bc[3], ca[3], n[3];
        for (int i = 0; i < 3; ++i) ab[i] = b[i] - a[i], bc[i] = c[i] - b[i], ca[i] = a[i] - c[i];
        cross(ab, bc, n);
        int ear = dot(n, area) >= 0;
        for (int i = 0; i < remaining && ear; ++i) {
            const double *p = points[left[i]].at, *corner[3] = {a, b, c}, *side[3] = {ab, bc, ca};
            int inside = p != a && p != b && p != c;
            for (int s = 0; s < 3 && inside; ++s) {
                double to[3], turn[3];
                for (int i2 = 0; i2 < 3; ++i2) to[i2] = p[i2] - corner[s][i2];
                cross(side[s], to, turn);
                inside = dot(turn, area) > 1e-12;
            }
            if (inside) ear = 0;
        }
        if (!ear) continue;
        const double *order[3] = {a, facing > 0 ? b : c, facing > 0 ? c : b};
        for (int i = 0; i < 3; ++i) gg_vertex((double[]){order[i][0] + middle[0], order[i][1] + middle[1], order[i][2] + middle[2]});
        memmove(left + k, left + k + 1, sizeof(int) * (size_t)(--remaining - k));
        guard = remaining * remaining;
        if (k >= remaining) k = 0;
    }
    gg_end();
    free(left);
}

/* the points of a contour with one more wherever an edge passes from the inside of a bend to the outside */
static int split_edges(const struct contour *shape, struct point *front, struct point *back, const double *front_away, const double *back_away,
                       struct point *out_front, struct point *out_back)
{
    int count = 0, edges = shape->closed ? shape->count : shape->count - 1;
    for (int k = 0; k < shape->count; ++k) {
        out_front[count] = front[k];
        out_back[count++] = back[k];
        if (k >= edges) continue;
        int next = (k + 1) % shape->count;
        double cuts[2];
        int n = 0;
        for (int side = 0; side < 2; ++side) {
            const double *away = side ? back_away : front_away;
            const struct point *p = side ? back : front;
            double a = away ? dot(p[k].at, away) : 0, b = away ? dot(p[next].at, away) : 0;
            if (a * b < -1e-18) cuts[n++] = a / (a - b);
        }
        if (n == 2 && cuts[0] > cuts[1]) cuts[0] += cuts[1], cuts[1] = cuts[0] - cuts[1], cuts[0] -= cuts[1];
        if (n == 2 && cuts[1] - cuts[0] < 1e-9) n = 1;
        for (int i = 0; i < n; ++i, ++count) {
            between(&front[k], &front[next], cuts[i], &out_front[count]);
            between(&back[k], &back[next], cuts[i], &out_back[count]);
            if ((join_style & 0xf00) == NORMAL_FACET) {
                memcpy(out_front[count].normal, front[k].normal, sizeof(front[k].normal));
                memcpy(out_back[count].normal, back[k].normal, sizeof(back[k].normal));
            }
        }
    }
    return count;
}

static void lean(const struct point *front, const struct point *back, const double *length_vector, double *normal)
{
    double edge[3];
    for (int k = 0; k < 3; ++k) edge[k] = back->at[k] + length_vector[k] - front->at[k];
    if (normalize(edge) <= 0) return;
    add_scaled(normal, edge, -dot(normal, edge));
    normalize(normal);
}

static void side_walls(const struct contour *shape, const struct point *front, const struct point *back, int count, const double *from,
                       const double *to, const double (*planes)[3], const float (*colors)[3], int color_front, int color_back, double length)
{
    int edges = shape->closed ? count : count - 1, facets = (join_style & 0xf00) == NORMAL_FACET;
    double path[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]}, distance = sqrt(dot(path, path));
    for (int k = 0; k <= edges; ++k) {
        if (!k || facets) gg_begin(facets ? GL_TRIANGLE_STRIP : GL_QUAD_STRIP);
        for (int step = 0; step < (facets ? 2 : 1) && k + step <= edges && (!facets || k < edges); ++step) {
            int at = (k + step) % count, of = facets ? k % count : at;
            double n[2][3];
            memcpy(n[0], front[of].normal, sizeof(n[0]));
            memcpy(n[1], back[of].normal, sizeof(n[1]));
            lean(&front[at], &back[at], path, n[0]);
            lean(&front[at], &back[at], path, n[1]);
            if ((join_style & 0xf00) == NORMAL_PATH_EDGE && planes)
                for (int side = 0; side < 2; ++side) {
                    add_scaled(n[side], planes[side], -dot(n[side], planes[side]));
                    normalize(n[side]);
                }
            color(colors, color_front);
            put(&front[at], shape->normals ? n[0] : NULL, from, 0, length);
            color(colors, color_back);
            put(&back[at], shape->normals ? n[1] : NULL, to, -distance, length + distance);
        }
        if (facets || k == edges) gg_end();
    }
}

static void turn(struct point *p, const double *axis, double angle)
{
    double *vectors[2] = {p->at, p->normal};
    for (int k = 0; k < 2; ++k) {
        double *v = vectors[k], side[3], along = dot(v, axis);
        cross(axis, v, side);
        for (int a = 0; a < 3; ++a) v[a] = v[a] * cos(angle) + side[a] * sin(angle) + axis[a] * along * (1 - cos(angle));
    }
}

/* what closes the outside of a bend that is cut or rounded */
static void close_bend(const struct contour *shape, const struct point *last, int count, const double *before, const double *after,
                       const double *middle, const float (*colors)[3], int index)
{
    int style = join_style & JOIN_MASK;
    double away[3], axis[3];
    for (int k = 0; k < 3; ++k) away[k] = before[k] - after[k];
    cross(before, after, axis);
    if (normalize(away) < 1e-6 || normalize(axis) < 1e-6) return;
    color(colors, index);
    struct point *outer = malloc(sizeof(*outer) * (size_t)count);
    if (style == JOIN_CUT) {
        int n = 0;
        for (int k = 0; k < count; ++k)
            if (fabs(dot(last[k].at, away)) < 1e-9) outer[n++] = last[k];
        if (join_style & JOIN_CAP) fill(outer, n, away, middle);
    } else {
        double angle = acos(fmax(-1, fmin(1, dot(before, after))));
        int steps = (int)fmax(1, round(slices * angle / M_PI)), edges = shape->closed ? count : count - 1;
        struct point *next = malloc(sizeof(*next) * (size_t)count);
        memcpy(outer, last, sizeof(*outer) * (size_t)count);
        for (int step = 0; step < steps; ++step) {
            memcpy(next, outer, sizeof(*next) * (size_t)count);
            for (int k = 0; k < count; ++k) turn(&next[k], axis, angle / steps);
            gg_begin(GL_QUADS);
            for (int k = 0; k < edges; ++k) {
                int to = (k + 1) % count, of = (join_style & 0xf00) == NORMAL_FACET ? k : to;
                if (dot(last[k].at, away) < -1e-9 || dot(last[to].at, away) < -1e-9) continue;
                put(&outer[k], shape->normals ? outer[k].normal : NULL, middle, 0, 0);
                put(&next[k], shape->normals ? next[k].normal : NULL, middle, 0, 0);
                put(&next[to], shape->normals ? next[of].normal : NULL, middle, 0, 0);
                put(&outer[to], shape->normals ? outer[of].normal : NULL, middle, 0, 0);
            }
            gg_end();
            struct point *swap = outer;
            outer = next, next = swap;
        }
        free(next);
    }
    free(outer);
}

static void extrude(const struct contour *shape, const double *up, int count, const double (*path)[3], const float (*colors)[3], const affine *transforms)
{
    if (count < 4 || shape->count < 2) return;
    int *index = malloc(sizeof(int) * (size_t)count), points = 0;
    for (int k = 0; k < count; ++k) {
        double step[3];
        for (int a = 0; a < 3 && points; ++a) step[a] = path[k][a] - path[index[points - 1]][a];
        if (!points || dot(step, step) > 1e-20) index[points++] = k;
    }
    struct frame *frames = calloc((size_t)count, sizeof(*frames));
    for (int k = 0; k + 1 < points; ++k) {
        for (int a = 0; a < 3; ++a) frames[k].along[a] = path[index[k + 1]][a] - path[index[k]][a];
        normalize(frames[k].along);
        double y[3] = {0, 1, 0}, middle[3];
        if (k) {
            memcpy(y, frames[k - 1].y, sizeof(y));
            for (int a = 0; a < 3; ++a) middle[a] = frames[k - 1].along[a] + frames[k].along[a];
            if (normalize(middle) > 1e-6) add_scaled(y, middle, -2 * dot(y, middle));
        } else if (up) memcpy(y, up, sizeof(y));
        set_y(&frames[k], y);
    }
    size_t room = (size_t)shape->count * 3 + 1;
    struct point *front = malloc(sizeof(*front) * room), *back = malloc(sizeof(*back) * room);
    struct point *split_front = malloc(sizeof(*front) * room), *split_back = malloc(sizeof(*back) * room);
    int style = join_style & JOIN_MASK;
    double length = 0;
    for (int k = 1; k + 2 < points; ++k) {
        const struct frame *f = &frames[k];
        const double *from = path[index[k]], *to = path[index[k + 1]];
        double planes[2][3], away[2][3], bend[2];
        for (int side = 0; side < 2; ++side) {
            for (int a = 0; a < 3; ++a) {
                planes[side][a] = frames[k + side - 1].along[a] + frames[k + side].along[a];
                away[side][a] = frames[k + side - 1].along[a] - frames[k + side].along[a];
            }
            normalize(planes[side]);
            bend[side] = normalize(away[side]);
        }
        place(shape, transforms ? transforms[index[k]] : NULL, f, front);
        place(shape, transforms ? transforms[index[k + 1]] : NULL, f, back);
        int split = style == JOIN_CUT || style == JOIN_ROUND;
        int n = split_edges(shape, front, back, split && bend[0] > 1e-6 ? away[0] : NULL, split && bend[1] > 1e-6 ? away[1] : NULL, split_front, split_back);
        double step[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]}, room_on_path = sqrt(dot(step, step));
        for (int p = 0; p < n; ++p) {
            meet(&split_front[p], f->along, frames[k - 1].along, 1, style, room_on_path);
            meet(&split_back[p], f->along, frames[k + 1].along, 0, style, room_on_path);
        }
        side_walls(shape, split_front, split_back, n, from, to, planes, colors, index[k], index[k + 1], length);
        int ends = join_style & JOIN_CAP && shape->closed;
        if (ends && (k == 1 || style == JOIN_RAW)) {
            double n1[3] = {-f->along[0], -f->along[1], -f->along[2]};
            if (style == JOIN_ANGLE)
                for (int a = 0; a < 3; ++a) n1[a] = -planes[0][a];
            color(colors, index[k]);
            fill(split_front, n, n1, from);
        }
        if (ends && (k + 3 == points || style == JOIN_RAW)) {
            color(colors, index[k + 1]);
            fill(split_back, n, style == JOIN_ANGLE ? planes[1] : f->along, to);
        }
        if (split && bend[1] > 1e-6 && k + 3 < points) close_bend(shape, split_back, n, f->along, frames[k + 1].along, to, colors, index[k + 1]);
        length += room_on_path;
    }
    free(front);
    free(back);
    free(split_front);
    free(split_back);
    free(frames);
    free(index);
}

/* everything a call brings, copied out of the program's memory */
struct arguments { struct contour shape; double up[3]; int has_up; };

static double *copy_doubles(uint32_t from, size_t count)
{
    if (!from || !count) return NULL;
    double *out = malloc(count * 8);
    memcpy(out, g2h(from), count * 8);
    return out;
}

static struct arguments shape_arguments(const uint32_t *words)
{
    int count = (int32_t)words[0] > 0 && words[0] < 1 << 20 ? (int)words[0] : 0;
    struct arguments a = {.shape = {count, (double(*)[2])copy_doubles(words[1], 2 * (size_t)count),
                                    (double(*)[2])copy_doubles(words[2], 2 * (size_t)count), !!(join_style & CLOSED)}};
    a.has_up = words[3] != 0;
    if (a.has_up) memcpy(a.up, g2h(words[3]), 24);
    if (!a.shape.at) a.shape.count = 0;
    return a;
}

static void free_arguments(struct arguments *a)
{
    free(a->shape.at);
    free(a->shape.normals);
}

static struct contour circle(double radius)
{
    struct contour shape = {slices, malloc(sizeof(double) * 2 * (size_t)slices), malloc(sizeof(double) * 2 * (size_t)slices), 1};
    for (int k = 0; k < slices; ++k) {
        double angle = 2 * M_PI * k / slices;
        shape.normals[k][0] = cos(angle), shape.normals[k][1] = sin(angle);
        shape.at[k][0] = radius * cos(angle), shape.at[k][1] = radius * sin(angle);
    }
    return shape;
}

static void extrude_guest(const struct contour *shape, const double *up, uint32_t count, uint32_t path, uint32_t colors, const affine *transforms)
{
    if ((int32_t)count < 4 || !path) return;
    double *points = copy_doubles(path, 3 * (size_t)count);
    float *shades = NULL;
    if (colors) {
        shades = malloc(12 * (size_t)count);
        memcpy(shades, g2h(colors), 12 * (size_t)count);
    }
    extrude(shape, up, (int)count, (const double(*)[3])points, (const float(*)[3])shades, transforms);
    free(points);
    free(shades);
}

BRIDGE(b_gleGetJoinStyle) { R32(c, join_style); }
BRIDGE(b_gleSetJoinStyle) { join_style = (int)A(c, 0); }
BRIDGE(b_gleGetNumSlices) { R32(c, slices); }
BRIDGE(b_gleSetNumSlices) { slices = (int32_t)A(c, 0) < 3 ? 3 : (int32_t)A(c, 0) > 4096 ? 4096 : (int)A(c, 0); }
BRIDGE(b_gleTextureMode) { texture_mode = A(c, 0); }

BRIDGE(b_glePolyCylinder)
{
    struct contour shape = circle(AD(c, 3));
    extrude_guest(&shape, NULL, A(c, 0), A(c, 1), A(c, 2), NULL);
    free(shape.at);
    free(shape.normals);
}

BRIDGE(b_glePolyCone)
{
    int32_t count = (int32_t)A(c, 0);
    if (count < 4 || !A(c, 3)) return;
    struct contour shape = circle(1);
    affine *sizes = calloc((size_t)count, sizeof(*sizes));
    for (int k = 0; k < count; ++k) memcpy(&sizes[k][0][0], gp(A(c, 3) + 8 * (uint32_t)k), 8), sizes[k][1][1] = sizes[k][0][0];
    extrude_guest(&shape, NULL, A(c, 0), A(c, 1), A(c, 2), (const affine *)sizes);
    free(sizes);
    free(shape.at);
    free(shape.normals);
}

BRIDGE(b_gleExtrusion)
{
    struct arguments a = shape_arguments(c->args);
    extrude_guest(&a.shape, a.has_up ? a.up : NULL, A(c, 4), A(c, 5), A(c, 6), NULL);
    free_arguments(&a);
}

static void rotation(double degrees, affine out)
{
    double angle = degrees * M_PI / 180;
    memcpy(out, (affine){{cos(angle), -sin(angle), 0}, {sin(angle), cos(angle), 0}}, sizeof(affine));
}

BRIDGE(b_gleTwistExtrusion)
{
    int32_t count = (int32_t)A(c, 4);
    if (count < 4 || !A(c, 7)) return;
    struct arguments a = shape_arguments(c->args);
    affine *turns = calloc((size_t)count, sizeof(*turns));
    const double *degrees = g2h(A(c, 7));
    for (int k = 0; k < count; ++k) rotation(degrees[k], turns[k]);
    extrude_guest(&a.shape, a.has_up ? a.up : NULL, A(c, 4), A(c, 5), A(c, 6), (const affine *)turns);
    free(turns);
    free_arguments(&a);
}

BRIDGE(b_gleSuperExtrusion)
{
    int32_t count = (int32_t)A(c, 4);
    if (count < 4) return;
    struct arguments a = shape_arguments(c->args);
    double *transforms = copy_doubles(A(c, 7), 6 * (size_t)count);
    extrude_guest(&a.shape, a.has_up ? a.up : NULL, A(c, 4), A(c, 5), A(c, 6), (const affine *)transforms);
    free(transforms);
    free_arguments(&a);
}

BRIDGE(b_gleScrew)
{
    double from = AD(c, 4), to = AD(c, 6), degrees = AD(c, 8);
    struct arguments a = shape_arguments(c->args);
    int count = (int)fmin(fabs(degrees / 18) + 4, 100000);
    double (*path)[3] = calloc((size_t)count, sizeof(*path));
    affine *turns = calloc((size_t)count, sizeof(*turns));
    for (int k = 0; k < count; ++k) {
        double part = (double)(k - 1) / (count - 3);
        path[k][2] = from + (to - from) * part;
        rotation(degrees * part, turns[k]);
    }
    extrude(&a.shape, a.has_up ? a.up : NULL, count, (const double(*)[3])path, NULL, (const affine *)turns);
    free(path);
    free(turns);
    free_arguments(&a);
}

/* grows a transform as its rate of change says: out = e^(rate * turns) * start */
static void grow(const affine start, const affine rate, double turns, affine out)
{
    double term[2][2] = {{1, 0}, {0, 1}}, sum[2][2] = {{1, 0}, {0, 1}};
    for (int n = 1; n < 40 && rate; ++n) {
        double next[2][2];
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j) next[i][j] = (term[i][0] * rate[0][j] + term[i][1] * rate[1][j]) * turns / n;
        memcpy(term, next, sizeof(term));
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j) sum[i][j] += next[i][j];
    }
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j) out[i][j] = sum[i][0] * start[0][j] + sum[i][1] * start[1][j];
        out[i][2] = start[i][2] + (rate ? rate[i][2] * turns : 0);
    }
}

/* words: radius and its change in a revolution, height and its change, a transform and its change, where to start and how far to go */
static void sweep(const struct contour *shape, const double *up, const uint32_t *words, int lathe)
{
    double v[4], angles[2];
    memcpy(v, words, sizeof(v));
    memcpy(angles, words + 10, sizeof(angles));
    affine start = {{1, 0, 0}, {0, 1, 0}}, rate;
    if (words[8]) memcpy(start, g2h(words[8]), sizeof(start));
    if (words[8] && words[9]) memcpy(rate, g2h(words[9]), sizeof(rate));
    int changes = words[8] && words[9], count = (int)fmin(slices / 360.0 * fabs(angles[1]) + 4, 1000000);
    double (*path)[3] = calloc((size_t)count, sizeof(*path));
    affine *transforms = calloc((size_t)count, sizeof(*transforms));
    double flat[3] = {1, 0, 0};
    if (lathe && up) {
        flat[0] = up[0], flat[2] = up[2];
        if (normalize(flat) <= 0) flat[0] = 1;
    }
    for (int k = 0; k < count; ++k) {
        double degrees = angles[0] + angles[1] * (k - 1) / (count - 3), turns = (degrees - angles[0]) / 360, angle = degrees * M_PI / 180;
        double radius = v[0] + (lathe ? 0 : v[1] * turns);
        path[k][0] = radius * cos(angle), path[k][1] = radius * sin(angle);
        path[k][2] = v[2] + (lathe ? 0 : v[3] * turns);
        grow(start, changes ? (const double(*)[3])rate : NULL, turns, transforms[k]);
        if (lathe) {
            double out = v[1] * turns, rise = v[3] * turns, turned = angles[1] < 0 ? -1 : 1;
            transforms[k][0][2] += (flat[2] * out - flat[0] * rise) * turned;
            transforms[k][1][2] += flat[0] * out + flat[2] * rise;
        }
    }
    int saved = join_style;
    join_style = (join_style & ~JOIN_MASK) | JOIN_ANGLE;
    double first[3] = {flat[0] * cos(angles[0] * M_PI / 180), flat[0] * sin(angles[0] * M_PI / 180), flat[2]};
    extrude(shape, lathe ? first : up, count, (const double(*)[3])path, NULL, (const affine *)transforms);
    join_style = saved;
    free(path);
    free(transforms);
}

BRIDGE(b_gleSpiral)
{
    struct arguments a = shape_arguments(c->args);
    sweep(&a.shape, a.has_up ? a.up : NULL, c->args + 4, 0);
    free_arguments(&a);
}

BRIDGE(b_gleLathe)
{
    struct arguments a = shape_arguments(c->args);
    sweep(&a.shape, a.has_up ? a.up : NULL, c->args + 4, 1);
    free_arguments(&a);
}

static void sweep_circle(struct gcall *c, int lathe)
{
    struct contour shape = circle(AD(c, 0));
    sweep(&shape, (double[]){1, 0, 0}, c->args + 2, lathe);
    free(shape.at);
    free(shape.normals);
}

BRIDGE(b_gleHelicoid) { sweep_circle(c, 0); }
BRIDGE(b_gleToroid) { sweep_circle(c, 1); }
BRIDGE(b_gleCreateGC) { R32(c, gcalloc(1, 256)); }

/* sphere maps, made of six views from the middle of an object */

enum { SMAP_CLEAR = 1, SMAP_VIEW_MIPMAPS = 2, SMAP_MIPMAPS = 4, SMAP_VIEWS = 6 };

struct sphere_map {
    uint32_t texture, view_textures[SMAP_VIEWS], view_texture;
    uint32_t flags, view_size, size;
    int32_t view_origin[2], origin[2];
    float eye[3], up[3], object[3], range[2];
    uint32_t place_lights, draw_view, context;
    int32_t steps, rings, edge;
};

static struct sphere_map *smap(struct gcall *c) { return g2h(A(c, 0)); }

BRIDGE(b_smapCreateSphereMap)
{
    uint32_t map = gcalloc(1, sizeof(struct sphere_map));
    struct sphere_map *m = g2h(map);
    *m = (struct sphere_map){.texture = 1001, .view_textures = {1002, 1003, 1004, 1005, 1006, 1007}, .view_texture = 1008, .view_size = 64, .size = 64,
                             .eye = {0, 0, -10}, .up = {0, 0.1f, 0}, .range = {0.1f, 20}, .steps = 9, .rings = 3, .edge = 2};
    if (A(c, 0)) {
        const struct sphere_map *shared = smap(c);
        m->steps = shared->steps, m->rings = shared->rings, m->edge = shared->edge;
    }
    R32(c, map);
}

BRIDGE(b_smapDestroySphereMap) { gfree(A(c, 0)); }

BRIDGE(b_smapConfigureSphereMapMesh)
{
    struct sphere_map *m = smap(c);
    m->steps = (int32_t)A(c, 1), m->rings = (int32_t)A(c, 2), m->edge = (int32_t)A(c, 3);
}

/* view 0 looks from the object back to the eye */
static void view_axes(const struct sphere_map *m, int view, double *right, double *up, double *ahead)
{
    double front[3], above[3], side[3];
    for (int k = 0; k < 3; ++k) front[k] = (double)m->eye[k] - m->object[k], above[k] = m->up[k];
    if (normalize(front) <= 0) front[2] = 1;
    cross(front, above, side);
    normalize(side);
    cross(side, front, above);
    static const int8_t axes[SMAP_VIEWS][3] = {{1, 2, 3}, {1, -3, 2}, {1, 3, -2}, {3, 2, -1}, {-3, 2, 1}, {1, -2, -3}};
    const double *base[3] = {side, above, front};
    double *out[3] = {right, up, ahead};
    for (int k = 0; k < 3; ++k)
        for (int a = 0; a < 3; ++a) out[k][a] = base[abs(axes[view][k]) - 1][a] * (axes[view][k] < 0 ? -1 : 1);
}

static void load_matrix(const double *m)
{
    uint32_t words[16];
    for (int k = 0; k < 16; ++k) words[k] = glut_word(m[k]);
    uint32_t at = gmemdup(words, sizeof(words));
    GUEST_GL(glLoadMatrixf, at);
    gfree(at);
}

static void copy_picture(uint32_t texture, const int32_t *origin, uint32_t size, int mipmaps)
{
    GUEST_GL(glBindTexture, GL_TEXTURE_2D, texture);
    if (mipmaps) GUEST_GL(glTexParameteri, GL_TEXTURE_2D, GL_GENERATE_MIPMAP, 1);
    GUEST_GL(glCopyTexImage2D, GL_TEXTURE_2D, 0, GL_RGB, (uint32_t)origin[0], (uint32_t)origin[1], size, size, 0);
}

static void make_view(const struct sphere_map *m, int view, uint32_t texture)
{
    double right[3], up[3], ahead[3], matrix[16] = {0};
    view_axes(m, view, right, up, ahead);
    GUEST_GL(glViewport, (uint32_t)m->view_origin[0], (uint32_t)m->view_origin[1], m->view_size, m->view_size);
    GUEST_GL(glClear, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    GUEST_GL(glMatrixMode, GL_PROJECTION);
    double near = m->range[0], far = m->range[1];
    matrix[0] = matrix[5] = 1, matrix[10] = -(far + near) / (far - near), matrix[11] = -1, matrix[14] = -2 * far * near / (far - near);
    load_matrix(matrix);
    GUEST_GL(glMatrixMode, GL_MODELVIEW);
    memset(matrix, 0, sizeof(matrix));
    for (int k = 0; k < 3; ++k) {
        matrix[4 * k] = right[k], matrix[4 * k + 1] = up[k], matrix[4 * k + 2] = -ahead[k];
        matrix[12] -= right[k] * m->object[k], matrix[13] -= up[k] * m->object[k], matrix[14] += ahead[k] * m->object[k];
    }
    matrix[15] = 1;
    load_matrix(matrix);
    uint32_t args[] = {(uint32_t)view, m->context};
    if (m->place_lights) cpu_call(m->place_lights, args, 2);
    if (m->draw_view) cpu_call(m->draw_view, args, 2);
    copy_picture(texture, m->view_origin, m->view_size, !!(m->flags & SMAP_VIEW_MIPMAPS));
}

static void ray_to_map(const double *ray, double *st)
{
    double length = sqrt(dot(ray, ray)), x = ray[0], y = ray[1], z = ray[2] / (length > 0 ? length : 1) + 1;
    x /= length > 0 ? length : 1, y /= length > 0 ? length : 1;
    double m = 2 * sqrt(x * x + y * y + z * z);
    st[0] = m > 0 ? x / m + 0.5 : 0.5, st[1] = m > 0 ? y / m + 0.5 : 0.5;
}

/* a point of a view, from -1 to 1 each way, as it falls on the sphere map: the map sees everything mirrored, the eye in the middle */
static void map_vertex(int view, double x, double y, double beyond)
{
    static const int8_t axes[SMAP_VIEWS][3] = {{1, 2, 3}, {1, -3, 2}, {1, 3, -2}, {3, 2, -1}, {-3, 2, 1}, {1, -2, -3}};
    double part[3] = {x, y, 1}, ray[3] = {0, 0, 0}, st[2];
    for (int k = 0; k < 3; ++k) ray[abs(axes[view][k]) - 1] += axes[view][k] < 0 ? -part[k] : part[k];
    ray[0] = -ray[0];
    ray_to_map(ray, st);
    gg_texcoord((x + 1) / 2, (y + 1) / 2);
    GUEST_GL(glVertex2f, glut_word(0.5 + (st[0] - 0.5) * beyond), glut_word(0.5 + (st[1] - 0.5) * beyond));
}

static void draw_face(const struct sphere_map *m, int view)
{
    int steps = m->steps < 2 ? 2 : m->steps;
    if (view != 5) {
        for (int j = 0; j < steps; ++j) {
            gg_begin(GL_QUAD_STRIP);
            for (int k = 0; k <= steps; ++k)
                for (int up = 1; up >= 0; --up) map_vertex(view, 2.0 * k / steps - 1, 2.0 * (j + up) / steps - 1, 1);
            gg_end();
        }
        return;
    }
    int rings = m->rings < 1 ? 1 : m->rings, edge = m->edge < 0 ? 0 : m->edge;
    for (int side = 0; side < 4; ++side)
        for (int ring = 0; ring < rings + edge; ++ring) {
            gg_begin(GL_QUAD_STRIP);
            for (int k = 0; k <= steps; ++k)
                for (int in = 0; in < 2; ++in) {
                    int at = ring + in;
                    double along = 2.0 * k / steps - 1, scale = at >= rings ? 1e-4 : 1 - (double)at / rings;
                    double x = side == 0 ? 1 : side == 1 ? -along : side == 2 ? -1 : along, y = side == 0 ? along : side == 1 ? 1 : side == 2 ? -along : -1;
                    map_vertex(view, x * scale, y * scale, at > rings ? 1 + 0.5 * (at - rings) / edge : 1);
                }
            gg_end();
        }
}

static void make_map(const struct sphere_map *m, const uint32_t *views)
{
    GUEST_GL(glPushAttrib, GL_ENABLE_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_DEPTH_BUFFER_BIT | GL_TRANSFORM_BIT | GL_POLYGON_BIT);
    static const uint16_t off[] = {GL_LIGHTING, GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_ALPHA_TEST, GL_FOG, GL_STENCIL_TEST, GL_TEXTURE_GEN_S, GL_TEXTURE_GEN_T};
    for (size_t k = 0; k < sizeof(off) / sizeof(off[0]); ++k) gg_enable(off[k], 0);
    gg_enable(GL_TEXTURE_2D, 1);
    GUEST_GL(glViewport, (uint32_t)m->origin[0], (uint32_t)m->origin[1], m->size, m->size);
    double matrix[16] = {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, -1, -1, 0, 1};
    GUEST_GL(glMatrixMode, GL_PROJECTION);
    load_matrix(matrix);
    GUEST_GL(glMatrixMode, GL_MODELVIEW);
    GUEST_GL(glLoadIdentity, 0);
    if (m->flags & SMAP_CLEAR) GUEST_GL(glClear, GL_COLOR_BUFFER_BIT);
    GUEST_GL(glTexEnvi, GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    for (int view = 0; view < SMAP_VIEWS; ++view) {
        GUEST_GL(glBindTexture, GL_TEXTURE_2D, views[view]);
        draw_face(m, view);
    }
    copy_picture(m->texture, m->origin, m->size, !!(m->flags & SMAP_MIPMAPS));
    GUEST_GL(glPopAttrib, 0);
}

BRIDGE(b_smapGenViewTex)
{
    struct sphere_map *m = smap(c);
    if (A(c, 1) < SMAP_VIEWS) make_view(m, (int)A(c, 1), m->view_textures[A(c, 1)]);
}

BRIDGE(b_smapGenViewTexs)
{
    struct sphere_map *m = smap(c);
    for (int view = 0; view < SMAP_VIEWS; ++view) make_view(m, view, m->view_textures[view]);
}

BRIDGE(b_smapGenSphereMapFromViewTexs) { make_map(smap(c), smap(c)->view_textures); }

BRIDGE(b_smapGenSphereMap)
{
    b_smapGenViewTexs(c);
    b_smapGenSphereMapFromViewTexs(c);
}

BRIDGE(b_smapGenSphereMapWithOneViewTex)
{
    struct sphere_map *m = smap(c);
    uint32_t names = gcalloc(SMAP_VIEWS, 4), views[SMAP_VIEWS];
    GUEST_GL(glGenTextures, SMAP_VIEWS, names);
    memcpy(views, g2h(names), sizeof(views));
    for (int view = 0; view < SMAP_VIEWS; ++view) {
        GUEST_GL(glBindTexture, GL_TEXTURE_2D, views[view]);
        GUEST_GL(glTexParameteri, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        make_view(m, view, views[view]);
    }
    copy_picture(m->view_texture, m->view_origin, m->view_size, !!(m->flags & SMAP_VIEW_MIPMAPS));
    make_map(m, views);
    GUEST_GL(glDeleteTextures, SMAP_VIEWS, names);
    gfree(names);
}

BRIDGE(b_smapRvecToSt)
{
    float v[3], *st = g2h(A(c, 1));
    double ray[3], at[2];
    memcpy(v, g2h(A(c, 0)), sizeof(v));
    for (int k = 0; k < 3; ++k) ray[k] = v[k];
    ray_to_map(ray, at);
    int behind = ray[0] == 0 && ray[1] == 0 && ray[2] < 0;
    st[0] = (float)at[0], st[1] = (float)at[1];
    R32(c, behind);
}

BRIDGE(b_smapStToRvec)
{
    float *st = g2h(A(c, 0)), *v = g2h(A(c, 1));
    double x = 2.0 * st[0] - 1, y = 2.0 * st[1] - 1, r = x * x + y * y, w = 2 * sqrt(fmax(0, 1 - r));
    v[0] = (float)(x * w), v[1] = (float)(y * w), v[2] = (float)(1 - 2 * fmin(r, 1)) + 0.0f;
}

#define SMAP_FIELD(setter, getter, field) \
    BRIDGE(b_##setter) { smap(c)->field = A(c, 1); } \
    BRIDGE(b_##getter) { gw32(A(c, 1), smap(c)->field); }
#define SMAP_PAIR(setter, getter, field) \
    BRIDGE(b_##setter) { memcpy(smap(c)->field, c->args + 1, 8); } \
    BRIDGE(b_##getter) { for (uint32_t k = 0; k < 2; ++k) memcpy(gp(A(c, 1 + k)), &smap(c)->field[k], 4); }
#define SMAP_VECTOR(name, field) \
    BRIDGE(b_smapSet##name) { memcpy(smap(c)->field, c->args + 1, 12); } \
    BRIDGE(b_smapSet##name##Vector) { memcpy(smap(c)->field, g2h(A(c, 1)), 12); } \
    BRIDGE(b_smapGet##name) { for (uint32_t k = 0; k < 3; ++k) memcpy(gp(A(c, 1 + k)), &smap(c)->field[k], 4); } \
    BRIDGE(b_smapGet##name##Vector) { memcpy(gp(A(c, 1)), smap(c)->field, 12); }
SMAP_FIELD(smapSetSphereMapTexObj, smapGetSphereMapTexObj, texture)
SMAP_FIELD(smapSetViewTexObj, smapGetViewTexObj, view_texture)
SMAP_FIELD(smapSetFlags, smapGetFlags, flags)
SMAP_FIELD(smapSetSphereMapTexDim, smapGetSphereMapTexDim, size)
SMAP_FIELD(smapSetViewTexDim, smapGetViewTexDim, view_size)
SMAP_FIELD(smapSetContextData, smapGetContextData, context)
SMAP_FIELD(smapSetPositionLightsFunc, smapGetPositionLightsFunc, place_lights)
SMAP_FIELD(smapSetDrawViewFunc, smapGetDrawViewFunc, draw_view)
SMAP_PAIR(smapSetViewOrigin, smapGetViewOrigin, view_origin)
SMAP_PAIR(smapSetSphereMapOrigin, smapGetSphereMapOrigin, origin)
SMAP_PAIR(smapSetNearFar, smapGetNearFar, range)
SMAP_VECTOR(Eye, eye)
SMAP_VECTOR(Up, up)
SMAP_VECTOR(Object, object)
BRIDGE(b_smapSetViewTexObjs) { memcpy(smap(c)->view_textures, g2h(A(c, 1)), 24); }
BRIDGE(b_smapGetViewTexObjs) { memcpy(gp(A(c, 1)), smap(c)->view_textures, 24); }

static const struct bridge_def defs[] = {
    BFN("_gleGetJoinStyle", b_gleGetJoinStyle),
    BFN("_gleSetJoinStyle", b_gleSetJoinStyle),
    BFN("_gleGetNumSlices", b_gleGetNumSlices),
    BFN("_gleSetNumSlices", b_gleSetNumSlices),
    BFN("_gleTextureMode", b_gleTextureMode),
    BFN("_glePolyCylinder", b_glePolyCylinder),
    BFN("_glePolyCone", b_glePolyCone),
    BFN("_gleExtrusion", b_gleExtrusion),
    BFN("_gleTwistExtrusion", b_gleTwistExtrusion),
    BFN("_gleSuperExtrusion", b_gleSuperExtrusion),
    BFN("_gleScrew", b_gleScrew),
    BFN("_gleSpiral", b_gleSpiral),
    BFN("_gleLathe", b_gleLathe),
    BFN("_gleHelicoid", b_gleHelicoid),
    BFN("_gleToroid", b_gleToroid),
    BFN("_gleCreateGC", b_gleCreateGC),
    BFN("_smapCreateSphereMap", b_smapCreateSphereMap),
    BFN("_smapDestroySphereMap", b_smapDestroySphereMap),
    BFN("_smapConfigureSphereMapMesh", b_smapConfigureSphereMapMesh),
    BFN("_smapGenViewTex", b_smapGenViewTex),
    BFN("_smapGenViewTexs", b_smapGenViewTexs),
    BFN("_smapGenSphereMapFromViewTexs", b_smapGenSphereMapFromViewTexs),
    BFN("_smapGenSphereMap", b_smapGenSphereMap),
    BFN("_smapGenSphereMapWithOneViewTex", b_smapGenSphereMapWithOneViewTex),
    BFN("_smapRvecToSt", b_smapRvecToSt),
    BFN("_smapStToRvec", b_smapStToRvec),
    BFN("_smapSetViewTexObjs", b_smapSetViewTexObjs),
    BFN("_smapGetViewTexObjs", b_smapGetViewTexObjs),
    BFN("_smapSetSphereMapTexObj", b_smapSetSphereMapTexObj),
    BFN("_smapGetSphereMapTexObj", b_smapGetSphereMapTexObj),
    BFN("_smapSetViewTexObj", b_smapSetViewTexObj),
    BFN("_smapGetViewTexObj", b_smapGetViewTexObj),
    BFN("_smapSetFlags", b_smapSetFlags),
    BFN("_smapGetFlags", b_smapGetFlags),
    BFN("_smapSetSphereMapTexDim", b_smapSetSphereMapTexDim),
    BFN("_smapGetSphereMapTexDim", b_smapGetSphereMapTexDim),
    BFN("_smapSetViewTexDim", b_smapSetViewTexDim),
    BFN("_smapGetViewTexDim", b_smapGetViewTexDim),
    BFN("_smapSetContextData", b_smapSetContextData),
    BFN("_smapGetContextData", b_smapGetContextData),
    BFN("_smapSetPositionLightsFunc", b_smapSetPositionLightsFunc),
    BFN("_smapGetPositionLightsFunc", b_smapGetPositionLightsFunc),
    BFN("_smapSetDrawViewFunc", b_smapSetDrawViewFunc),
    BFN("_smapGetDrawViewFunc", b_smapGetDrawViewFunc),
    BFN("_smapSetViewOrigin", b_smapSetViewOrigin),
    BFN("_smapGetViewOrigin", b_smapGetViewOrigin),
    BFN("_smapSetSphereMapOrigin", b_smapSetSphereMapOrigin),
    BFN("_smapGetSphereMapOrigin", b_smapGetSphereMapOrigin),
    BFN("_smapSetNearFar", b_smapSetNearFar),
    BFN("_smapGetNearFar", b_smapGetNearFar),
    BFN("_smapSetEye", b_smapSetEye),
    BFN("_smapSetEyeVector", b_smapSetEyeVector),
    BFN("_smapGetEye", b_smapGetEye),
    BFN("_smapGetEyeVector", b_smapGetEyeVector),
    BFN("_smapSetUp", b_smapSetUp),
    BFN("_smapSetUpVector", b_smapSetUpVector),
    BFN("_smapGetUp", b_smapGetUp),
    BFN("_smapGetUpVector", b_smapGetUpVector),
    BFN("_smapSetObject", b_smapSetObject),
    BFN("_smapSetObjectVector", b_smapSetObjectVector),
    BFN("_smapGetObject", b_smapGetObject),
    BFN("_smapGetObjectVector", b_smapGetObjectVector),
};

void bridge_glut_tubes_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
