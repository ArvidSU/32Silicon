// sdk: 10.6
// The parts of the utility library that programs use less: mipmaps, curves, tessellation, unprojection.
#include "gl_offscreen.h"
#include <OpenGL/glu.h>
#include <OpenGL/OpenGL.h>

enum { SIZE = 32 };
extern CGLError CGLUpdateContext(CGLContextObj);

static void done(const char *name)
{
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("  %s\n", name);
}

static void level(GLenum target, int l)
{
    GLint w, h = 1, d = 1;
    GLubyte p[4096];
    glGetTexLevelParameteriv(target, l, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(target, l, GL_TEXTURE_HEIGHT, &h);
    glGetTexLevelParameteriv(target, l, GL_TEXTURE_DEPTH, &d);
    printf(" [%d: %dx%dx%d", l, w, h, d);
    if (w > 0 && w * h * d <= 1024) glGetTexImage(target, l, GL_RGBA, GL_UNSIGNED_BYTE, p), printf(" %02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
    printf("]");
}

static void mipmaps(void)
{
    static GLubyte bytes[16 * 16 * 16 * 4];
    for (size_t k = 0; k < sizeof(bytes); ++k) bytes[k] = (GLubyte)(k % 4 == 3 ? 255 : 40 * (k % 4) + 20);
    GLuint t[6];
    glGenTextures(6, t);
    glBindTexture(GL_TEXTURE_1D, t[0]);
    printf("%d", gluBuild1DMipmaps(GL_TEXTURE_1D, GL_RGBA8, 16, GL_RGBA, GL_UNSIGNED_BYTE, bytes));
    level(GL_TEXTURE_1D, 0), level(GL_TEXTURE_1D, 4), done("gluBuild1DMipmaps");
    glBindTexture(GL_TEXTURE_1D, t[1]);
    printf("%d", gluBuild1DMipmapLevels(GL_TEXTURE_1D, GL_RGBA8, 8, GL_RGBA, GL_UNSIGNED_BYTE, 0, 1, 2, bytes));
    level(GL_TEXTURE_1D, 1), level(GL_TEXTURE_1D, 2), level(GL_TEXTURE_1D, 3), done("gluBuild1DMipmapLevels");
    glBindTexture(GL_TEXTURE_2D, t[2]);
    printf("%d", gluBuild2DMipmapLevels(GL_TEXTURE_2D, GL_RGBA8, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, 0, 0, 1, bytes));
    level(GL_TEXTURE_2D, 0), level(GL_TEXTURE_2D, 1), level(GL_TEXTURE_2D, 2), done("gluBuild2DMipmapLevels");
    glBindTexture(GL_TEXTURE_3D, t[3]);
    printf("%d", gluBuild3DMipmaps(GL_TEXTURE_3D, GL_RGBA8, 8, 4, 2, GL_RGBA, GL_UNSIGNED_BYTE, bytes));
    level(GL_TEXTURE_3D, 0), level(GL_TEXTURE_3D, 1), level(GL_TEXTURE_3D, 3), done("gluBuild3DMipmaps");
    glBindTexture(GL_TEXTURE_3D, t[4]);
    printf("%d", gluBuild3DMipmapLevels(GL_TEXTURE_3D, GL_RGBA8, 4, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, 0, 1, 1, bytes));
    level(GL_TEXTURE_3D, 1), level(GL_TEXTURE_3D, 2), done("gluBuild3DMipmapLevels");
    printf("%d", gluBuild2DMipmapLevels(GL_TEXTURE_2D, GL_RGBA8, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, 2, 1, 1, bytes)), done("levels the wrong way round");
    glDeleteTextures(6, t);
}

static void projection(void)
{
    static const GLdouble one[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, two[16] = {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, 1, 0, 0, 1};
    static const GLint view[4] = {0, 0, 100, 50};
    GLdouble x, y, z, w;
    printf("%d", gluUnProject(75, 25, .5, two, one, view, &x, &y, &z)), printf(" %.3f %.3f %.3f", x, y, z), done("gluUnProject");
    printf("%d", gluUnProject4(75, 25, .5, 2, two, one, view, 0, 1, &x, &y, &z, &w)), printf(" %.3f %.3f %.3f %.3f", x, y, z, w), done("gluUnProject4");
    static const GLdouble flat[16] = {0};
    printf("%d", gluUnProject(75, 25, .5, flat, one, view, &x, &y, &z)), done("gluUnProject, no way back");
    const char *list = "GL_one GL_two_more GL_three";
    printf("%d %d %d", gluCheckExtension((const GLubyte *)"GL_two_more", (const GLubyte *)list), gluCheckExtension((const GLubyte *)"GL_two", (const GLubyte *)list),
           gluCheckExtension((const GLubyte *)"GL_three", (const GLubyte *)list)), done("gluCheckExtension");
    printf("%.3s", gluGetString(GLU_VERSION)), done("gluGetString");
}

static int calls[6];
static void *tag = &calls[5];

static void begin(GLenum type) { calls[0]++; (void)type; }
static void vertex(void *data) { calls[1]++; (void)data; }
static void end(void) { calls[2]++; }

static void tessellation(void)
{
    static GLdouble outer[4][3] = {{0, 0, 0}, {4, 0, 0}, {4, 4, 0}, {0, 4, 0}}, inner[3][3] = {{1, 1, 0}, {1, 2, 0}, {2, 1, 0}};
    GLUtesselator *t = gluNewTess();
    GLdouble d = -1;
    gluTessCallback(t, GLU_TESS_BEGIN, (GLvoid (*)())begin), gluTessCallback(t, GLU_TESS_VERTEX, (GLvoid (*)())vertex), gluTessCallback(t, GLU_TESS_END, (GLvoid (*)())end);
    gluTessProperty(t, GLU_TESS_WINDING_RULE, GLU_TESS_WINDING_NONZERO), gluGetTessProperty(t, GLU_TESS_WINDING_RULE, &d), printf("%d", d == GLU_TESS_WINDING_NONZERO), done("gluGetTessProperty");
    gluTessNormal(t, 0, 0, 1);
    gluBeginPolygon(t);
    for (int k = 0; k < 4; ++k) gluTessVertex(t, outer[k], outer[k]);
    gluNextContour(t, GLU_INTERIOR);
    for (int k = 0; k < 3; ++k) gluTessVertex(t, inner[k], inner[k]);
    gluEndPolygon(t);
    printf("%d %d %d", calls[0] > 0, calls[1] > 7, calls[2] == calls[0]), done("gluBeginPolygon, gluNextContour, gluEndPolygon, gluTessNormal");
    gluDeleteTess(t);
}

static void count(void)
{
    static GLubyte p[SIZE * SIZE * 4];
    int n = 0;
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, p);
    for (int k = 0; k < SIZE * SIZE; ++k) n += p[4 * k] > 127;
    printf("%d", (n + 32) / 64);
}

static int curve_begins, curve_vertices, curve_tags;
static void curve_begin(GLenum type, void *data) { curve_begins++; curve_tags += data == tag; (void)type; }
static void curve_vertex(GLfloat *v, void *data) { curve_vertices++; curve_tags += data == tag; (void)v; }

static void nurbs(void)
{
    GLfloat knots[8] = {0, 0, 0, 0, 1, 1, 1, 1}, points[4][4][3], f = -1;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) points[i][j][0] = i / 1.5f - 1, points[i][j][1] = j / 1.5f - 1, points[i][j][2] = 0;
    GLUnurbs *n = gluNewNurbsRenderer();
    gluNurbsProperty(n, GLU_SAMPLING_TOLERANCE, 25), gluGetNurbsProperty(n, GLU_SAMPLING_TOLERANCE, &f), printf("%g", f), done("gluGetNurbsProperty");
    glClear(GL_COLOR_BUFFER_BIT);
    gluBeginSurface(n);
    gluNurbsSurface(n, 8, knots, 8, knots, 12, 3, &points[0][0][0], 4, 4, GL_MAP2_VERTEX_3);
    gluEndSurface(n);
    count(), done("a surface");
    GLfloat all[5][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}}, hole[5][2] = {{.25f, .25f}, {.25f, .75f}, {.75f, .75f}, {.75f, .25f}, {.25f, .25f}};
    glClear(GL_COLOR_BUFFER_BIT);
    gluBeginSurface(n);
    gluNurbsSurface(n, 8, knots, 8, knots, 12, 3, &points[0][0][0], 4, 4, GL_MAP2_VERTEX_3);
    gluBeginTrim(n), gluPwlCurve(n, 5, &all[0][0], 2, GLU_MAP1_TRIM_2), gluEndTrim(n);
    gluBeginTrim(n), gluPwlCurve(n, 5, &hole[0][0], 2, GLU_MAP1_TRIM_2), gluEndTrim(n);
    gluEndSurface(n);
    count(), done("gluBeginTrim, gluPwlCurve, gluEndTrim");
    gluNurbsProperty(n, GLU_NURBS_MODE, GLU_NURBS_TESSELLATOR);
    gluNurbsCallback(n, GLU_NURBS_BEGIN_DATA, (GLvoid (*)())curve_begin), gluNurbsCallback(n, GLU_NURBS_VERTEX_DATA, (GLvoid (*)())curve_vertex);
    gluNurbsCallbackData(n, tag);
    gluBeginSurface(n), gluNurbsSurface(n, 8, knots, 8, knots, 12, 3, &points[0][0][0], 4, 4, GL_MAP2_VERTEX_3), gluEndSurface(n);
    printf("%d %d %d", curve_begins > 0, curve_vertices > 3, curve_tags == curve_begins + curve_vertices), done("gluNurbsCallbackData");
    curve_begins = curve_vertices = curve_tags = 0;
    gluNurbsCallbackDataEXT(n, NULL);
    gluBeginSurface(n), gluNurbsSurface(n, 8, knots, 8, knots, 12, 3, &points[0][0][0], 4, 4, GL_MAP2_VERTEX_3), gluEndSurface(n);
    printf("%d %d", curve_vertices > 3, curve_tags), done("gluNurbsCallbackDataEXT");
    gluDeleteNurbsRenderer(n);
}

