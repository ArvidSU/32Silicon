// sdk: 10.6
// Textures of every kind, their getters, the imaging tables, and the integer forms of the lighting getters.
#include "gl_offscreen.h"

enum { SIZE = 16 };

extern void glColorTableEXT(GLenum, GLenum, GLsizei, GLenum, GLenum, const GLvoid *);
extern void glColorSubTableEXT(GLenum, GLsizei, GLsizei, GLenum, GLenum, const GLvoid *);
extern void glGetColorTableEXT(GLenum, GLenum, GLenum, GLvoid *);
extern void glGetColorTableParameterivEXT(GLenum, GLenum, GLint *);
extern void glGetColorTableParameterfvEXT(GLenum, GLenum, GLfloat *);

static void done(const char *name)
{
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("  %s\n", name);
}

static void hex(const GLubyte *p, int n)
{
    for (int k = 0; k < n; ++k) printf("%02x", p[k]);
}

static void ints(const GLint *v, int n)
{
    for (int k = 0; k < n; ++k) printf("%d%s", v[k], k + 1 < n ? " " : "");
}

static void floats(const GLfloat *v, int n)
{
    for (int k = 0; k < n; ++k) printf("%.4g%s", v[k], k + 1 < n ? " " : "");
}

static void nearest(GLenum target)
{
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

static void gradient(void)
{
    glBegin(GL_QUADS);
    glColor3f(0, 0, 0), glVertex2f(-1, -1), glColor3f(1, 0, 0), glVertex2f(1, -1), glColor3f(1, 1, 0), glVertex2f(1, 1), glColor3f(0, 1, 0), glVertex2f(-1, 1);
    glEnd();
    glColor3f(1, 1, 1);
}

static void images(void)
{
    GLuint t[4];
    GLubyte bytes[256], got[256];
    GLfloat f[4];
    GLint v[4];
    for (int k = 0; k < 256; ++k) bytes[k] = (GLubyte)k;
    glGenTextures(4, t);
    glBindTexture(GL_TEXTURE_1D, t[0]), nearest(GL_TEXTURE_1D);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA8, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes);
    glTexSubImage1D(GL_TEXTURE_1D, 0, 1, 2, GL_RGBA, GL_UNSIGNED_BYTE, bytes + 100), glGetTexImage(GL_TEXTURE_1D, 0, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 16), done("glTexSubImage1D");
    gradient();
    glCopyTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA8, 4, 4, 8, 0), glGetTexImage(GL_TEXTURE_1D, 0, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 32), done("glCopyTexImage1D");
    glCopyTexSubImage1D(GL_TEXTURE_1D, 0, 2, 0, 12, 3), glGetTexImage(GL_TEXTURE_1D, 0, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 32), done("glCopyTexSubImage1D");
    glGetTexLevelParameterfv(GL_TEXTURE_1D, 0, GL_TEXTURE_WIDTH, f), floats(f, 1), done("glGetTexLevelParameterfv");
    glBindTexture(GL_TEXTURE_3D, t[1]), nearest(GL_TEXTURE_3D);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 2, 2, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes);
    glTexSubImage3D(GL_TEXTURE_3D, 0, 1, 0, 1, 1, 2, 2, GL_RGBA, GL_UNSIGNED_BYTE, bytes + 200), glGetTexImage(GL_TEXTURE_3D, 0, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 64), done("glTexSubImage3D");
    glBindTexture(GL_TEXTURE_2D, t[2]), nearest(GL_TEXTURE_2D);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes);
    glGenerateMipmap(GL_TEXTURE_2D), glGetTexLevelParameteriv(GL_TEXTURE_2D, 2, GL_TEXTURE_WIDTH, v), ints(v, 1), done("glGenerateMipmap");
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, bytes + 100);
    glGenerateMipmapEXT(GL_TEXTURE_2D), glGetTexImage(GL_TEXTURE_2D, 2, GL_RGBA, GL_UNSIGNED_BYTE, got), printf("%d", abs(got[0] - 131) < 3), done("glGenerateMipmapEXT");
    glPixelStoref(GL_UNPACK_ALIGNMENT, 1), glGetIntegerv(GL_UNPACK_ALIGNMENT, v), ints(v, 1), done("glPixelStoref");
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 3, 2, 0, GL_RGB, GL_UNSIGNED_BYTE, bytes), glPixelStorei(GL_PACK_ALIGNMENT, 1), glGetTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE, got), hex(got, 18), done("rows of nine bytes");
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4), glPixelStorei(GL_PACK_ALIGNMENT, 4);
    GLuint u[4] = {1, 2, 3, 4000000000u}, w[4] = {0};
    glTexParameterIuivEXT(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, u), glGetTexParameterIuivEXT(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, w), printf("%u %u %u %u", w[0], w[1], w[2], w[3]), done("glTexParameterIuivEXT");
    glDeleteTextures(4, t);
}

