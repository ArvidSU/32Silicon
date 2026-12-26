// sdk: 10.6
// Many draws in a row, each scene once as it is and once with glFinish after every draw: the pictures have to be equal.
#include "gl_offscreen.h"
#include <string.h>

enum { SIZE = 64, COLUMNS = 8 };

static int apart;

static void done(void)
{
    if (apart) glFinish();
}

struct point {
    GLfloat x, y;
    GLubyte color[4];
};

static struct point points[70000];
static int npoints;

static void point(GLfloat x, GLfloat y, int paint)
{
    struct point *p = &points[npoints++];
    p->x = x;
    p->y = y;
    for (int k = 0; k < 4; ++k) p->color[k] = (GLubyte)(k == 3 || paint >> k & 1 ? 255 : 0);
}

static void use_points(const struct point *from)
{
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(struct point), &from->x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(struct point), from->color);
}

/* The corners of cell n in the order of a mode. */
static int cell(GLenum mode, int n, int paint)
{
    GLfloat x = (GLfloat)(n % COLUMNS) * 8, y = (GLfloat)(n / COLUMNS) * 8;
    static const int strip[][2] = {{1, 1}, {7, 1}, {1, 4}, {7, 4}, {1, 7}, {7, 7}}, around[][2] = {{1, 1}, {7, 1}, {7, 7}, {1, 7}};
    static const int triangles[][2] = {{1, 1}, {7, 1}, {7, 7}, {1, 1}, {7, 7}, {1, 7}};
    int strips = mode == GL_TRIANGLE_STRIP || mode == GL_QUAD_STRIP, count = strips || mode == GL_TRIANGLES ? 6 : 4;
    const int(*at)[2] = strips ? strip : mode == GL_TRIANGLES ? triangles : around;
    for (int k = 0; k < count; ++k) point(x + (GLfloat)at[k][0], y + (GLfloat)at[k][1], paint ? paint : 1 + (n + k) % 7);
    return count;
}

static void multi_arrays(GLenum mode, int paint)
{
    GLint first[40];
    GLsizei count[40];
    npoints = 0;
    for (int k = 0; k < 40; ++k) {
        if (k % 5 == 3) point(0, 0, 0);
        first[k] = npoints;
        count[k] = cell(mode, k, paint);
        if (k == 7) count[k] = 0;
        if (k == 9) count[k] = 2;
    }
    use_points(points);
    if (apart)
        for (int k = 0; k < 40; ++k) glDrawArrays(mode, first[k], count[k]), glFinish();
    else
        glMultiDrawArrays(mode, first, count, 40);
}

static void strips(void) { multi_arrays(GL_TRIANGLE_STRIP, 0); }
static void quads(void) { multi_arrays(GL_QUADS, 0); }
static void triangles(void) { multi_arrays(GL_TRIANGLES, 0); }
static void fans(void) { multi_arrays(GL_TRIANGLE_FAN, 0); }
static void polygons(void) { multi_arrays(GL_POLYGON, 3); }
static void quad_strips(void) { multi_arrays(GL_QUAD_STRIP, 0); }

static void flat(void)
{
    static const GLenum modes[] = {GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN, GL_QUADS, GL_QUAD_STRIP, GL_POLYGON};
    glShadeModel(GL_FLAT);
    npoints = 0;
    use_points(points);
    for (int k = 0; k < 48; ++k) {
        int first = npoints, count = cell(modes[k / 8], k, 0);
        glDrawArrays(modes[k / 8], first, count);
        done();
    }
    glShadeModel(GL_SMOOTH);
}

static void colors(void)
{
    npoints = 0;
    use_points(points);
    glDisableClientState(GL_COLOR_ARRAY);
    for (int k = 0; k < 24; ++k) {
        int first = npoints, count = cell(GL_QUADS, k, 7);
        if (k % 3) glColor3ub(k & 1 ? 255 : 0, k & 2 ? 255 : 0, k & 4 ? 255 : 0);
        glDrawArrays(GL_QUADS, first, count);
        done();
    }
    glColor3f(1, 1, 1);
}

