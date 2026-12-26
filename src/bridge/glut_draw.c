#include "glut_draw.h"

#include <CoreText/CoreText.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "bridge.h"
#include "../gmem.h"

uint32_t glut_gl(const char *name, uint32_t *id, uint32_t *words)
{
    if (!*id) *id = (bridge_lookup(name) - STUB_BASE) / STUB_SIZE;
    struct gcall c = {.args = words, .id = *id};
    bridge_dispatch(*id, &c);
    return c.eax;
}

uint32_t glut_word(double value)
{
    float single = (float)value;
    uint32_t word;
    memcpy(&word, &single, 4);
    return word;
}

static void normalize(double *v)
{
    double length = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length > 0)
        for (int k = 0; k < 3; ++k) v[k] /= length;
}

static void cross(const double *a, const double *b, double *out)
{
    for (int k = 0; k < 3; ++k) out[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
}

/* shapes */

static void lit_begin(void)
{
    GUEST_GL(glPushAttrib, GL_ENABLE_BIT);
    gg_enable(GL_NORMALIZE, 1);
}

static void lit_end(void) { GUEST_GL(glPopAttrib, 0); }

static void round_point(double radius, double z, double angle, double nr, double nz)
{
    double c = -sin(angle), s = cos(angle);
    gg_normal((double[]){c * nr, s * nr, nz});
    gg_vertex((double[]){c * radius, s * radius, z});
}

/* a surface of revolution about z: rings of a radius, a height and a normal, from the top down */
struct ring { double radius, z, nr, nz; };

static void revolve(const struct ring *rings, int count, int slices, int wire)
{
    if (wire) {
        for (int k = 0; k < count; ++k) {
            if (rings[k].radius <= 0) continue;
            gg_begin(GL_LINE_LOOP);
            for (int s = 0; s < slices; ++s) round_point(rings[k].radius, rings[k].z, 2 * M_PI * s / slices, rings[k].nr, rings[k].nz);
            gg_end();
        }
        for (int s = 0; s < slices; ++s) {
            gg_begin(GL_LINE_STRIP);
            for (int k = 0; k < count; ++k) round_point(rings[k].radius, rings[k].z, 2 * M_PI * s / slices, rings[k].nr, rings[k].nz);
            gg_end();
        }
        return;
    }
    for (int k = 0; k + 1 < count; ++k) {
        gg_begin(GL_QUAD_STRIP);
        for (int s = 0; s <= slices; ++s) {
            double angle = 2 * M_PI * (s % slices) / slices;
            round_point(rings[k].radius, rings[k].z, angle, rings[k].nr, rings[k].nz);
            round_point(rings[k + 1].radius, rings[k + 1].z, angle, rings[k + 1].nr, rings[k + 1].nz);
        }
        gg_end();
    }
}

static void sphere(double radius, int slices, int stacks, int wire)
{
    if (slices < 2 || stacks < 1 || radius < 0) return;
    struct ring *rings = calloc((size_t)stacks + 1, sizeof(*rings));
    for (int k = 0; k <= stacks; ++k) {
        double angle = M_PI * k / stacks, s = k == 0 || k == stacks ? 0 : sin(angle);
        rings[k] = (struct ring){radius * s, radius * cos(angle), s, cos(angle)};
    }
    revolve(rings, stacks + 1, slices, wire);
    free(rings);
}

static void cone(double base, double height, int slices, int stacks, int wire)
{
    if (slices < 2 || stacks < 1 || base < 0 || height < 0) return;
    struct ring *rings = calloc((size_t)stacks + 1, sizeof(*rings));
    double slope = hypot(base, height);
    for (int k = 0; k <= stacks; ++k)
        rings[k] = (struct ring){base * k / stacks, height - height * k / stacks, slope > 0 ? height / slope : 1, slope > 0 ? base / slope : 0};
    revolve(rings, stacks + 1, slices, wire);
    free(rings);
}

static void torus_point(double inner, double outer, double around, double side)
{
    double c = cos(around), s = sin(around), r = outer + inner * cos(side);
    gg_normal((double[]){c * cos(side), -s * cos(side), sin(side)});
    gg_vertex((double[]){c * r, -s * r, inner * sin(side)});
}

static void torus(double inner, double outer, int sides, int rings, int wire)
{
    if (sides < 1 || rings < 1) return;
    double ds = 2 * M_PI / sides, dr = 2 * M_PI / rings;
    if (wire) {
        for (int r = 0; r < rings; ++r) {
            gg_begin(GL_LINE_LOOP);
            for (int s = 0; s < sides; ++s) torus_point(inner, outer, r * dr, s * ds);
            gg_end();
        }
        for (int s = 0; s < sides; ++s) {
            gg_begin(GL_LINE_LOOP);
            for (int r = 0; r < rings; ++r) torus_point(inner, outer, r * dr, s * ds);
            gg_end();
        }
        return;
    }
    for (int r = 0; r < rings; ++r) {
        gg_begin(GL_QUAD_STRIP);
        for (int s = 0; s <= sides; ++s) {
            torus_point(inner, outer, (r + 1) % rings * dr, s % sides * ds);
            torus_point(inner, outer, r * dr, s % sides * ds);
        }
        gg_end();
    }
}

/* The faces of a regular solid look towards the corners of its dual. */
static void solid(const double (*corners)[3], int count, const double (*duals)[3], int faces, int swap, int wire)
{
    for (int f = 0; f < faces; ++f) {
        double n[3] = {duals[f][swap], duals[f][!swap], duals[f][2]}, u[3], v[3], most = 0;
        normalize(n);
        for (int k = 0; k < count; ++k) most = fmax(most, n[0] * corners[k][0] + n[1] * corners[k][1] + n[2] * corners[k][2]);
        cross(n, fabs(n[0]) < 0.7 ? (double[]){1, 0, 0} : (double[]){0, 1, 0}, u);
        normalize(u);
        cross(n, u, v);
        int face[8], sides = 0;
        double angle[8];
        for (int k = 0; k < count && sides < 8; ++k) {
            const double *p = corners[k];
            if (n[0] * p[0] + n[1] * p[1] + n[2] * p[2] < most - 1e-3) continue;
            double a = atan2(v[0] * p[0] + v[1] * p[1] + v[2] * p[2], u[0] * p[0] + u[1] * p[1] + u[2] * p[2]);
            int at = sides++;
            for (; at > 0 && angle[at - 1] > a; --at) face[at] = face[at - 1], angle[at] = angle[at - 1];
            face[at] = k;
            angle[at] = a;
        }
        gg_begin(wire ? GL_LINE_LOOP : GL_TRIANGLE_FAN);
        gg_normal(n);
        for (int k = 0; k < sides; ++k) gg_vertex(corners[face[k]]);
        gg_end();
    }
}

#define GOLDEN 1.6180339887498949
#define PART 0.52573111211913360
#define REST 0.85065080835203993
#define THIRD 0.57735026918962576

static const double dodecahedron[20][3] = {
    {1, 1, 1}, {1, 1, -1}, {1, -1, 1}, {1, -1, -1}, {-1, 1, 1}, {-1, 1, -1}, {-1, -1, 1}, {-1, -1, -1},
    {GOLDEN - 1, 0, GOLDEN}, {GOLDEN - 1, 0, -GOLDEN}, {1 - GOLDEN, 0, GOLDEN}, {1 - GOLDEN, 0, -GOLDEN},
    {GOLDEN, GOLDEN - 1, 0}, {GOLDEN, 1 - GOLDEN, 0}, {-GOLDEN, GOLDEN - 1, 0}, {-GOLDEN, 1 - GOLDEN, 0},
    {0, GOLDEN, GOLDEN - 1}, {0, GOLDEN, 1 - GOLDEN}, {0, -GOLDEN, GOLDEN - 1}, {0, -GOLDEN, 1 - GOLDEN},
};
static const double icosahedron[12][3] = {
    {PART, 0, REST}, {-PART, 0, REST}, {PART, 0, -REST}, {-PART, 0, -REST}, {0, REST, PART}, {0, REST, -PART},
    {0, -REST, PART}, {0, -REST, -PART}, {REST, PART, 0}, {-REST, PART, 0}, {REST, -PART, 0}, {-REST, -PART, 0},
};
static const double octahedron[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
static const double tetrahedron[4][3] = {{THIRD, THIRD, THIRD}, {THIRD, -THIRD, -THIRD}, {-THIRD, THIRD, -THIRD}, {-THIRD, -THIRD, THIRD}};
static const double tetrahedron_faces[4][3] = {{-1, -1, -1}, {-1, 1, 1}, {1, -1, 1}, {1, 1, -1}};

static void cube(double size, int wire)
{
    double corners[8][3];
    for (int k = 0; k < 8; ++k)
        for (int a = 0; a < 3; ++a) corners[k][a] = k >> a & 1 ? size / 2 : -size / 2;
    solid(corners, 8, octahedron, 6, 0, wire);
}

/* the teapot of Martin Newell: Bezier patches, of which a part is given and the rest is mirrored */
static const uint8_t teapot_patches[10][16] = {
    {102, 103, 104, 105, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
    {12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27},
    {24, 25, 26, 27, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40},
    {96, 96, 96, 96, 97, 98, 99, 100, 101, 101, 101, 101, 0, 1, 2, 3},
    {0, 1, 2, 3, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117},
    {118, 118, 118, 118, 124, 122, 119, 121, 123, 126, 125, 120, 40, 39, 38, 37},
    {41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56},
    {53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 28, 65, 66, 67},
    {68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83},
    {80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95},
};
static const float teapot_points[127][3] = {
    {0.2, 0, 2.7}, {0.2, -0.112, 2.7}, {0.112, -0.2, 2.7}, {0, -0.2, 2.7},
    {1.3375, 0, 2.53125}, {1.3375, -0.749, 2.53125}, {0.749, -1.3375, 2.53125}, {0, -1.3375, 2.53125},
    {1.4375, 0, 2.53125}, {1.4375, -0.805, 2.53125}, {0.805, -1.4375, 2.53125}, {0, -1.4375, 2.53125},
    {1.5, 0, 2.4}, {1.5, -0.84, 2.4}, {0.84, -1.5, 2.4}, {0, -1.5, 2.4},
    {1.75, 0, 1.875}, {1.75, -0.98, 1.875}, {0.98, -1.75, 1.875}, {0, -1.75, 1.875},
    {2, 0, 1.35}, {2, -1.12, 1.35}, {1.12, -2, 1.35}, {0, -2, 1.35},
    {2, 0, 0.9}, {2, -1.12, 0.9}, {1.12, -2, 0.9}, {0, -2, 0.9}, {-2, 0, 0.9},
    {2, 0, 0.45}, {2, -1.12, 0.45}, {1.12, -2, 0.45}, {0, -2, 0.45},
    {1.5, 0, 0.225}, {1.5, -0.84, 0.225}, {0.84, -1.5, 0.225}, {0, -1.5, 0.225},
    {1.5, 0, 0.15}, {1.5, -0.84, 0.15}, {0.84, -1.5, 0.15}, {0, -1.5, 0.15},
    {-1.6, 0, 2.025}, {-1.6, -0.3, 2.025}, {-1.5, -0.3, 2.25}, {-1.5, 0, 2.25},
    {-2.3, 0, 2.025}, {-2.3, -0.3, 2.025}, {-2.5, -0.3, 2.25}, {-2.5, 0, 2.25},
    {-2.7, 0, 2.025}, {-2.7, -0.3, 2.025}, {-3, -0.3, 2.25}, {-3, 0, 2.25},
    {-2.7, 0, 1.8}, {-2.7, -0.3, 1.8}, {-3, -0.3, 1.8}, {-3, 0, 1.8},
    {-2.7, 0, 1.575}, {-2.7, -0.3, 1.575}, {-3, -0.3, 1.35}, {-3, 0, 1.35},
    {-2.5, 0, 1.125}, {-2.5, -0.3, 1.125}, {-2.65, -0.3, 0.9375}, {-2.65, 0, 0.9375},
    {-2, -0.3, 0.9}, {-1.9, -0.3, 0.6}, {-1.9, 0, 0.6},
    {1.7, 0, 1.425}, {1.7, -0.66, 1.425}, {1.7, -0.66, 0.6}, {1.7, 0, 0.6},
    {2.6, 0, 1.425}, {2.6, -0.66, 1.425}, {3.1, -0.66, 0.825}, {3.1, 0, 0.825},
    {2.3, 0, 2.1}, {2.3, -0.25, 2.1}, {2.4, -0.25, 2.025}, {2.4, 0, 2.025},
    {2.7, 0, 2.4}, {2.7, -0.25, 2.4}, {3.3, -0.25, 2.4}, {3.3, 0, 2.4},
    {2.8, 0, 2.475}, {2.8, -0.25, 2.475}, {3.525, -0.25, 2.49375}, {3.525, 0, 2.49375},
    {2.9, 0, 2.475}, {2.9, -0.15, 2.475}, {3.45, -0.15, 2.5125}, {3.45, 0, 2.5125},
    {2.8, 0, 2.4}, {2.8, -0.15, 2.4}, {3.2, -0.15, 2.4}, {3.2, 0, 2.4},
    {0, 0, 3.15}, {0.8, 0, 3.15}, {0.8, -0.45, 3.15}, {0.45, -0.8, 3.15}, {0, -0.8, 3.15}, {0, 0, 2.85},
    {1.4, 0, 2.4}, {1.4, -0.784, 2.4}, {0.784, -1.4, 2.4}, {0, -1.4, 2.4},
    {0.4, 0, 2.55}, {0.4, -0.224, 2.55}, {0.224, -0.4, 2.55}, {0, -0.4, 2.55},
    {1.3, 0, 2.55}, {1.3, -0.728, 2.55}, {0.728, -1.3, 2.55}, {0, -1.3, 2.55},
    {1.3, 0, 2.4}, {1.3, -0.728, 2.4}, {0.728, -1.3, 2.4}, {0, -1.3, 2.4},
    {0, 0, 0}, {1.425, -0.798, 0}, {1.5, 0, 0.075}, {1.425, 0, 0}, {0.798, -1.425, 0},
    {0, -1.5, 0.075}, {0, -1.425, 0}, {1.5, -0.84, 0.075}, {0.84, -1.5, 0.075},
};

struct surface_point { double at[3], normal[3]; };
enum { TEAPOT_PATCHES = 32, TEAPOT_SOLID = 14, TEAPOT_WIRE = 10 };

static void bernstein(double t, double *b, double *d)
{
    double s = 1 - t;
    b[0] = s * s * s, b[1] = 3 * s * s * t, b[2] = 3 * s * t * t, b[3] = t * t * t;
    d[0] = -3 * s * s, d[1] = 3 * s * s - 6 * s * t, d[2] = 6 * s * t - 3 * t * t, d[3] = 3 * t * t;
}

static void patch_tangents(const double (*p)[3], double u, double v, double *at, double *du, double *dv)
{
    double bu[4], bv[4], cu[4], cv[4];
    bernstein(u, bu, cu);
    bernstein(v, bv, cv);
    for (int a = 0; a < 3; ++a) {
        at[a] = du[a] = dv[a] = 0;
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 4; ++k) {
                double w = p[4 * j + k][a];
                at[a] += bv[j] * bu[k] * w;
                du[a] += bv[j] * cu[k] * w;
                dv[a] += cv[j] * bu[k] * w;
            }
    }
}

/* the teapot at size 1, standing on y = -0.75, as grid + 1 points each way on every patch */
static struct surface_point *teapot_grid(int grid)
{
    struct surface_point *points = calloc((size_t)(TEAPOT_PATCHES * (grid + 1) * (grid + 1)), sizeof(*points)), *out = points;
    for (int patch = 0; patch < 10; ++patch)
        for (int copy = 0; copy < (patch < 6 ? 4 : 2); ++copy) {
            double p[16][3];
            int mirrored = copy == 1 || copy == 2;
            for (int k = 0; k < 16; ++k) {
                const float *from = teapot_points[teapot_patches[patch][mirrored ? k / 4 * 4 + 3 - k % 4 : k]];
                p[k][0] = from[0] * (copy >= 2 ? -1 : 1);
                p[k][1] = from[1] * (copy & 1 ? -1 : 1);
                p[k][2] = from[2];
            }
            for (int j = 0; j <= grid; ++j)
                for (int k = 0; k <= grid; ++k, ++out) {
                    double u = (double)k / grid, v = (double)j / grid, at[3], du[3], dv[3], n[3], aside[3];
                    patch_tangents(p, u, v, at, du, dv);
                    cross(du, dv, n);
                    if (hypot(hypot(n[0], n[1]), n[2]) < 1e-6) {
                        patch_tangents(p, u + (0.5 - u) * 1e-3, v + (0.5 - v) * 1e-3, aside, du, dv);
                        cross(du, dv, n);
                    }
                    normalize(n);
                    memcpy(out->at, (double[]){0.5 * at[0], 0.5 * (at[2] - 1.5), -0.5 * at[1]}, sizeof(out->at));
                    memcpy(out->normal, (double[]){n[0], n[2], -n[1]}, sizeof(out->normal));
                }
        }
    return points;
}

static void teapot_point(const struct surface_point *patch, int grid, int k, int j, double size)
{
    const struct surface_point *p = patch + j * (grid + 1) + k;
    gg_texcoord((double)k / grid, (double)j / grid);
    gg_normal(p->normal);
    gg_vertex((double[]){p->at[0] * size, p->at[1] * size, p->at[2] * size});
}

static void teapot(double size, int wire)
{
    static struct surface_point *grids[2];
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    int grid = wire ? TEAPOT_WIRE : TEAPOT_SOLID;
    pthread_mutex_lock(&lock);
    if (!grids[wire]) grids[wire] = teapot_grid(grid);
    pthread_mutex_unlock(&lock);
    lit_begin();
    for (int n = 0; n < TEAPOT_PATCHES; ++n) {
        const struct surface_point *patch = grids[wire] + n * (grid + 1) * (grid + 1);
        for (int j = 0; j < grid + wire; ++j) {
            gg_begin(wire ? GL_LINE_STRIP : GL_QUAD_STRIP);
            for (int k = 0; k <= grid; ++k) {
                teapot_point(patch, grid, k, j, size);
                if (!wire) teapot_point(patch, grid, k, j + 1, size);
            }
            gg_end();
        }
        for (int k = 0; k <= grid && wire; ++k) {
            gg_begin(GL_LINE_STRIP);
            for (int j = 0; j <= grid; ++j) teapot_point(patch, grid, k, j, size);
            gg_end();
        }
    }
    lit_end();
}

BRIDGE(b_glutSolidSphere) { sphere(AD(c, 0), (int)A(c, 2), (int)A(c, 3), 0); }
BRIDGE(b_glutWireSphere) { sphere(AD(c, 0), (int)A(c, 2), (int)A(c, 3), 1); }
BRIDGE(b_glutSolidCone) { cone(AD(c, 0), AD(c, 2), (int)A(c, 4), (int)A(c, 5), 0); }
BRIDGE(b_glutWireCone) { cone(AD(c, 0), AD(c, 2), (int)A(c, 4), (int)A(c, 5), 1); }
BRIDGE(b_glutSolidCube) { cube(AD(c, 0), 0); }
BRIDGE(b_glutWireCube) { cube(AD(c, 0), 1); }
BRIDGE(b_glutSolidTorus) { torus(AD(c, 0), AD(c, 2), (int)A(c, 4), (int)A(c, 5), 0); }
BRIDGE(b_glutWireTorus) { torus(AD(c, 0), AD(c, 2), (int)A(c, 4), (int)A(c, 5), 1); }
BRIDGE(b_glutSolidDodecahedron) { (void)c; solid(dodecahedron, 20, icosahedron, 12, 1, 0); }
BRIDGE(b_glutWireDodecahedron) { (void)c; solid(dodecahedron, 20, icosahedron, 12, 1, 1); }
BRIDGE(b_glutSolidIcosahedron) { (void)c; solid(icosahedron, 12, dodecahedron, 20, 1, 0); }
BRIDGE(b_glutWireIcosahedron) { (void)c; solid(icosahedron, 12, dodecahedron, 20, 1, 1); }
BRIDGE(b_glutSolidOctahedron) { (void)c; solid(octahedron, 6, dodecahedron, 8, 0, 0); }
BRIDGE(b_glutWireOctahedron) { (void)c; solid(octahedron, 6, dodecahedron, 8, 0, 1); }
BRIDGE(b_glutSolidTetrahedron) { (void)c; solid(tetrahedron, 4, tetrahedron_faces, 4, 0, 0); }
BRIDGE(b_glutWireTetrahedron) { (void)c; solid(tetrahedron, 4, tetrahedron_faces, 4, 0, 1); }
BRIDGE(b_glutSolidTeapot) { teapot(AD(c, 0), 0); }
BRIDGE(b_glutWireTeapot) { teapot(AD(c, 0), 1); }

/* bitmap fonts: drawn with the system's typefaces, with the widths of the fonts programs lay their text out for */

struct bitmap_font {
    const char *symbol;
    CFStringRef face;
    double size;
    int fixed;
    const char *widths;
    uint32_t address, glyphs[256];
    int8_t box[256][4];
};

static struct bitmap_font bitmap_fonts[] = {
    {.symbol = "_glutBitmap9By15", .face = CFSTR("Menlo-Regular"), .size = 15, .fixed = 9},
    {.symbol = "_glutBitmap8By13", .face = CFSTR("Menlo-Regular"), .size = 13, .fixed = 8},
    {.symbol = "_glutBitmapTimesRoman10", .face = CFSTR("Times-Roman"), .size = 10,
     .widths = "234558834456373355555555553356549867766784476:876775688:886333553454544553354855554445586554247"
               "235555255945749446333562434588848888889766664444787777768888886544444464444444445555555655555555"},
    {.symbol = "_glutBitmapTimesRoman24", .face = CFSTR("Times-Roman"), .size = 24,
     .widths = "68:=<CB888<>7>67<<<<<<<<<<67=>=;FA@@A?>BC8;A>FBB?B@=@BAGB@?878;=7;<;<;7<=66<6D=<<<8:7=;A=;::6:="
               "68<<=>6<8C8=>9C89>778=;6878<BBB;AAAAAAE@????8888ABBBBBB>BBBBB@?<;;;;;;@;;;;;6666<=<<<<<><====;<;"},
    {.symbol = "_glutBitmapHelvetica10", .face = CFSTR("Helvetica"), .size = 10,
     .widths = "33466983444637336666666666336566;77887688357698878775879777333663565654662252866664545686553337"
               "33665636394674934633356333469996777777:877773333888888868888877555555585555522226566666665555565"},
    {.symbol = "_glutBitmapHelvetica12", .face = CFSTR("Helvetica"), .size = 12,
     .widths = "43577;93445748347777777777337777<989988993787;9:8:88789;999343673777773773363977774637796764347"
               "437777363;5785;4574427733457:::7999999;98888333399:::::7:8888987777777;7777733337777777777777777"},
    {.symbol = "_glutBitmapHelvetica18", .face = CFSTR("Helvetica"), .size = 18,
     .widths = "565::@=4667:5;55::::::::::55:;::B<=>=;;>=6:=:@=?<?<=<=>B=><5559:49;:;:6;:4494>:;;;696::>::9646:"
               "56::::4:6?79;7>57:664::45679???:<<<<<<B>;;;;6666==?????:?====><9999999?:::::4444;:;;;;;:;:::::;:"},
};
static uint32_t stroke_fonts[2];
static pthread_mutex_t font_lock = PTHREAD_MUTEX_INITIALIZER;

static struct bitmap_font *bitmap_font(uint32_t address)
{
    for (size_t k = 0; k < sizeof(bitmap_fonts) / sizeof(bitmap_fonts[0]); ++k)
        if (address && (address == bitmap_fonts[k].address || address == k + 2)) return &bitmap_fonts[k];
    return NULL;
}

static int bitmap_width(const struct bitmap_font *f, uint32_t ch)
{
    if (!f || ch > 255) return 0;
    if (f->fixed) return ch < 128 || ch >= 160 ? f->fixed : 0;
    if (ch >= 32 && ch < 127) return f->widths[ch - 32] - '0';
    return ch >= 160 ? f->widths[ch - 160 + 95] - '0' : 0;
}

static void make_glyph(struct bitmap_font *f, uint32_t ch)
{
    CTFontRef font = CTFontCreateWithName(f->face, f->size, NULL);
    UniChar u = (UniChar)ch;
    CGGlyph glyph = 0;
    f->glyphs[ch] = gcalloc(1, 4);
    if (font && ch >= 32 && CTFontGetGlyphsForCharacters(font, &u, &glyph, 1) && glyph) {
        CGRect r = CGRectZero;
        CGSize advance = CGSizeZero;
        CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &glyph, &r, 1);
        CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &glyph, &advance, 1);
        double shift = round((bitmap_width(f, ch) - advance.width) / 2);
        int x = (int)floor(CGRectGetMinX(r)) - 1, y = (int)floor(CGRectGetMinY(r)) - 1;
        int width = (int)ceil(CGRectGetMaxX(r)) + 1 - x, height = (int)ceil(CGRectGetMaxY(r)) + 1 - y, stride = (width + 7) / 8;
        uint8_t *cover = calloc((size_t)width, (size_t)height);
        CGContextRef g = CGBitmapContextCreate(cover, (size_t)width, (size_t)height, 8, (size_t)width, NULL, kCGImageAlphaOnly);
        CGPoint at = {-x, -y};
        if (g) CTFontDrawGlyphs(font, &glyph, &at, 1, g);
        CGContextRelease(g);
        gfree(f->glyphs[ch]);
        f->glyphs[ch] = gcalloc((uint32_t)stride, (uint32_t)height);
        uint8_t *bits = g2h(f->glyphs[ch]);
        for (int row = 0; row < height; ++row)
            for (int k = 0; k < width; ++k)
                if (cover[(height - 1 - row) * width + k] >= 128) bits[row * stride + k / 8] |= (uint8_t)(0x80 >> k % 8);
        free(cover);
        memcpy(f->box[ch], (int8_t[]){(int8_t)(x + shift), (int8_t)y, (int8_t)width, (int8_t)height}, 4);
    }
    if (font) CFRelease(font);
}

