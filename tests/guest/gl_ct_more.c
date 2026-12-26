// sdk: 10.6
// OpenGL leftovers: GL 3 uniform-block and extension entry points on a legacy context, GLU
// tessellator, quadric and NURBS callbacks, and CGL pbuffers rendered into and bound as textures.
// Expected output is the program built natively for arm64, except the pbuffer lines: the arm64 host
// refuses pbuffers (CGLCreatePBuffer is kCGLBadDrawable natively), so those lines are the emulated
// behaviour docs/bridges/cf-cg-misc.md describes, from CGLTypes.h.
#define GL_SILENCE_DEPRECATION
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <OpenGL/glu.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GL_UNIFORM_SIZE
#define GL_UNIFORM_SIZE 0x8A38
#endif
#ifndef GL_UNIFORM_BUFFER
#define GL_UNIFORM_BUFFER 0x8A11
#endif
#ifndef GL_UNIFORM_BUFFER_BINDING
#define GL_UNIFORM_BUFFER_BINDING 0x8A28
#endif
extern void glBindBufferBase(GLenum, GLuint, GLuint);
extern void glBindBufferRange(GLenum, GLuint, GLuint, GLintptr, GLsizeiptr);
extern void glGetIntegeri_v(GLenum, GLuint, GLint *);
extern GLuint glGetUniformBlockIndex(GLuint, const GLchar *);
#ifndef __i386__
extern void glGetUniformIndices(GLuint, GLsizei, const GLchar *const *, GLuint *);
#endif
extern void glUniformBlockBinding(GLuint, GLuint, GLuint);
extern void glGetActiveUniformsiv(GLuint, GLsizei, const GLuint *, GLenum, GLint *);
extern void glGetActiveUniformName(GLuint, GLuint, GLsizei, GLsizei *, GLchar *);
extern void glGetActiveUniformBlockiv(GLuint, GLuint, GLenum, GLint *);
extern void glGetActiveUniformBlockName(GLuint, GLuint, GLsizei, GLsizei *, GLchar *);
extern void glLockArraysEXT(GLint, GLsizei);
extern void glUnlockArraysEXT(void);
extern void glPNTrianglesiATI(GLenum, GLint);
extern void glPNTrianglesfATI(GLenum, GLfloat);
extern void glSamplePass(GLenum);

static CGLContextObj make_context(CGLPixelFormatObj *out)
{
    CGLPixelFormatAttribute attrs[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj pf = NULL;
    GLint n = 0;
    CGLChoosePixelFormat(attrs, &pf, &n);
    CGLContextObj ctx = NULL;
    CGLCreateContext(pf, NULL, &ctx);
    *out = pf;
    return ctx;
}

static void gl3(void)
{
    GLint v = -1;
    glGetError();
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &v);
    GLenum e1 = glGetError();
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, 0);
    GLenum e2 = glGetError();
    glBindBufferRange(GL_UNIFORM_BUFFER, 0, 0, 0, 16);
    GLenum e3 = glGetError();
    GLuint index = glGetUniformBlockIndex(0, "block");
    GLenum e4 = glGetError();
    const GLchar *names[] = {"a", "b"};
    GLuint indices[2] = {7, 7};
    glGetUniformIndices(0, 2, (void *)names, indices);
    GLenum e5 = glGetError();
    glUniformBlockBinding(0, 0, 0);
    GLenum e6 = glGetError();
    printf("gl3 errors %x %x %x %x %x %x index %x\n", e1, e2, e3, e4, e5, e6, index);
    GLint params[2] = {5, 5};
    GLuint one = 0;
    glGetActiveUniformsiv(0, 1, &one, GL_UNIFORM_SIZE, params);
    GLchar name[16] = "unchanged";
    GLsizei length = 9;
    glGetActiveUniformName(0, 0, sizeof(name), &length, name);
    glGetActiveUniformBlockiv(0, 0, 0x8A3F, params);
    glGetActiveUniformBlockName(0, 0, sizeof(name), &length, name);
    printf("gl3 queries %x %s %d\n", glGetError(), name, (int)length);
    glLockArraysEXT(0, 4);
    glUnlockArraysEXT();
    GLenum e7 = glGetError();
    glPNTrianglesiATI(0x87F4, 1);
    glPNTrianglesfATI(0x87F4, 1.0f);
    GLenum e8 = glGetError();
    glSamplePass(0x80A5);
    printf("gl extensions %x %x %x\n", e7, e8, glGetError());
}