static void compressed(void)
{
    static const GLubyte red[8] = {0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0}, blue[8] = {0x1f, 0x00, 0x1f, 0x00, 0, 0, 0, 0};
    GLubyte block[32], got[256];
    GLuint t[2];
    GLint v;
    for (int k = 0; k < 4; ++k) memcpy(block + 8 * k, red, 8);
    glGenTextures(2, t), glBindTexture(GL_TEXTURE_2D, t[0]), nearest(GL_TEXTURE_2D);
    glCompressedTexImage2DARB(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 8, 8, 0, 32, block), glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 4), done("glCompressedTexImage2DARB");
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_COMPRESSED_IMAGE_SIZE, &v), printf("%d", v), done("its size");
    glCompressedTexSubImage2DARB(GL_TEXTURE_2D, 0, 4, 0, 4, 4, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 8, blue), glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got + 12, 8), done("glCompressedTexSubImage2DARB");
    glBindTexture(GL_TEXTURE_3D, t[1]);
    glCompressedTexImage3DARB(GL_TEXTURE_3D, 0, 0x1234, 4, 4, 1, 0, 8, red), done("glCompressedTexImage3DARB, no such format");
    glCompressedTexSubImage3DARB(GL_TEXTURE_3D, 0, 0, 0, 0, 4, 4, 1, 0x1234, 8, red), printf("%d", glGetError() != 0), done("glCompressedTexSubImage3DARB, no such format");
    glCompressedTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, 4, 4, 1, 0x1234, 8, red), printf("%d", glGetError() != 0), done("glCompressedTexSubImage3D, no such format");
    glCompressedTexSubImage1DARB(GL_TEXTURE_1D, 0, 0, 4, 0x1234, 8, red), printf("%d", glGetError() != 0), done("glCompressedTexSubImage1DARB, no such format");
    glDeleteTextures(2, t);
}

static void tables(void)
{
    GLubyte table[4 * 4] = {0, 1, 2, 3, 64, 65, 66, 67, 128, 129, 130, 131, 252, 253, 254, 255}, got[64] = {0};
    GLint v[4] = {-1, -1, -1, -1};
    GLfloat f[4] = {-1, -1, -1, -1};
    glColorTableEXT(GL_COLOR_TABLE, GL_RGBA8, 4, GL_RGBA, GL_UNSIGNED_BYTE, table), done("glColorTableEXT");
    glGetColorTableEXT(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 16), done("glGetColorTableEXT");
    glColorSubTableEXT(GL_COLOR_TABLE, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, table + 12), glGetColorTableEXT(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 16), done("glColorSubTableEXT");
    glGetColorTableParameterivEXT(GL_COLOR_TABLE, GL_COLOR_TABLE_WIDTH, v), ints(v, 1), done("glGetColorTableParameterivEXT");
    glGetColorTableParameterfvEXT(GL_COLOR_TABLE, GL_COLOR_TABLE_FORMAT, f), floats(f, 1), done("glGetColorTableParameterfvEXT");
    glColorTableParameteriv(GL_COLOR_TABLE, GL_COLOR_TABLE_SCALE, (GLint[]){1, 2, 3, 4}), glGetColorTableParameterfvEXT(GL_COLOR_TABLE, GL_COLOR_TABLE_SCALE, f), floats(f, 4), done("glColorTableParameteriv");
    glConvolutionParameteriv(GL_CONVOLUTION_1D, GL_CONVOLUTION_FILTER_BIAS, (GLint[]){0, 1, 0, 1}), glGetConvolutionParameterfv(GL_CONVOLUTION_1D, GL_CONVOLUTION_FILTER_BIAS, f), floats(f, 4), done("glConvolutionParameteriv");
    glConvolutionParameteriv(GL_CONVOLUTION_1D, GL_CONVOLUTION_FILTER_BIAS, (GLint[]){0, 0, 0, 0});
    glClearColor(1, .2f, 0, 1), glClear(GL_COLOR_BUFFER_BIT);
    glCopyConvolutionFilter1D(GL_CONVOLUTION_1D, GL_RGBA8, 0, 0, 3), glGetConvolutionFilter(GL_CONVOLUTION_1D, GL_RGBA, GL_UNSIGNED_BYTE, got), hex(got, 12), done("glCopyConvolutionFilter1D");
    glHistogram(GL_HISTOGRAM, 64, GL_RGBA8, GL_FALSE), glGetHistogramParameterfv(GL_HISTOGRAM, GL_HISTOGRAM_WIDTH, f), floats(f, 1), done("glGetHistogramParameterfv");
    glMinmax(GL_MINMAX, GL_RGB8, GL_TRUE), glGetMinmaxParameterfv(GL_MINMAX, GL_MINMAX_SINK, f), floats(f, 1), done("glGetMinmaxParameterfv");
}