BRIDGE(b_glutBitmapCharacter)
{
    struct bitmap_font *f = bitmap_font(A(c, 0));
    uint32_t ch = A(c, 1);
    int width = bitmap_width(f, ch);
    if (!width) return;
    pthread_mutex_lock(&font_lock);
    if (!f->glyphs[ch]) make_glyph(f, ch);
    pthread_mutex_unlock(&font_lock);
    const int8_t *box = f->box[ch];
    GUEST_GL(glPushClientAttrib, GL_CLIENT_PIXEL_STORE_BIT);
    GUEST_GL(glPixelStorei, GL_UNPACK_SWAP_BYTES, 0);
    GUEST_GL(glPixelStorei, GL_UNPACK_LSB_FIRST, 0);
    GUEST_GL(glPixelStorei, GL_UNPACK_ROW_LENGTH, 0);
    GUEST_GL(glPixelStorei, GL_UNPACK_SKIP_ROWS, 0);
    GUEST_GL(glPixelStorei, GL_UNPACK_SKIP_PIXELS, 0);
    GUEST_GL(glPixelStorei, GL_UNPACK_ALIGNMENT, 1);
    GUEST_GL(glBitmap, (uint32_t)box[2], (uint32_t)box[3], glut_word(-box[0]), glut_word(-box[1]), glut_word(width), 0, f->glyphs[ch]);
    GUEST_GL(glPopClientAttrib, 0);
}