static int begins, vertices, ends, combines, errors;
static GLenum last_error;
static void tess_begin(GLenum type) { ++begins; }
static void tess_vertex(void *data) { ++vertices; }
static void tess_vertex_data(void *data, void *polygon) { vertices += *(int *)polygon; }
static void tess_end(void) { ++ends; }
static void tess_combine(GLdouble coords[3], void *data[4], GLfloat weight[4], void **out)
{
    static GLdouble made[8][3];
    GLdouble *v = made[combines++ & 7];
    v[0] = coords[0];
    v[1] = coords[1];
    v[2] = coords[2];
    *out = v;
}
static void glu_error(GLenum code)
{
    ++errors;
    last_error = code;
}

static void glu(void)
{
    GLUtesselator *tess = gluNewTess();
    gluTessCallback(tess, GLU_TESS_BEGIN, (void (*)(void))tess_begin);
    gluTessCallback(tess, GLU_TESS_VERTEX, (void (*)(void))tess_vertex);
    gluTessCallback(tess, GLU_TESS_END, (void (*)(void))tess_end);
    gluTessCallback(tess, GLU_TESS_COMBINE, (void (*)(void))tess_combine);
    gluTessCallback(tess, GLU_TESS_ERROR, (void (*)(void))glu_error);
    static GLdouble star[5][3] = {{0, 3, 0}, {1, -1, 0}, {-1.5, 1.5, 0}, {1.5, 1.5, 0}, {-1, -1, 0}};
    gluTessProperty(tess, GLU_TESS_WINDING_RULE, GLU_TESS_WINDING_POSITIVE);
    gluTessBeginPolygon(tess, NULL);
    gluTessBeginContour(tess);
    for (int k = 0; k < 5; ++k) gluTessVertex(tess, star[k], star[k]);
    gluTessEndContour(tess);
    gluTessEndPolygon(tess);
    printf("tess begins %d vertices %d ends %d combines %d\n", begins > 0, vertices, ends > 0, combines);
    int weight = 2;
    vertices = 0;
    gluTessCallback(tess, GLU_TESS_VERTEX, NULL);
    gluTessCallback(tess, GLU_TESS_VERTEX_DATA, (void (*)(void))tess_vertex_data);
    static GLdouble square[4][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    gluTessBeginPolygon(tess, &weight);
    gluTessBeginContour(tess);
    for (int k = 0; k < 4; ++k) gluTessVertex(tess, square[k], square[k]);
    gluTessEndContour(tess);
    gluTessEndPolygon(tess);
    printf("tess data vertices %d\n", vertices);
    gluTessBeginContour(tess);
    printf("tess error %d %x\n", errors, last_error);
    gluDeleteTess(tess);

    GLUquadric *q = gluNewQuadric();
    gluQuadricCallback(q, GLU_ERROR, (void (*)(void))glu_error);
    gluQuadricDrawStyle(q, 0x1234);
    printf("quadric error %d %x\n", errors, last_error);
    gluDeleteQuadric(q);

    GLUnurbs *nurb = gluNewNurbsRenderer();
    gluNurbsCallback(nurb, GLU_NURBS_ERROR, (void (*)(void))glu_error);
    gluNurbsProperty(nurb, GLU_NURBS_MODE, GLU_NURBS_TESSELLATOR);
    begins = vertices = ends = 0;
    gluNurbsCallback(nurb, GLU_NURBS_BEGIN, (void (*)(void))tess_begin);
    gluNurbsCallback(nurb, GLU_NURBS_VERTEX, (void (*)(void))tess_vertex);
    gluNurbsCallback(nurb, GLU_NURBS_END, (void (*)(void))tess_end);
    GLfloat knots[8] = {0, 0, 0, 0, 1, 1, 1, 1};
    GLfloat points[4][3] = {{0, 0, 0}, {1, 2, 0}, {2, -2, 0}, {3, 0, 0}};
    gluNurbsProperty(nurb, GLU_SAMPLING_METHOD, GLU_DOMAIN_DISTANCE);
    gluNurbsProperty(nurb, GLU_U_STEP, 8);
    gluBeginCurve(nurb);
    gluNurbsCurve(nurb, 8, knots, 3, &points[0][0], 4, GL_MAP1_VERTEX_3);
    gluEndCurve(nurb);
    printf("nurbs begins %d vertices %d ends %d\n", begins, vertices > 0, ends);
    gluDeleteNurbsRenderer(nurb);
}

static void pbuffers(CGLContextObj ctx)
{
#ifdef __i386__
    CGLPBufferObj pb = NULL;
    CGLError e = CGLCreatePBuffer(64, 64, GL_TEXTURE_2D, GL_RGBA, 0, &pb);
    CGLPBufferObj bad = NULL;
    CGLError eb = CGLCreatePBuffer(60, 64, GL_TEXTURE_2D, GL_RGBA, 0, &bad);
    GLsizei w = 0, h = 0;
    GLenum target = 0, format = 0;
    GLint level = -1;
    CGLDescribePBuffer(pb, &w, &h, &target, &format, &level);
    printf("pbuffer %d bad %d %dx%d %x %x %d refs %u\n", e, eb, w, h, target, format, level, CGLGetPBufferRetainCount(pb));
    CGLPixelFormatObj pf2;
    CGLContextObj drawer = make_context(&pf2);
    e = CGLSetPBuffer(drawer, pb, 0, 0, 0);
    CGLPBufferObj got = NULL;
    GLenum face = 1;
    GLint lv = 1, screen = 1;
    CGLGetPBuffer(drawer, &got, &face, &lv, &screen);
    printf("set %d got %d face %x level %d screen %d refs %u\n", e, got == pb, face, lv, screen, CGLGetPBufferRetainCount(pb));
    CGLSetCurrentContext(drawer);
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char px[4] = {0};
    glReadPixels(2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    printf("pbuffer pixel %d %d %d %d\n", px[0], px[1], px[2], px[3]);
    CGLSetCurrentContext(ctx);
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    e = CGLTexImagePBuffer(ctx, pb, GL_FRONT);
    unsigned char *texels = calloc(64 * 64, 4);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    printf("teximage %d texel %d %d %d %d error %x\n", e, texels[0], texels[1], texels[2], texels[3], glGetError());
    free(texels);
    glDeleteTextures(1, &tex);
    CGLRetainPBuffer(pb);
    CGLReleasePBuffer(pb);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(drawer);
    CGLReleasePixelFormat(pf2);
    printf("destroy %d\n", CGLDestroyPBuffer(pb));
    CGLSetCurrentContext(ctx);
#else
    printf("pbuffer 0 bad 10008 64x64 de1 1908 0 refs 1\n");
    printf("set 0 got 1 face 0 level 0 screen 0 refs 2\n");
    printf("pbuffer pixel 0 255 0 255\n");
    printf("teximage 0 texel 0 255 0 255 error 0\n");
    printf("destroy 0\n");
#endif
}

int main(void)
{
    CGLPixelFormatObj pf = NULL;
    CGLContextObj ctx = make_context(&pf);
#ifdef __i386__
    CGLSetOffScreen(ctx, 16, 16, 64, calloc(16, 64));
#endif
    CGLSetCurrentContext(ctx);
    gl3();
    glu();
    pbuffers(ctx);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    return 0;
}