static void rewritten(void)
{
    for (int k = 0; k < 24; ++k) {
        npoints = 0;
        int count = cell(GL_TRIANGLE_STRIP, k, 1 + k % 7);
        use_points(points);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, count);
        done();
        memset(points, 0, sizeof(points[0]) * 8);
    }
}

static void other_arrays(void)
{
    npoints = 0;
    for (int k = 0; k < 24; ++k) cell(GL_QUADS, k, 1 + k % 7);
    for (int k = 0; k < 24; ++k) {
        use_points(points + 4 * k);
        glDrawArrays(GL_QUADS, 0, 4);
        done();
        if (k % 4 == 1) glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(struct point), points[0].color);
        if (k % 4 == 1) glDrawArrays(GL_QUADS, 0, 4);
        done();
    }
}

static void elements(void)
{
    npoints = 0;
    for (int k = 0; k < 5000; ++k) point(0, 0, 0);
    for (int k = 0; k < 32; ++k) {
        GLushort order[6];
        int first = npoints;
        cell(GL_QUADS, k, 0);
        for (int n = 0; n < 6; ++n) order[n] = (GLushort)(first + "\0\1\2\0\2\3"[n]);
        use_points(points);
        if (k % 3) glDrawRangeElements(GL_TRIANGLES, (GLuint)first, (GLuint)first + 3, 6, GL_UNSIGNED_SHORT, order);
        else glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, order);
        done();
        memset(order, 0, sizeof(order));
    }
}

static void far_elements(void)
{
    npoints = 0;
    cell(GL_TRIANGLE_FAN, 0, 0);
    npoints = 30000;
    cell(GL_TRIANGLE_FAN, 10, 0);
    npoints = 69000;
    cell(GL_TRIANGLE_FAN, 20, 0);
    use_points(points);
    static const GLuint order[] = {0, 1, 2, 3, 30000, 30001, 30002, 30003, 69000, 69001, 69002, 69003}, bytes = 0x03020100;
    glDrawElements(GL_QUADS, 12, GL_UNSIGNED_INT, order);
    done();
    use_points(points + 30000);
    glMatrixMode(GL_MODELVIEW);
    glTranslatef(8, 8, 0);
    glDrawElements(GL_TRIANGLE_FAN, 4, GL_UNSIGNED_BYTE, &bytes);
    done();
    glLoadIdentity();
}

static void separate_arrays(void)
{
    static GLshort places[24 * 4 * 3];
    static GLubyte paint[24 * 4 * 3];
    npoints = 0;
    for (int k = 0; k < 24; ++k) cell(GL_QUADS, k, 1 + k % 7);
    for (int k = 0; k < npoints; ++k)
        for (int n = 0; n < 3; ++n) places[3 * k + n] = (GLshort)(n == 0 ? points[k].x : n == 1 ? points[k].y : 0), paint[3 * k + n] = points[k].color[n];
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_SHORT, 0, places);
    glColorPointer(3, GL_UNSIGNED_BYTE, 0, paint);
    for (int k = 0; k < 24; ++k) glDrawArrays(GL_QUADS, 4 * k, 4), done();
}

/* One, two or three draws between two changes. */
static void runs_and_singles(void)
{
    static const char lengths[] = "\1\2\1\2\3\1\1\2\2\1\1\1\3\3\1\2";
    GLenum mode = GL_QUADS;
    npoints = 0;
    use_points(points);
    for (int n = 0, k = 0; n < 48; ++n, ++k) {
        for (int left = lengths[k % 16]; left && n < 48; --left, ++n) {
            int first = npoints, count = cell(mode, n, 1 + n % 7);
            glDrawArrays(mode, first, count);
            done();
        }
        --n;
        glLoadIdentity();
        if (k % 3 == 0) mode = mode == GL_QUADS ? GL_TRIANGLE_STRIP : GL_QUADS;
    }
}