BRIDGE(b_glutBitmapWidth) { R32(c, bitmap_width(bitmap_font(A(c, 0)), A(c, 1))); }

BRIDGE(b_glutBitmapLength)
{
    const struct bitmap_font *f = bitmap_font(A(c, 0));
    int length = 0;
    for (const uint8_t *s = A(c, 1) ? g2h(A(c, 1)) : (const uint8_t *)""; *s; ++s) length += bitmap_width(f, *s);
    R32(c, length);
}

/* stroke fonts: the simplex characters of A. V. Hershey, two bytes a point and a space where the pen is lifted */

#define HERSHEY_SCALE (100 / 21.0)
#define MONO_WIDTH 104.762f

static const char *const hershey[95] = {
    "",
    "-Q-C ->,=-<.=->",
    ",Q,J 4Q4J",
    "3U,5 9U25 ,H:H +B9B",
    "0U08 4U48 9N7P4Q0Q-P+N+L,J-I/H5F7E8D9B9?7=4<0<-=+?",
    "=Q+< 0Q2O2M1K/J-J+L+N,P.Q0Q2P5O8O;P=Q 9C7B6@6>8<:<<==?=A;C9C",
    "?H?I>J=J<I;G9B7?5=3</<-=,>+@+B,D-E4I5J6L6N5P3Q1P0N0L1I3F8?:=<<><?=?>",
    "-O,P-Q.P.N-L,K",
    "3U1S/P-L,G,C->/:1735",
    "+U-S/P1L2G2C1>/:-7+5",
    "0Q0E +N5H 5N+H",
    "5N5< ,E>E",
    ".=-<,=->.=.;-9,8",
    ",E>E",
    "->,=-<.=->",
    "<U*5",
    "1Q.P,M+H+E,@.=1<3<6=8@9E9H8M6P3Q1Q",
    ".M0N3Q3<",
    ",L,M-O.P0Q4Q6P7O8M8K7I5F+<9<",
    "-Q8Q2I5I7H8G9D9B8?6=3<0<-=,>+@",
    "5Q+C:C 5Q5<",
    "7Q-Q,H-I0J3J6I8G9D9B8?6=3<0<-=,>+@",
    "8N7P4Q2Q/P-M,H,C-?/=2<3<6=8?9B9C8F6H3I2I/H-F,C",
    "9Q/< +Q9Q",
    "0Q-P,N,L-J/I3H6G8E9C9@8>7=4<0<-=,>+@+C,E.G1H5I7J8L8N7P4Q0Q",
    "8J7G5E2D1D.E,G+J+K,N.P1Q2Q5P7N8J8E7@5=2<0<-=,?",
    "-J,I-H.I-J ->,=-<.=->",
    "-J,I-H.I-J .=-<,=->.=.;-9,8",
    "<N,E<<",
    ",H>H ,B>B",
    ",N<E,<",
    "+L+M,O-P/Q3Q5P6O7M7K6I5H1F1C 1>0=1<2=1>",
    ":I9K7L4L2K1J0G0D1B3A6A8B9D 4L2J1G1D2B3A :L9D9B;A=A?C@F@H?K>M<O:P7Q4Q1P/O-M,K+H+E,B-@/>1=4<7<:=<>=? ;L:D:B;A",
    "1Q)< 1Q9< ,C6C",
    ",Q,< ,Q5Q8P9O:M:K9I8H5G ,G5G8F9E:C:@9>8=5<,<",
    ":L9N7P5Q1Q/P-N,L+I+D,A-?/=1<5<7=9?:A",
    ",Q,< ,Q3Q6P8N9L:I:D9A8?6=3<,<",
    ",Q,< ,Q9Q ,G4G ,<9<",
    ",Q,< ,Q9Q ,G4G",
    ":L9N7P5Q1Q/P-N,L+I+D,A-?/=1<5<7=9?:A:D 5D:D",
    ",Q,< :Q:< ,G:G",
    ",Q,<",
    "4Q4A3>2=0<.<,=+>*A*C",
    ",Q,< :Q,C 1H:<",
    ",Q,< ,<8<",
    ",Q,< ,Q4< <Q4< <Q<<",
    ",Q,< ,Q:< :Q:<",
    "1Q/P-N,L+I+D,A-?/=1<5<7=9?:A;D;I:L9N7P5Q1Q",
    ",Q,< ,Q5Q8P9O:M:J9H8G5F,F",
    "1Q/P-N,L+I+D,A-?/=1<5<7=9?:A;D;I:L9N7P5Q1Q 4@::",
    ",Q,< ,Q5Q8P9O:M:K9I8H5G,G 3G:<",
    "9N7P4Q0Q-P+N+L,J-I/H5F7E8D9B9?7=4<0<-=+?",
    "0Q0< )Q7Q",
    ",Q,B-?/=2<4<7=9?:B:Q",
    ")Q1< 9Q1<",
    "*Q/< 4Q/< 4Q9< >Q9<",
    "+Q9< 9Q+<",
    ")Q1G1< 9Q1G",
    "9Q+< +Q9Q +<9<",
    ",U,5 -U-5 ,U3U ,535",
    "(Q69",
    "1U15 2U25 +U2U +525",
    ".K0N2K +H0M5H 0M0<",
    "(:8:",
    ".Q-P,N,L-K.L-M",
    "7J7< 7G5I3J0J.I,G+D+B,?.=0<3<5=7?",
    ",Q,< ,G.I0J3J5I7G8D8B7?5=3<0<.=,?",
    "7G5I3J0J.I,G+D+B,?.=0<3<5=7?",
    "7Q7< 7G5I3J0J.I,G+D+B,?.=0<3<5=7?",
    "+D7D7F6H5I3J0J.I,G+D+B,?.=0<3<5=7?",
    "2Q0Q.P-M-< *J1J",
    "7J7:67563505.6 7G5I3J0J.I,G+D+B,?.=0<3<5=7?",
    ",Q,< ,F/I1J4J6I7F7<",
    "+Q,P-Q,R+Q ,J,<",
    "-Q.P/Q.R-Q .J.9-6+5)5",
    ",Q,< 6J,@ 0D7<",
    ",Q,<",
    ",J,< ,F/I1J4J6I7F7< 7F:I<J?JAIBFB<",
    ",J,< ,F/I1J4J6I7F7<",
    "0J.I,G+D+B,?.=0<3<5=7?8B8D7G5I3J0J",
    ",J,5 ,G.I0J3J5I7G8D8B7?5=3<0<.=,?",
    "7J75 7G5I3J0J.I,G+D+B,?.=0<3<5=7?",
    ",J,< ,D-G/I1J4J",
    "6G5I2J/J,I+G,E.D3C5B6@6?5=2</<,=+?",
    "-Q-@.=0<2< *J1J",
    ",J,@-=/<2<4=7@ 7J7<",
    "*J0< 6J0<",
    "+J/< 3J/< 3J7< ;J7<",
    "+J6< 6J+<",
    "*J0< 6J0<.8,6*5)5",
    "6J+< +J6J +<6<",
    "1U/T.S-Q-O.M/L0J0H.F /T.R.P/N0M1K1I0G,E0C1A1?0=/<.:.8/6 .D0B0@/>.=-;-9.7/615",
    ",U,5",
    "-U/T0S1Q1O0M/L.J.H0F /T0R0P/N.M-K-I.G2E.C-A-?.=/<0:08/6 0D.B.@/>0=1;1907/6-5",
    "+B+D,G.H0H2G6D8C:C<D=F +D,F.G0G2F6C8B:B<C=F=H",
};
static const float stroke_widths[96] = {
    104.762f, 26.6238f, 51.4352f, 79.4886f, 76.2067f, 96.5743f, 101.758f, 13.62f, 47.1733f, 47.5333f, 59.439f, 97.2543f,
    26.0638f, 100.754f, 26.4838f, 82.1067f, 77.0667f, 66.5295f, 77.6467f, 77.0467f, 80.1686f, 77.6867f, 73.8048f, 77.2267f,
    77.6667f, 74.0648f, 26.2238f, 26.3038f, 81.6105f, 97.2543f, 81.6105f, 73.9029f, 74.3648f, 80.4905f, 83.6267f, 84.4886f,
    85.2867f, 78.1848f, 78.7448f, 89.7686f, 89.0867f, 21.3f, 59.999f, 79.3267f, 71.3229f, 97.2105f, 88.8067f, 88.8305f,
    85.6667f, 88.0905f, 82.3667f, 80.8267f, 71.9467f, 89.4867f, 81.6105f, 100.518f, 72.3667f, 79.6505f, 73.7467f, 46.1133f,
    78.2067f, 46.3933f, 90.2305f, 104.062f, 83.5714f, 66.6029f, 70.4629f, 68.9229f, 70.2629f, 68.5229f, 38.6552f, 70.9829f,
    71.021f, 28.8638f, 36.2314f, 62.521f, 19.34f, 123.962f, 70.881f, 71.7448f, 70.8029f, 70.7429f, 49.4952f, 62.321f,
    39.3152f, 71.161f, 60.6029f, 80.4905f, 56.401f, 66.0648f, 61.821f, 41.6295f, 23.78f, 41.4695f, 91.2743f, 66.6667f,
};

