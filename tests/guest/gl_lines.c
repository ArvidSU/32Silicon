// sdk: 10.6
// Wide, dashed and smooth lines, and polygons drawn as outlines and corners.
#include "gl_offscreen.h"

enum { SIZE = 32 };

static GLubyte image[SIZE * SIZE * 4];

static void take(void) { glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, image); }

static int lit(int x, int y) { return image[4 * (y * SIZE + x)] > 160 || image[4 * (y * SIZE + x) + 1] > 160 || image[4 * (y * SIZE + x) + 2] > 160; }

static void count(const char *name)
{
    int n = 0;
    take();
    for (int k = 0; k < SIZE * SIZE; ++k) n += lit(k % SIZE, k / SIZE);
    printf("%s: %d", name, n);
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

static void row(const char *name, int y)
{
    take();
    printf("%s: ", name);
    for (int x = 0; x < SIZE; ++x) putchar(lit(x, y) ? '#' : '.');
    printf("\n");
}

static void column(const char *name, int x)
{
    take();
    printf("%s: ", name);
    for (int y = 0; y < SIZE; ++y) putchar(lit(x, y) ? '#' : '.');
    printf("\n");
}

static void pixel(const char *name, int x, int y)
{
    take();
    GLubyte *p = image + 4 * (y * SIZE + x);
    printf("%s: %02x%02x%02x%02x\n", name, p[0], p[1], p[2], p[3]);
}

static void line(float x0, float y0, float x1, float y1)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_LINES);
    glVertex2f(x0, y0), glVertex2f(x1, y1);
    glEnd();
}

static void widths(void)
{
    static const float w[] = {1, 1.4f, 1.6f, 2, 3, 4, 5, 8};
    char name[64];
    for (int k = 0; k < 8; ++k) {
        glLineWidth(w[k]);
        line(4.5f, 16.5f, 28.5f, 16.5f);
        snprintf(name, sizeof(name), "across, width %g", w[k]), column(name, 16);
        line(16.5f, 4.5f, 16.5f, 28.5f);
        snprintf(name, sizeof(name), "up, width %g", w[k]), row(name, 16);
    }
    glLineWidth(3);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    row("its ends", 16);
    line(28.5f, 16.5f, 4.5f, 16.5f);
    row("the other way", 16);
    line(4.5f, 4.5f, 28.5f, 16.5f);
    column("a slope", 16);
    count("a slope");
    line(4.5f, 4.5f, 16.5f, 28.5f);
    row("a steep slope", 16);
    count("a steep slope");
    glClear(GL_COLOR_BUFFER_BIT);
    static const float corners[] = {4.5f, 4.5f, 28.5f, 4.5f, 28.5f, 28.5f, 4.5f, 28.5f};
    static const GLushort order[] = {0, 1, 2, 3};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glDrawArrays(GL_LINE_LOOP, 0, 4);
    count("a loop from arrays");
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawElements(GL_LINE_STRIP, 4, GL_UNSIGNED_SHORT, order);
    count("a strip from elements");
    glDisableClientState(GL_VERTEX_ARRAY);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_LINES);
    glColor3f(1, 0, 0), glVertex2f(4.5f, 16.5f), glColor3f(0, 0, 1), glVertex2f(28.5f, 16.5f);
    glEnd();
    pixel("colours, left", 6, 17);
    pixel("colours, right", 26, 15);
    glShadeModel(GL_FLAT);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_LINES);
    glColor3f(1, 0, 0), glVertex2f(4.5f, 16.5f), glColor3f(0, 0, 1), glVertex2f(28.5f, 16.5f);
    glEnd();
    pixel("flat", 6, 17);
    glShadeModel(GL_SMOOTH);
    glColor3f(1, 1, 1);
    glLineWidth(1);
}

static void dashes(void)
{
    glEnable(GL_LINE_STIPPLE);
    glLineStipple(1, 0xf0f1);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    row("dashes", 16);
    line(28.5f, 16.5f, 4.5f, 16.5f);
    row("dashes the other way", 16);
    glLineStipple(2, 0x5555);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    row("a factor of two", 16);
    glLineStipple(1, 0x0f0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_LINE_STRIP);
    for (int k = 0; k < 9; ++k) glVertex2f(1.5f + 3 * k, 16.5f);
    glEnd();
    row("a strip goes on", 16);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_LINES);
    for (int k = 0; k < 4; ++k) glVertex2f(1.5f + 6 * k, 16.5f), glVertex2f(7.5f + 6 * k, 16.5f);
    glEnd();
    row("lines start again", 16);
    glLineWidth(4);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    row("wide dashes", 16);
    column("wide dashes, up", 6);
    glLineWidth(1);
    glDisable(GL_LINE_STIPPLE);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    row("no dashes", 16);
}