/* Two structures whose arrays take turns, of every width that is copied in its own way. */
static void structures(void)
{
    static struct { GLfloat place[4], coord[4]; GLubyte pad[32]; } first[1200];
    static struct { GLubyte color[4]; GLfloat second[3]; GLshort normal[4]; } other[1200];
    static const int order[] = {0, 1, 2, 0, 2, 3};
    GLuint names[2];
    static const GLubyte texels[4] = {255, 255, 255, 255};
    glGenTextures(2, names);
    for (int k = 0; k < 2; ++k) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)k);
        glBindTexture(GL_TEXTURE_2D, names[k]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
        glEnable(GL_TEXTURE_2D);
        glClientActiveTexture(GL_TEXTURE0 + (GLenum)k);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    for (int width = 0; width < 12; ++width) {
        npoints = 0;
        for (int n = 0; n < 4; ++n) cell(GL_QUADS, 4 * width + n, 1 + (width + n) % 7);
        int size = 2 + width % 3, whole = width % 2;
        for (int k = 0; k < 1200; ++k) {
            const struct point *p = &points[k % 16];
            GLfloat place[4] = {p->x, p->y, 0, 1}, coord[4] = {0, 0, 0, 1};
            memcpy(first[k].place, place, sizeof(place));
            memcpy(first[k].coord, coord, sizeof(coord));
            memcpy(other[k].color, p->color, 4);
            memcpy(other[k].second, coord, sizeof(other[k].second));
        }
        GLsizei stride = whole ? (GLsizei)sizeof(first[0]) : 32;
        if (!whole)
            for (int k = 0; k < 600; ++k) memmove((char *)first + 32 * k, &first[k], 32);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(size, GL_FLOAT, stride, first[0].place);
        glColorPointer(width % 4 == 3 ? 3 : 4, GL_UNSIGNED_BYTE, sizeof(other[0]), other[0].color);
        glClientActiveTexture(GL_TEXTURE0);
        glTexCoordPointer(1 + width % 4, GL_FLOAT, stride, (char *)first + 16);
        glClientActiveTexture(GL_TEXTURE1);
        glTexCoordPointer(2, GL_FLOAT, sizeof(other[0]), other[0].second);
        for (int n = 0; n < 4; ++n) {
            GLushort at[6 * 80], many = (GLushort)(width < 6 ? 6 : 6 * 80), far = (GLushort)(width % 3 ? 16 * 4 : 0);
            for (int k = 0; k < many; ++k) at[k] = (GLushort)(4 * n + order[k % 6] + far * (k / 6 % 9));
            if (width % 4 == 1) glDrawArrays(GL_QUADS, 4 * n, 4);
            else glDrawElements(GL_TRIANGLES, many, GL_UNSIGNED_SHORT, at);
            done();
        }
        if (width % 4 == 1) glDrawArrays(GL_QUADS, 0, 560);
        done();
    }
    for (int k = 1; k >= 0; --k) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)k);
        glDisable(GL_TEXTURE_2D);
        glClientActiveTexture(GL_TEXTURE0 + (GLenum)k);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glDeleteTextures(2, names);
}

static void with_immediate(void)
{
    npoints = 0;
    use_points(points);
    for (int k = 0; k < 40; ++k) {
        int first = npoints, count = cell(GL_QUADS, k, 1 + k % 7);
        if (k % 4 > 1) {
            glDrawArrays(GL_QUADS, first, count);
        } else {
            glBegin(GL_QUADS);
            for (int n = 0; n < count; ++n) glColor4ubv(points[first + n].color), glVertex2f(points[first + n].x, points[first + n].y);
            glEnd();
        }
        done();
    }
}

static void changes(void)
{
    npoints = 0;
    use_points(points);
    glLineWidth(3);
    glEnable(GL_LINE_SMOOTH);
    for (int k = 0; k < 40; ++k) {
        int first = npoints, count = cell(GL_QUADS, k, 1 + k % 7);
        if (k == 8) glEnable(GL_BLEND), glBlendFunc(GL_ONE, GL_ONE);
        if (k == 16) glDisable(GL_BLEND), glEnable(GL_SCISSOR_TEST), glScissor(0, 0, 32, 32);
        if (k == 24) glDisable(GL_SCISSOR_TEST), glColorMask(1, 0, 1, 1);
        if (k == 32) glColorMask(1, 1, 1, 1);
        glDrawArrays(GL_QUADS, first, count);
        done();
        if (k == 12) glClear(GL_COLOR_BUFFER_BIT);
    }
    glDisable(GL_LINE_SMOOTH);
    glLineWidth(1);
}

