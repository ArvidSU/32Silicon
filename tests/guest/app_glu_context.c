// sdk: 10.6
// framework: OpenGL
// framework: GLUT
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <OpenGL/glu.h>
#include <OpenGL/gluContext.h>
#include <GLUT/glut.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void glCombinerParameteriNV(GLenum, GLint);
extern void glCombinerParameterfNV(GLenum, GLfloat);
extern void glCombinerParameterivNV(GLenum, const GLint *);
extern void glCombinerParameterfvNV(GLenum, const GLfloat *);
extern void glCombinerInputNV(GLenum, GLenum, GLenum, GLenum, GLenum, GLenum);
extern void glCombinerOutputNV(GLenum, GLenum, GLenum, GLenum, GLenum, GLenum, GLenum, GLboolean, GLboolean, GLboolean);
extern void glFinalCombinerInputNV(GLenum, GLenum, GLenum, GLenum);
extern void glCombinerStageParameterfvNV(GLenum, GLenum, const GLfloat *);
extern void glGetCombinerInputParameterfvNV(GLenum, GLenum, GLenum, GLenum, GLfloat *);
extern void glGetCombinerInputParameterivNV(GLenum, GLenum, GLenum, GLenum, GLint *);
extern void glGetCombinerOutputParameterfvNV(GLenum, GLenum, GLenum, GLfloat *);
extern void glGetCombinerOutputParameterivNV(GLenum, GLenum, GLenum, GLint *);
extern void glGetCombinerStageParameterfvNV(GLenum, GLenum, GLfloat *);
extern void glGetFinalCombinerInputParameterfvNV(GLenum, GLenum, GLfloat *);
extern void glGetFinalCombinerInputParameterivNV(GLenum, GLenum, GLint *);

enum { SIZE = 64 };
static CGLContextObj ctx[2];

static void matrix(const char *name)
{
    printf("%s, context %d is current\n", name, CGLGetCurrentContext() == ctx[0] ? 0 : CGLGetCurrentContext() == ctx[1] ? 1 : -1);
    for (int k = 0; k < 2; ++k) {
        GLdouble m[16];
        CGLSetCurrentContext(ctx[k]);
        glGetDoublev(GL_MODELVIEW_MATRIX, m);
        printf("  context %d:", k);
        for (int i = 0; i < 16; ++i) printf(" %.3f", fabs(m[i]) < 0.0005 ? 0.0 : m[i]);
        printf(" error %x\n", glGetError());
        glLoadIdentity();
    }
    CGLSetCurrentContext(ctx[0]);
}

