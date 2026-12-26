// sdk: 10.6
// Every typed variant that gives a position: vertices, rectangles, raster positions and evaluators, called directly and from a display list.
#include "gl_offscreen.h"

static GLfloat values[256];

static int capture(GLfloat *to)
{
    int n = glRenderMode(GL_RENDER);
    if (n > 64) n = 64;
    if (n > 0) memcpy(to, values, sizeof(GLfloat) * n);
    glRenderMode(GL_FEEDBACK);
    return n;
}

static void show(const char *name, int n, const GLfloat *a, int compiled, int m, const GLfloat *b)
{
    printf("%s", name);
    for (int k = 0; k < n; ++k) {
        if (a[k] == GL_POINT_TOKEN) printf(" point");
        else if (a[k] == GL_POLYGON_TOKEN) printf(" polygon");
        else if (a[k] == GL_LINE_TOKEN || a[k] == GL_LINE_RESET_TOKEN) printf(" line");
        else printf(" %.2f", a[k] == 0 ? 0 : a[k]);
    }
    if (compiled) printf(" COMPILING DRAWS");
    if (m != n || memcmp(a, b, sizeof(GLfloat) * n)) {
        printf(" FROM A LIST");
        for (int k = 0; k < m; ++k) printf(" %.2f", b[k]);
    }
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

#define DRAWN(name, ...)                                                                                               \
    do {                                                                                                               \
        GLfloat a[64], b[64], c[64];                                                                                   \
        __VA_ARGS__;                                                                                                   \
        int n = capture(a);                                                                                            \
        glNewList(1, GL_COMPILE);                                                                                      \
        __VA_ARGS__;                                                                                                   \
        glEndList();                                                                                                   \
        int compiled = capture(b);                                                                                     \
        glCallList(1);                                                                                                 \
        int m = capture(c);                                                                                            \
        show(name, n, a, compiled, m, c);                                                                              \
    } while (0)

#define VERTEX(name, ...) DRAWN(#name, glBegin(GL_POINTS); name(__VA_ARGS__); glEnd())
#define SHAPE(name, ...) DRAWN(#name, name(__VA_ARGS__))
#define EVAL(name, ...) DRAWN(#name, glBegin(GL_POINTS); name(__VA_ARGS__); glEnd())

static void raster(GLfloat *v)
{
    glGetFloatv(GL_CURRENT_RASTER_POSITION, v);
    GLboolean valid = 0;
    glGetBooleanv(GL_CURRENT_RASTER_POSITION_VALID, &valid);
    v[4] = valid;
    v[5] = 0;
    glGetFloatv(GL_CURRENT_RASTER_DISTANCE, &v[5]);
}

#define RASTER(name, ...)                                                                                              \
    do {                                                                                                               \
        GLfloat a[6], b[6], c[6], d[6];                                                                                \
        glRasterPos2f(1, 1);                                                                                           \
        raster(d);                                                                                                     \
        name(__VA_ARGS__);                                                                                             \
        raster(a);                                                                                                     \
        glRasterPos2f(1, 1);                                                                                           \
        glNewList(1, GL_COMPILE);                                                                                      \
        name(__VA_ARGS__);                                                                                             \
        glEndList();                                                                                                   \
        raster(b);                                                                                                     \
        glCallList(1);                                                                                                 \
        raster(c);                                                                                                     \
        show(#name, 6, a, memcmp(b, d, sizeof(b)), 6, c);                                                              \
    } while (0)

int main(void)
{
    printf("context %d\n", offscreen_open(64, 64, 0, 0));
    glFeedbackBuffer(256, GL_3D_COLOR, values);
    glMatrixMode(GL_PROJECTION);
    glOrtho(0, 64, 0, 64, -32, 32);
    glMatrixMode(GL_MODELVIEW);
    glRenderMode(GL_FEEDBACK);

    VERTEX(glVertex2s, 9, 20);
    VERTEX(glVertex2sv, (GLshort[]){9, 20});
    VERTEX(glVertex2i, 9, 20);
    VERTEX(glVertex2iv, (GLint[]){9, 20});
    VERTEX(glVertex2f, 9.5f, 20.25f);
    VERTEX(glVertex2fv, (GLfloat[]){9.5f, 20.25f});
    VERTEX(glVertex2d, 9.5, 20.25);
    VERTEX(glVertex2dv, (GLdouble[]){9.5, 20.25});
    VERTEX(glVertex3s, 9, 20, 4);
    VERTEX(glVertex3sv, (GLshort[]){9, 20, 4});
    VERTEX(glVertex3i, 9, 20, 4);
    VERTEX(glVertex3iv, (GLint[]){9, 20, 4});
    VERTEX(glVertex3f, 9.5f, 20.25f, 4.5f);
    VERTEX(glVertex3fv, (GLfloat[]){9.5f, 20.25f, 4.5f});
    VERTEX(glVertex3d, 9.5, 20.25, 4.5);
    VERTEX(glVertex3dv, (GLdouble[]){9.5, 20.25, 4.5});
    VERTEX(glVertex4s, 9, 20, 4, 2);
    VERTEX(glVertex4sv, (GLshort[]){9, 20, 4, 2});
    VERTEX(glVertex4i, 9, 20, 4, 2);
    VERTEX(glVertex4iv, (GLint[]){9, 20, 4, 2});
    VERTEX(glVertex4f, 9.5f, 20.25f, 4.5f, 2.5f);
    VERTEX(glVertex4fv, (GLfloat[]){9.5f, 20.25f, 4.5f, 2.5f});
    VERTEX(glVertex4d, 9.5, 20.25, 4.5, 2.5);
    VERTEX(glVertex4dv, (GLdouble[]){9.5, 20.25, 4.5, 2.5});
    SHAPE(glRects, 9, 20, 30, 40);
    SHAPE(glRectsv, (GLshort[]){9, 20}, (GLshort[]){30, 40});
    SHAPE(glRecti, 9, 20, 30, 40);
    SHAPE(glRectiv, (GLint[]){9, 20}, (GLint[]){30, 40});
    SHAPE(glRectf, 9.5f, 20.25f, 30, 40);
    SHAPE(glRectfv, (GLfloat[]){9.5f, 20.25f}, (GLfloat[]){30, 40});
    SHAPE(glRectd, 9.5, 20.25, 30, 40);
    SHAPE(glRectdv, (GLdouble[]){9.5, 20.25}, (GLdouble[]){30, 40});
    glRenderMode(GL_RENDER);
    RASTER(glRasterPos2s, 9, 20);
    RASTER(glRasterPos2sv, (GLshort[]){9, 20});
    RASTER(glRasterPos2i, 9, 20);
    RASTER(glRasterPos2iv, (GLint[]){9, 20});
    RASTER(glRasterPos2f, 9.5f, 20.25f);
    RASTER(glRasterPos2fv, (GLfloat[]){9.5f, 20.25f});
    RASTER(glRasterPos2d, 9.5, 20.25);
    RASTER(glRasterPos2dv, (GLdouble[]){9.5, 20.25});
    RASTER(glRasterPos3s, 9, 20, 4);
    RASTER(glRasterPos3sv, (GLshort[]){9, 20, 4});
    RASTER(glRasterPos3i, 9, 20, 4);
    RASTER(glRasterPos3iv, (GLint[]){9, 20, 4});
    RASTER(glRasterPos3f, 9.5f, 20.25f, 4.5f);
    RASTER(glRasterPos3fv, (GLfloat[]){9.5f, 20.25f, 4.5f});
    RASTER(glRasterPos3d, 9.5, 20.25, 4.5);
    RASTER(glRasterPos3dv, (GLdouble[]){9.5, 20.25, 4.5});
    RASTER(glRasterPos4s, 9, 20, 4, 2);
    RASTER(glRasterPos4sv, (GLshort[]){9, 20, 4, 2});
    RASTER(glRasterPos4i, 9, 20, 4, 2);
    RASTER(glRasterPos4iv, (GLint[]){9, 20, 4, 2});
    RASTER(glRasterPos4f, 9.5f, 20.25f, 4.5f, 2.5f);
    RASTER(glRasterPos4fv, (GLfloat[]){9.5f, 20.25f, 4.5f, 2.5f});
    RASTER(glRasterPos4d, 9.5, 20.25, 4.5, 2.5);
    RASTER(glRasterPos4dv, (GLdouble[]){9.5, 20.25, 4.5, 2.5});
    RASTER(glWindowPos2s, 9, 20);
    RASTER(glWindowPos2sv, (GLshort[]){9, 20});
    RASTER(glWindowPos2i, 9, 20);
    RASTER(glWindowPos2iv, (GLint[]){9, 20});
    RASTER(glWindowPos2f, 9.5f, 20.25f);
    RASTER(glWindowPos2fv, (GLfloat[]){9.5f, 20.25f});
    RASTER(glWindowPos2d, 9.5, 20.25);
    RASTER(glWindowPos2dv, (GLdouble[]){9.5, 20.25});
    RASTER(glWindowPos3s, 9, 20, 4);
    RASTER(glWindowPos3sv, (GLshort[]){9, 20, 4});
    RASTER(glWindowPos3i, 9, 20, 4);
    RASTER(glWindowPos3iv, (GLint[]){9, 20, 4});
    RASTER(glWindowPos3f, 9.5f, 20.25f, 4.5f);
    RASTER(glWindowPos3fv, (GLfloat[]){9.5f, 20.25f, 4.5f});
    RASTER(glWindowPos3d, 9.5, 20.25, 4.5);
    RASTER(glWindowPos3dv, (GLdouble[]){9.5, 20.25, 4.5});
    RASTER(glWindowPos2sARB, 9, 20);
    RASTER(glWindowPos2svARB, (GLshort[]){9, 20});
    RASTER(glWindowPos2iARB, 9, 20);
    RASTER(glWindowPos2ivARB, (GLint[]){9, 20});
    RASTER(glWindowPos2fARB, 9.5f, 20.25f);
    RASTER(glWindowPos2fvARB, (GLfloat[]){9.5f, 20.25f});
    RASTER(glWindowPos2dARB, 9.5, 20.25);
    RASTER(glWindowPos2dvARB, (GLdouble[]){9.5, 20.25});
    RASTER(glWindowPos3sARB, 9, 20, 4);
    RASTER(glWindowPos3svARB, (GLshort[]){9, 20, 4});
    RASTER(glWindowPos3iARB, 9, 20, 4);
    RASTER(glWindowPos3ivARB, (GLint[]){9, 20, 4});
    RASTER(glWindowPos3fARB, 9.5f, 20.25f, 4.5f);
    RASTER(glWindowPos3fvARB, (GLfloat[]){9.5f, 20.25f, 4.5f});
    RASTER(glWindowPos3dARB, 9.5, 20.25, 4.5);
    RASTER(glWindowPos3dvARB, (GLdouble[]){9.5, 20.25, 4.5});
    RASTER(glWindowPos3f, 5, 6, 7);
    RASTER(glWindowPos3f, -5, 6, -7);
    RASTER(glRasterPos2i, -5, 6);
    glRenderMode(GL_FEEDBACK);

    static const GLdouble line[] = {0, 0, 0, 99, 30, 60, 5, 99};
    static const GLdouble patch[] = {0, 0, 0, 40, 0, 4, 0, 40, 0, 40, 40, 8};
    static const GLfloat linef[] = {0, 0, 0, 30, 60, 5}, colors[] = {1, 0, 0, 1, 0, 1, 0, 0};
    static const GLfloat patchf[] = {0, 0, 0, 40, 0, 4, 0, 40, 0, 40, 40, 8};
    for (int doubles = 0; doubles < 2; ++doubles) {
        if (doubles) {
            glMap1d(GL_MAP1_VERTEX_3, 0, 2, 4, 2, line);
            glMap2d(GL_MAP2_VERTEX_3, 0, 2, 3, 2, 0, 4, 6, 2, patch);
        } else {
            glMap1f(GL_MAP1_VERTEX_3, 0, 2, 3, 2, linef);
            glMap2f(GL_MAP2_VERTEX_3, 0, 2, 3, 2, 0, 4, 6, 2, patchf);
        }
        glMap1f(GL_MAP1_COLOR_4, 0, 2, 4, 2, colors);
        glEnable(GL_MAP1_VERTEX_3);
        glEnable(GL_MAP1_COLOR_4);
        printf("one dimension, doubles %d\n", doubles);
        EVAL(glEvalCoord1d, 0.5);
        EVAL(glEvalCoord1dv, (GLdouble[]){0.5});
        EVAL(glEvalCoord1f, 0.5f);
        EVAL(glEvalCoord1fv, (GLfloat[]){0.5f});
        if (doubles) SHAPE(glMapGrid1d, 4, 0, 2);
        else SHAPE(glMapGrid1f, 4, 0, 2);
        EVAL(glEvalPoint1, 1);
        SHAPE(glEvalMesh1, GL_POINT, 1, 3);
        SHAPE(glEvalMesh1, GL_LINE, 1, 3);
        glDisable(GL_MAP1_VERTEX_3);
        glDisable(GL_MAP1_COLOR_4);
        glEnable(GL_MAP2_VERTEX_3);
        printf("two dimensions, doubles %d\n", doubles);
        EVAL(glEvalCoord2d, 0.5, 1);
        EVAL(glEvalCoord2dv, (GLdouble[]){0.5, 1});
        EVAL(glEvalCoord2f, 0.5f, 1);
        EVAL(glEvalCoord2fv, (GLfloat[]){0.5f, 1});
        if (doubles) SHAPE(glMapGrid2d, 4, 0, 2, 2, 0, 4);
        else SHAPE(glMapGrid2f, 4, 0, 2, 2, 0, 4);
        EVAL(glEvalPoint2, 1, 1);
        SHAPE(glEvalMesh2, GL_POINT, 1, 2, 0, 1);
        SHAPE(glEvalMesh2, GL_LINE, 1, 2, 0, 0);
        SHAPE(glEvalMesh2, GL_FILL, 1, 2, 0, 1);
        glDisable(GL_MAP2_VERTEX_3);
    }
    GLdouble back[12] = {0};
    GLfloat backf[8] = {0};
    GLint order[2] = {0};
    glGetMapdv(GL_MAP2_VERTEX_3, GL_COEFF, back);
    printf("glGetMapdv %.0f %.0f %.0f %.0f", back[3], back[5], back[7], back[11]);
    glGetMapdv(GL_MAP2_VERTEX_3, GL_DOMAIN, back);
    printf(" domain %.0f %.0f %.0f %.0f\n", back[0], back[1], back[2], back[3]);
    glGetMapfv(GL_MAP1_COLOR_4, GL_COEFF, backf);
    glGetMapiv(GL_MAP2_VERTEX_3, GL_ORDER, order);
    printf("glGetMapfv %.0f %.0f order %d %d error %x\n", backf[0], backf[5], order[0], order[1], glGetError());
    glRenderMode(GL_RENDER);
    offscreen_close();
    return 0;
}