static void getters(void)
{
    GLint v[4] = {0};
    glLightfv(GL_LIGHT1, GL_DIFFUSE, (GLfloat[]){1, .5f, 0, -1}), glGetLightiv(GL_LIGHT1, GL_DIFFUSE, v), ints(v, 4), done("glGetLightiv, a colour");
    glLightfv(GL_LIGHT1, GL_POSITION, (GLfloat[]){1, 2, 3, 1}), glGetLightiv(GL_LIGHT1, GL_POSITION, v), ints(v, 4), done("glGetLightiv, a place");
    glLightf(GL_LIGHT1, GL_SPOT_CUTOFF, 45), glGetLightiv(GL_LIGHT1, GL_SPOT_CUTOFF, v), ints(v, 1), done("glGetLightiv, an angle");
    glMaterialfv(GL_FRONT, GL_AMBIENT, (GLfloat[]){1, .25f, 0, 1}), glGetMaterialiv(GL_FRONT, GL_AMBIENT, v), ints(v, 4), done("glGetMaterialiv, a colour");
    glMaterialf(GL_FRONT, GL_SHININESS, 12), glGetMaterialiv(GL_FRONT, GL_SHININESS, v), ints(v, 1), done("glGetMaterialiv, shininess");
    glTexGenfv(GL_S, GL_OBJECT_PLANE, (GLfloat[]){1, 2, 3, 4}), glGetTexGeniv(GL_S, GL_OBJECT_PLANE, v), ints(v, 4), done("glGetTexGeniv, a plane");
    glGetTexGeniv(GL_S, GL_TEXTURE_GEN_MODE, v), printf("%x", v[0]), done("glGetTexGeniv, the mode");
    glPNTrianglesiATIX(GL_PN_TRIANGLES_TESSELATION_LEVEL_ATIX, 2), glGetError(), done("glPNTrianglesiATIX");
    glPNTrianglesfATIX(GL_PN_TRIANGLES_TESSELATION_LEVEL_ATIX, 2), glGetError(), done("glPNTrianglesfATIX");
    glSamplePassARB(0x80A1), glGetError(), done("glSamplePassARB");
}