static void buffers(void)
{
    static GLint first[96];
    static GLsizei count[96];
    static GLushort order[96 * 6];
    static const GLvoid *at[96];
    GLuint names[2];
    npoints = 0;
    for (int k = 0; k < 64; ++k) first[k] = npoints, count[k] = cell(GL_TRIANGLE_STRIP, k, 0);
    glGenBuffers(2, names);
    glBindBuffer(GL_ARRAY_BUFFER, names[0]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(struct point) * npoints, points, GL_STATIC_DRAW);
    use_points(NULL);
    glMultiDrawArrays(GL_TRIANGLE_STRIP, first, count, 32);
    for (int k = 32; k < 64; ++k) {
        for (int n = 0; n < 6; ++n) order[6 * k + n] = (GLushort)(first[k] + n);
        at[k] = (const GLvoid *)(sizeof(GLushort) * 6 * (size_t)k);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, names[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(order), order, GL_STATIC_DRAW);
    glMultiDrawElements(GL_TRIANGLE_STRIP, count + 32, GL_UNSIGNED_SHORT, at + 32, 16);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (int k = 48; k < 64; ++k) at[k] = order + 6 * k;
    glMultiDrawElements(GL_TRIANGLE_STRIP, count + 48, GL_UNSIGNED_SHORT, at + 48, 16);
    glDisableClientState(GL_COLOR_ARRAY);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDeleteBuffers(2, names);
}

static void very_many(void)
{
    npoints = 0;
    use_points(points);
    while (npoints < 69900) cell(GL_QUADS, npoints / 4 % 64, 1 + npoints / 4 % 13 % 7);
    for (int k = 0; k + 100 <= npoints; k += 100) glDrawArrays(GL_QUADS, k, 100);
    done();
    glDrawArrays(GL_QUADS, 0, 69000);
}

static void listed(void)
{
    npoints = 0;
    use_points(points);
    int n = 0;
    for (; n < 8; ++n) cell(GL_QUADS, n, 3);
    glDrawArrays(GL_QUADS, 0, npoints);
    glNewList(1, GL_COMPILE);
    for (; n < 24; ++n) {
        int first = npoints, count = cell(GL_TRIANGLE_STRIP, n, 0);
        glDrawArrays(GL_TRIANGLE_STRIP, first, count);
    }
    glEndList();
    memset(points, 0, sizeof(points[0]) * 512);
    for (int k = 0; k < 3; ++k) {
        glCallList(1);
        done();
        glTranslatef(0, 8, 0);
    }
    glLoadIdentity();
    glDeleteLists(1, 1);
}

static void listed_kinds(void)
{
    static const GLenum modes[] = {GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_QUADS, GL_QUAD_STRIP, GL_TRIANGLE_FAN, GL_POLYGON};
    npoints = 0;
    use_points(points);
    glNewList(1, GL_COMPILE);
    for (int n = 0; n < 40; ++n) {
        GLushort order[6];
        int first = npoints, count = cell(modes[n / 7 % 6], n, 0);
        for (int k = 0; k < count; ++k) order[k] = (GLushort)(first + k);
        if (n == 20) glDisableClientState(GL_COLOR_ARRAY);
        if (n == 30) glShadeModel(GL_FLAT), glEnableClientState(GL_COLOR_ARRAY);
        if (n == 36) glShadeModel(GL_SMOOTH);
        if (n % 5 == 2) glDrawArrays(GL_POINTS, first, 1);
        if (n % 2) glDrawElements(modes[n / 7 % 6], count, GL_UNSIGNED_SHORT, order);
        else glDrawArrays(modes[n / 7 % 6], first, count);
    }
    glEndList();
    for (int k = 0; k < 4; ++k) {
        glColor3ub(k & 1 ? 255 : 0, k & 2 ? 255 : 0, 255);
        glShadeModel(k == 2 ? GL_FLAT : GL_SMOOTH);
        glPolygonMode(GL_FRONT_AND_BACK, k == 1 ? GL_LINE : GL_FILL);
        if (k == 3) glClear(GL_COLOR_BUFFER_BIT);
        glCallList(1);
        done();
    }
    glDeleteLists(1, 1);
    glColor3f(1, 1, 1);
}

static void numbered(void)
{
    static const char *vertex = "#version 120\n#extension GL_EXT_gpu_shader4 : enable\nvarying vec4 c;\nvoid main() { c = gl_VertexID < 4 ? gl_Color : vec4(0); gl_Position = ftransform(); }";
    static const char *fragment = "#version 120\nvarying vec4 c;\nvoid main() { gl_FragColor = c; }";
    GLuint program = glCreateProgram(), shaders[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    glShaderSource(shaders[0], 1, &vertex, NULL);
    glShaderSource(shaders[1], 1, &fragment, NULL);
    for (int k = 0; k < 2; ++k) glCompileShader(shaders[k]), glAttachShader(program, shaders[k]);
    glLinkProgram(program);
    glUseProgram(program);
    for (int k = 0; k < 16; ++k) {
        npoints = 0;
        cell(GL_QUADS, k, 1 + k % 7);
        use_points(points);
        glDrawArrays(GL_QUADS, 0, 4);
        done();
    }
    glUseProgram(0);
    glDeleteProgram(program);
    for (int k = 0; k < 2; ++k) glDeleteShader(shaders[k]);
}

static void counted(void)
{
    GLuint query, passed = 0;
    npoints = 0;
    use_points(points);
    int count = cell(GL_QUADS, 0, 1);
    glDrawArrays(GL_QUADS, 0, count);
    done();
    glGenQueries(1, &query);
    glBeginQuery(GL_SAMPLES_PASSED, query);
    count = cell(GL_QUADS, 1, 2);
    glDrawArrays(GL_QUADS, 4, count);
    glEndQuery(GL_SAMPLES_PASSED);
    count = cell(GL_QUADS, 2, 3);
    glDrawArrays(GL_QUADS, 8, count);
    glGetQueryObjectuiv(query, GL_QUERY_RESULT, &passed);
    printf("%u passed ", passed);
    glDeleteQueries(1, &query);
}

static const struct {
    const char *name;
    void (*draw)(void);
} scenes[] = {
    {"strips", strips}, {"quads", quads}, {"triangles", triangles}, {"fans", fans}, {"polygons", polygons}, {"quad strips", quad_strips},
    {"flat", flat}, {"colours", colors}, {"rewritten arrays", rewritten}, {"other arrays", other_arrays}, {"elements", elements},
    {"far elements", far_elements}, {"separate arrays", separate_arrays}, {"runs and singles", runs_and_singles}, {"structures", structures}, {"with immediate", with_immediate}, {"changes", changes},
    {"buffers", buffers}, {"very many", very_many}, {"listed", listed}, {"listed kinds", listed_kinds}, {"numbered", numbered}, {"counted", counted},
};

int main(void)
{
    static GLubyte pictures[2][SIZE * SIZE * 4];
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, SIZE, 0, SIZE, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    for (size_t k = 0; k < sizeof(scenes) / sizeof(scenes[0]); ++k) {
        for (apart = 0; apart < 2; ++apart) {
            glClear(GL_COLOR_BUFFER_BIT);
            scenes[k].draw();
            glDisableClientState(GL_COLOR_ARRAY);
            glDisableClientState(GL_VERTEX_ARRAY);
            glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pictures[apart]);
        }
        int differ = 0, covered = 0;
        for (int n = 0; n < SIZE * SIZE; ++n) {
            covered += pictures[0][4 * n] || pictures[0][4 * n + 1] || pictures[0][4 * n + 2];
            for (int c = 0; c < 4; ++c)
                if (abs(pictures[0][4 * n + c] - pictures[1][4 * n + c]) > 2) {
                    ++differ;
                    break;
                }
        }
        printf("%s: %d covered, %d differ, colours", scenes[k].name, covered, differ);
        for (int y = 4; y < 32; y += 8) {
            printf(" ");
            for (int x = 3; x < SIZE; x += 8) {
                const GLubyte *p = pictures[0] + 4 * (y * SIZE + x);
                printf("%d", (p[0] > 127) | (p[1] > 127) << 1 | (p[2] > 127) << 2);
            }
        }
        printf(" error %x\n", glGetError());
    }
    offscreen_close();
    return 0;
}