static double stroke_width(uint32_t font, uint32_t ch)
{
    if (ch < 32 || ch > 127) return 0;
    return (stroke_fonts[1] && font == stroke_fonts[1]) || font == 1 ? MONO_WIDTH : stroke_widths[ch - 32];
}

BRIDGE(b_glutStrokeCharacter)
{
    uint32_t ch = A(c, 1);
    double width = stroke_width(A(c, 0), ch), left = 1000, right = 0;
    if (width <= 0) return;
    const char *strokes = ch < 127 ? hershey[ch - 32] : "";
    for (const char *s = strokes; *s; s += *s == ' ' ? 1 : 2)
        if (*s != ' ') left = fmin(left, *s - '('), right = fmax(right, *s - '(');
    double scale = HERSHEY_SCALE, ink = right - left;
    if (ink * scale > width * 0.94) scale = width * 0.94 / ink;
    for (const char *s = strokes; *s; s += *s == ' ') {
        gg_begin(GL_LINE_STRIP);
        for (; *s && *s != ' '; s += 2)
            GUEST_GL(glVertex2f, glut_word(width / 2 + (s[0] - '(' - left - ink / 2) * scale), glut_word((s[1] - '<') * HERSHEY_SCALE));
        gg_end();
    }
    GUEST_GL(glTranslatef, glut_word(width), 0, 0);
}