static void drawn(const char *name)
{
    static unsigned char pixels[SIZE * SIZE][4];
    printf("%s:", name);
    for (int k = 0; k < 2; ++k) {
        int n = 0;
        CGLSetCurrentContext(ctx[k]);
        glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        for (int i = 0; i < SIZE * SIZE; ++i) n += pixels[i][0] > 100;
        printf(" context %d %s", k, n > 500 ? "has it" : n ? "a little" : "empty");
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    printf("\n");
    CGLSetCurrentContext(ctx[0]);
}

static void levels(const char *name, GLint result, GLenum target)
{
    printf("%s: %d", name, (int)result);
    for (int k = 0; k < 2; ++k) {
        CGLSetCurrentContext(ctx[k]);
        printf(" context %d", k);
        for (int l = 0; l < 6; ++l) {
            GLint w = -1;
            glGetTexLevelParameteriv(target, l, GL_TEXTURE_WIDTH, &w);
            printf(" %d", (int)w);
        }
    }
    printf("\n");
    CGLSetCurrentContext(ctx[0]);
}

static void quadric_error(GLenum e) { printf("  quadric error %d\n", (int)(e - GLU_INVALID_ENUM)); }

int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_DEPTH);
    glutInitWindowSize(SIZE, SIZE);
    for (int k = 0; k < 2; ++k) {
        glutCreateWindow("context");
        ctx[k] = CGLGetCurrentContext();
        glViewport(0, 0, SIZE, SIZE);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glColor4f(1, 1, 1, 1);
    }
    CGLSetCurrentContext(ctx[0]);

    GLint view[4] = {0, 0, 64, 64};
    gluPerspectiveCTX(ctx[1], 60, 1.5, 1, 100);
    matrix("perspective");
    gluLookAtCTX(ctx[1], 1, 2, 3, 0, 0, 0, 0, 1, 0);
    matrix("look at");
    gluOrtho2DCTX(ctx[1], 0, 640, 480, 0);
    matrix("ortho");
    gluPickMatrixCTX(ctx[1], 10, 20, 5, 5, view);
    matrix("pick");
    gluPerspectiveCTX(ctx[0], 60, 1.5, 1, 100);
    matrix("perspective of the current one");
    CGLSetCurrentContext(NULL);
    gluOrtho2DCTX(ctx[1], 0, 640, 480, 0);
    matrix("ortho without a current one");

    static unsigned char data[32 * 32 * 4], out[16 * 16 * 4];
    for (int k = 0; k < (int)sizeof(data); ++k) data[k] = (unsigned char)(k / 16);
    GLint r = gluScaleImageCTX(ctx[1], GL_RGBA, 32, 32, GL_UNSIGNED_BYTE, data, 16, 16, GL_UNSIGNED_BYTE, out);
    printf("scale %d: %d %d %d\n", (int)r, out[0], out[100], out[1023]);
    r = gluScaleImageCTX(ctx[1], 1, 32, 32, GL_UNSIGNED_BYTE, data, 16, 16, GL_UNSIGNED_BYTE, out);
    printf("scale of an unknown format %s\n", (const char *)gluErrorString((GLenum)r));
    levels("mipmaps 2", gluBuild2DMipmapsCTX(ctx[1], GL_TEXTURE_2D, GL_RGBA, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, data), GL_TEXTURE_2D);
    levels("mipmaps 3", gluBuild3DMipmapsCTX(ctx[1], GL_TEXTURE_3D, GL_RGBA, 8, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, data), GL_TEXTURE_3D);
    levels("levels 1", gluBuild1DMipmapLevelsCTX(ctx[0], GL_TEXTURE_1D, GL_RGBA, 16, GL_RGBA, GL_UNSIGNED_BYTE, 1, 2, 3, data), GL_TEXTURE_1D);
    levels("levels 2", gluBuild2DMipmapLevelsCTX(ctx[0], GL_TEXTURE_2D, GL_RGBA, 16, 16, GL_RGBA, GL_UNSIGNED_BYTE, 1, 2, 3, data), GL_TEXTURE_2D);
    levels("levels 3", gluBuild3DMipmapLevelsCTX(ctx[0], GL_TEXTURE_3D, GL_RGBA, 8, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, 1, 1, 2, data), GL_TEXTURE_3D);

    GLUquadric *q = gluNewQuadricCTX(ctx[1]), *plain = gluNewQuadric();
    gluSphere(q, 0.9, 16, 16);
    drawn("sphere");
    gluDisk(q, 0, 0.9, 16, 2);
    drawn("disk");
    gluPartialDisk(q, 0, 0.9, 16, 2, 0, 270);
    drawn("partial disk");
    gluCylinder(q, 0.9, 0.5, 0.5, 16, 2);
    drawn("cylinder");
    gluSphere(plain, 0.9, 16, 16);
    drawn("sphere of a plain quadric");
    CGLSetCurrentContext(ctx[1]);
    gluSphere(plain, 0.9, 16, 16);
    drawn("the same with the other current");
    gluQuadricCallback(q, GLU_ERROR, (GLvoid (*)())quadric_error);
    gluSphere(q, -1, 16, 16);
    gluDeleteQuadric(q);
    gluDeleteQuadric(plain);

    GLUnurbs *nurbs = gluNewNurbsRendererCTX(ctx[1]);
    GLfloat points[2][2][3] = {{{-0.9f, -0.9f, 0}, {-0.9f, 0.9f, 0}}, {{0.9f, -0.9f, 0}, {0.9f, 0.9f, 0}}}, knots[4] = {0, 0, 1, 1};
    GLfloat projection[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    gluNurbsProperty(nurbs, GLU_AUTO_LOAD_MATRIX, GL_FALSE);
    gluLoadSamplingMatrices(nurbs, projection, projection, view);
    gluBeginSurface(nurbs);
    gluNurbsSurface(nurbs, 4, knots, 4, knots, 6, 3, &points[0][0][0], 2, 2, GL_MAP2_VERTEX_3);
    gluEndSurface(nurbs);
    drawn("surface");
    gluDeleteNurbsRenderer(nurbs);

    GLfloat f[4] = {7, 7, 7, 7};
    GLint i[4] = {7, 7, 7, 7};
    printf("combiners in the extensions %d\n", strstr((const char *)glGetString(GL_EXTENSIONS), "GL_NV_register_combiners") != NULL);
    glGetError();
    glCombinerParameteriNV(0x854E, 1);
    glCombinerParameterfNV(0x854E, 1);
    glCombinerParameterivNV(0x854E, i);
    glCombinerParameterfvNV(0x854E, f);
    glCombinerInputNV(0x8550, GL_RGB, 0x8523, GL_TEXTURE, 0x8536, GL_RGB);
    glCombinerOutputNV(0x8550, GL_RGB, 0x852E, 0x8530, 0x8530, GL_NONE, GL_NONE, 0, 0, 0);
    glFinalCombinerInputNV(0x8523, 0x852E, 0x8536, GL_RGB);
    glCombinerStageParameterfvNV(0x8550, 0x852A, f);
    glGetCombinerInputParameterfvNV(0x8550, GL_RGB, 0x8523, 0x8542, f);
    glGetCombinerInputParameterivNV(0x8550, GL_RGB, 0x8523, 0x8542, i);
    glGetCombinerOutputParameterfvNV(0x8550, GL_RGB, 0x8545, f);
    glGetCombinerOutputParameterivNV(0x8550, GL_RGB, 0x8545, i);
    glGetCombinerStageParameterfvNV(0x8550, 0x852A, f);
    glGetFinalCombinerInputParameterfvNV(0x8523, 0x8542, f);
    glGetFinalCombinerInputParameterivNV(0x8523, 0x8542, i);
    printf("combiners: %.0f %d error %x\n", f[0], (int)i[0], glGetError());
    return 0;
}