static void smooth(void)
{
    glEnable(GL_LINE_SMOOTH);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(1);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    count("smooth, across");
    pixel("smooth, across", 16, 16);
    glLineWidth(6);
    line(4.5f, 4.5f, 28.5f, 28.5f);
    row("smooth and wide", 16);
    glDisable(GL_LINE_SMOOTH);
    glDisable(GL_BLEND);
    glLineWidth(1);
}

static void quad(int back)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_QUADS);
    glVertex2f(4.5f, 4.5f);
    if (back) glVertex2f(4.5f, 28.5f); else glVertex2f(28.5f, 4.5f);
    glVertex2f(28.5f, 28.5f);
    if (back) glVertex2f(28.5f, 4.5f); else glVertex2f(4.5f, 28.5f);
    glEnd();
}

static void outlines(void)
{
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    quad(0);
    row("the outline of a quad", 16);
    count("the outline of a quad");
    glLineWidth(3);
    quad(0);
    row("a wide outline", 16);
    glLineWidth(1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_TRIANGLES);
    glEdgeFlag(1), glVertex2f(4.5f, 4.5f), glEdgeFlag(0), glVertex2f(28.5f, 4.5f), glEdgeFlag(1), glVertex2f(4.5f, 28.5f);
    glEnd();
    glEdgeFlag(1);
    row("a triangle without one edge", 12);
    row("a triangle without one edge, below", 4);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_POLYGON);
    glVertex2f(16.5f, 4.5f), glVertex2f(28.5f, 16.5f), glVertex2f(16.5f, 28.5f), glVertex2f(4.5f, 16.5f);
    glEnd();
    row("a polygon", 10);
    glPolygonMode(GL_FRONT_AND_BACK, GL_POINT);
    glPointSize(3);
    quad(0);
    count("the corners of a quad");
    row("the corners of a quad", 5);
    glPolygonMode(GL_FRONT, GL_FILL);
    glPolygonMode(GL_BACK, GL_LINE);
    quad(0);
    count("front filled");
    quad(1);
    count("back outlined");
    row("back outlined", 16);
    glEnable(GL_CULL_FACE);
    quad(1);
    count("back culled");
    quad(0);
    count("front not culled");
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glCullFace(GL_FRONT);
    quad(1);
    count("front culled");
    quad(0);
    count("front culled, a front");
    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    glEnable(GL_LINE_STIPPLE);
    glLineStipple(1, 0x00ff);
    quad(0);
    row("a dashed outline", 4);
    column("a dashed outline, right", 28);
    glDisable(GL_LINE_STIPPLE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glPointSize(1);
}

static GLuint program(const char *vertex, const char *fragment)
{
    GLuint p = glCreateProgram();
    const char *text[2] = {vertex, fragment};
    for (int k = 0; k < 2; ++k) {
        GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &text[k], NULL);
        glCompileShader(s);
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    return p;
}

static void clipped(const char *name)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_LINES);
    glColor3f(1, 1, 1), glVertex4f(0, 0, 0, 1);
    glColor3f(0, 0, 0), glVertex4f(1, 0, -3, -1);
    glEnd();
    row(name, 16);
}

static void programs(void)
{
    GLuint p = program("varying vec4 v; uniform float bright; void main() { gl_Position = ftransform(); v = gl_Color * bright; }", "varying vec4 v; void main() { gl_FragColor = v; }");
    glUseProgram(p);
    glUniform1f(glGetUniformLocation(p, "bright"), 1);
    glLineWidth(5);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    column("with a program", 16);
    glEnable(GL_LINE_STIPPLE);
    glLineStipple(1, 0x00ff);
    line(4.5f, 16.5f, 28.5f, 16.5f);
    row("with a program, dashed", 16);
    glDisable(GL_LINE_STIPPLE);
    glUseProgram(program("void main() { gl_Position = ftransform(); }", "void main() { gl_FragColor = gl_FrontFacing ? vec4(0.0, 1.0, 0.0, 1.0) : vec4(1.0, 0.0, 0.0, 1.0); }"));
    line(4.5f, 16.5f, 28.5f, 16.5f);
    pixel("a line faces the front", 16, 16);
    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    quad(0);
    pixel("the outline of a front", 16, 4);
    quad(1);
    pixel("the outline of a back", 16, 4);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glUseProgram(0);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    clipped("through the near plane");
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glLineWidth(1);
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    glMatrixMode(GL_PROJECTION);
    glOrtho(0, SIZE, 0, SIZE, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glColor3f(1, 1, 1);
    widths();
    dashes();
    smooth();
    outlines();
    programs();
    glLineWidth(0);
    printf("glLineWidth(0) %x\n", glGetError());
    offscreen_close();
    return 0;
}