static void arrays(void)
{
    static const GLfloat place[] = {-1, -1, 1, -1, 1, 1, -1, 1}, fog[] = {0, 0, 1, 1}, half[] = {.5f, .5f, .5f, .5f, .5f, .5f, .5f, .5f};
    static const GLshort normal[] = {0, 0, 32767, 0, 0, 32767, 0, 0, 32767, 0, 0, 32767};
    static const GLubyte second[] = {0, 0, 255, 0, 0, 255, 0, 0, 255, 0, 0, 255};
    static const GLubyte texels[] = {255, 0, 0, 255, 0, 255, 0, 255};
    static const GLushort order[] = {0, 1, 2, 0, 2, 3};
    const GLvoid *orders[2] = {order, order + 3};
    const GLsizei counts[2] = {3, 3};
    GLubyte p[4];
    glGetError();
    glColor3f(1, 1, 1);
    glClearColor(0, 0, 0, 0);
    glEnableClientState(GL_VERTEX_ARRAY), glVertexPointer(2, GL_FLOAT, 0, place);
#define DRAW(name) (glClear(GL_COLOR_BUFFER_BIT), glDrawArrays(GL_QUADS, 0, 4), glReadPixels(8, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p), hex(p, 4), done(name))
    glEnableClientState(GL_NORMAL_ARRAY), glNormalPointer(GL_SHORT, 0, normal), glEnable(GL_LIGHTING), glEnable(GL_LIGHT0);
    DRAW("glNormalPointer");
    glDisable(GL_LIGHTING), glDisableClientState(GL_NORMAL_ARRAY);
    glEnable(GL_COLOR_SUM), glColor3f(1, 0, 0), glEnableClientState(GL_SECONDARY_COLOR_ARRAY);
    glSecondaryColorPointer(3, GL_UNSIGNED_BYTE, 0, second);
    DRAW("glSecondaryColorPointer");
    glSecondaryColorPointer(3, GL_UNSIGNED_BYTE, 0, second + 1);
    glSecondaryColorPointerEXT(3, GL_UNSIGNED_BYTE, 0, second);
    DRAW("glSecondaryColorPointerEXT");
    glDisableClientState(GL_SECONDARY_COLOR_ARRAY), glDisable(GL_COLOR_SUM);
    glEnable(GL_FOG), glFogi(GL_FOG_COORD_SRC, GL_FOG_COORD), glFogi(GL_FOG_MODE, GL_LINEAR), glFogfv(GL_FOG_COLOR, (GLfloat[]){0, 0, 1, 1});
    glEnableClientState(GL_FOG_COORD_ARRAY), glFogCoordPointer(GL_FLOAT, 0, fog);
    DRAW("glFogCoordPointer");
    glFogCoordPointerEXT(GL_FLOAT, 4, half);
    DRAW("glFogCoordPointerEXT");
    glDisableClientState(GL_FOG_COORD_ARRAY), glDisable(GL_FOG);
    GLuint t;
    glGenTextures(1, &t), glActiveTexture(GL_TEXTURE1), glBindTexture(GL_TEXTURE_1D, t), nearest(GL_TEXTURE_1D);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels), glEnable(GL_TEXTURE_1D), glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glClientActiveTexture(GL_TEXTURE1), glEnableClientState(GL_TEXTURE_COORD_ARRAY), glTexCoordPointer(1, GL_FLOAT, 0, half);
    DRAW("glClientActiveTexture, glTexCoordPointer");
    glClientActiveTextureARB(GL_TEXTURE0);
    GLint v = 0;
    glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &v), printf("%x %d", v, glIsEnabled(GL_TEXTURE_COORD_ARRAY)), done("glClientActiveTextureARB");
    glDisable(GL_TEXTURE_1D), glActiveTexture(GL_TEXTURE0);
    glColor3f(0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT), glMultiDrawElementsEXT(GL_TRIANGLES, counts, GL_UNSIGNED_SHORT, orders, 2);
    glReadPixels(2, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p), hex(p, 4), printf(" "), glReadPixels(12, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p), hex(p, 4), done("glMultiDrawElementsEXT");
    glMapVertexAttrib1dAPPLE(3, 1, 0, 1, 4, 2, (GLdouble[]){0, 0, 0, 1, 1, 1, 1, 1}), printf("%d", glIsVertexAttribEnabledAPPLE(3, GL_VERTEX_ATTRIB_MAP1_APPLE)), done("glMapVertexAttrib1dAPPLE");
    glMapVertexAttrib2fAPPLE(3, 1, 0, 1, 4, 2, 0, 1, 8, 2, (GLfloat[16]){0}), done("glMapVertexAttrib2fAPPLE");
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    images();
    compressed();
    tables();
    getters();
    arrays();
    offscreen_close();
    return 0;
}