static void quadrics(void)
{
    GLUquadric *q = gluNewQuadric();
    GLubyte p[4];
    glEnable(GL_CULL_FACE);
    for (int k = 0; k < 2; ++k) {
        gluQuadricOrientation(q, k ? GLU_INSIDE : GLU_OUTSIDE);
        glClear(GL_COLOR_BUFFER_BIT), gluDisk(q, 0, 1, 16, 2);
        glReadPixels(16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p), printf("%d", p[0] > 127), done(k ? "gluQuadricOrientation, inside" : "gluQuadricOrientation, outside");
    }
    glDisable(GL_CULL_FACE);
    glEnable(GL_LIGHTING), glEnable(GL_LIGHT0);
    glNormal3f(0, 0, -1);
    static const GLenum normals[] = {GLU_NONE, GLU_FLAT, GLU_SMOOTH};
    for (int k = 0; k < 3; ++k) {
        gluQuadricOrientation(q, GLU_OUTSIDE), gluQuadricNormals(q, normals[k]);
        glNormal3f(0, 0, -1), glClear(GL_COLOR_BUFFER_BIT), gluDisk(q, 0, 1, 16, 2);
        glReadPixels(16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p), printf("%d", p[0] > 127), done(k == 0 ? "gluQuadricNormals, none" : k == 1 ? "gluQuadricNormals, flat" : "gluQuadricNormals, smooth");
    }
    glDisable(GL_LIGHTING);
    gluDeleteQuadric(q);
}