BRIDGE(b_glutStrokeWidth) { R32(c, (int)stroke_width(A(c, 0), A(c, 1))); }

BRIDGE(b_glutStrokeLength)
{
    int length = 0;
    for (const uint8_t *s = A(c, 1) ? g2h(A(c, 1)) : (const uint8_t *)""; *s; ++s) length += (int)stroke_width(A(c, 0), *s);
    R32(c, length);
}

#define BITMAP_INIT(index) static void init_bitmap_##index(uint32_t address) { bitmap_fonts[index].address = address; gw32(address, address); }
BITMAP_INIT(0)
BITMAP_INIT(1)
BITMAP_INIT(2)
BITMAP_INIT(3)
BITMAP_INIT(4)
BITMAP_INIT(5)
BITMAP_INIT(6)
static void init_stroke_0(uint32_t address) { stroke_fonts[0] = address; gw32(address, address); }
static void init_stroke_1(uint32_t address) { stroke_fonts[1] = address; gw32(address, address); }

static const struct bridge_def defs[] = {
    BFN("_glutSolidSphere", b_glutSolidSphere),
    BFN("_glutWireSphere", b_glutWireSphere),
    BFN("_glutSolidCone", b_glutSolidCone),
    BFN("_glutWireCone", b_glutWireCone),
    BFN("_glutSolidCube", b_glutSolidCube),
    BFN("_glutWireCube", b_glutWireCube),
    BFN("_glutSolidTorus", b_glutSolidTorus),
    BFN("_glutWireTorus", b_glutWireTorus),
    BFN("_glutSolidDodecahedron", b_glutSolidDodecahedron),
    BFN("_glutWireDodecahedron", b_glutWireDodecahedron),
    BFN("_glutSolidIcosahedron", b_glutSolidIcosahedron),
    BFN("_glutWireIcosahedron", b_glutWireIcosahedron),
    BFN("_glutSolidOctahedron", b_glutSolidOctahedron),
    BFN("_glutWireOctahedron", b_glutWireOctahedron),
    BFN("_glutSolidTetrahedron", b_glutSolidTetrahedron),
    BFN("_glutWireTetrahedron", b_glutWireTetrahedron),
    BFN("_glutSolidTeapot", b_glutSolidTeapot),
    BFN("_glutWireTeapot", b_glutWireTeapot),
    BFN("_glutBitmapCharacter", b_glutBitmapCharacter),
    BFN("_glutBitmapWidth", b_glutBitmapWidth),
    BFN("_glutBitmapLength", b_glutBitmapLength),
    BFN("_glutStrokeCharacter", b_glutStrokeCharacter),
    BFN("_glutStrokeWidth", b_glutStrokeWidth),
    BFN("_glutStrokeLength", b_glutStrokeLength),
    BDATA("_glutBitmap9By15", 4, init_bitmap_0),
    BDATA("_glutBitmap8By13", 4, init_bitmap_1),
    BDATA("_glutBitmapTimesRoman10", 4, init_bitmap_2),
    BDATA("_glutBitmapTimesRoman24", 4, init_bitmap_3),
    BDATA("_glutBitmapHelvetica10", 4, init_bitmap_4),
    BDATA("_glutBitmapHelvetica12", 4, init_bitmap_5),
    BDATA("_glutBitmapHelvetica18", 4, init_bitmap_6),
    BDATA("_glutStrokeRoman", 4, init_stroke_0),
    BDATA("_glutStrokeMonoRoman", 4, init_stroke_1),
};

void bridge_glut_draw_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