static void contexts(void)
{
    CGLContextObj c = CGLGetCurrentContext(), other = NULL;
    CGLPixelFormatObj format = CGLGetPixelFormat(c);
    GLint n = -1, screen = -1;
    GLuint retains = CGLGetPixelFormatRetainCount(format);
    printf("%d", CGLRetainPixelFormat(format) == format), printf(" %d", (int)(CGLGetPixelFormatRetainCount(format) - retains)), done("CGLRetainPixelFormat, CGLGetPixelFormatRetainCount");
    CGLReleasePixelFormat(format), printf("%d", (int)(CGLGetPixelFormatRetainCount(format) - retains)), done("CGLReleasePixelFormat");
    printf("%d", CGLGetVirtualScreen(c, &screen)), printf(" %d", screen), done("CGLGetVirtualScreen");
    printf("%d %d", CGLSetVirtualScreen(c, 0), CGLSetVirtualScreen(c, 99)), done("CGLSetVirtualScreen");
    printf("%d", CGLGetGlobalOption(kCGLGOFormatCacheSize, &n)), printf(" %d", n > 0), done("CGLGetGlobalOption");
    n = 7, printf("%d", CGLSetGlobalOption(kCGLGOFormatCacheSize, &n)), n = 0, CGLGetGlobalOption(kCGLGOFormatCacheSize, &n), printf(" %d", n), done("CGLSetGlobalOption");
    printf("%d", CGLUpdateContext(c)), done("CGLUpdateContext");
    glShadeModel(GL_FLAT), glLineWidth(3), glColor3f(.5f, 0, 0);
    printf("%d", CGLCreateContext(format, NULL, &other)), printf(" %d", CGLCopyContext(c, other, GL_LIGHTING_BIT)), done("CGLCopyContext");
    CGLSetCurrentContext(other);
    GLfloat width = 0;
    glGetIntegerv(GL_SHADE_MODEL, &n), glGetFloatv(GL_LINE_WIDTH, &width), printf("%d %g", n == GL_FLAT, width), done("what was copied");
    CGLSetCurrentContext(c), CGLDestroyContext(other);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    glColor3f(1, 1, 1);
    mipmaps();
    projection();
    tessellation();
    nurbs();
    quadrics();
    contexts();
    offscreen_close();
    return 0;
}
