// Fixed-function OpenGL: matrices, immediate mode primitives, client arrays, texture environments, alpha test, fog,
// lighting, clip planes, attribute stacks, display lists and legacy queries
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

enum { W = 64, H = 64 };

static unsigned px(int x, int y)
{
    unsigned char p[4] = {0};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return (unsigned)(p[0] & ~3) << 24 | (unsigned)(p[1] & ~3) << 16 | (unsigned)(p[2] & ~3) << 8 | (unsigned)(p[3] & ~3);
}

static void clear(void)
{
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

static void quad(float x0, float y0, float x1, float y1)
{
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex2f(x0, y0);
    glTexCoord2f(1, 0);
    glVertex2f(x1, y0);
    glTexCoord2f(1, 1);
    glVertex2f(x1, y1);
    glTexCoord2f(0, 1);
    glVertex2f(x0, y1);
    glEnd();
}

static GLuint texture(GLenum internal, GLenum format, const unsigned char *data, int channels)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    unsigned char block[4 * 4 * 4];
    for (int k = 0; k < 16; ++k) memcpy(block + k * channels, data, (size_t)channels);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internal, 4, 4, 0, format, GL_UNSIGNED_BYTE, block);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return t;
}

static void matrices(void)
{
    GLfloat m[16];
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glTranslatef(1, 2, 3);
    glRotatef(90, 0, 0, 1);
    glScalef(2, 2, 2);
    glGetFloatv(GL_MODELVIEW_MATRIX, m);
    printf("modelview");
    for (int k = 0; k < 16; ++k) printf(" %g", m[k] == 0 ? 0 : (double)m[k]);
    printf("\n");
    GLint depth = 0, mode = 0;
    glGetIntegerv(GL_MODELVIEW_STACK_DEPTH, &depth);
    glGetIntegerv(GL_MATRIX_MODE, &mode);
    printf("stack depth %d mode %x\n", depth, mode);
    glPopMatrix();
    glGetIntegerv(GL_MODELVIEW_STACK_DEPTH, &depth);
    glGetFloatv(GL_PROJECTION_MATRIX, m);
    printf("after pop depth %d projection %g %g %g %g\n", depth, m[0], m[5], m[12], m[13]);
    GLdouble d[16];
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glScaled(0.5, 0.25, 1);
    glGetDoublev(GL_TEXTURE_MATRIX, d);
    printf("texture matrix %g %g\n", d[0], d[5]);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    printf("matrix errors %x\n", glGetError());
}

static void primitives(void)
{
    clear();
    glColor3f(1, 0, 0);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(2, 2);
    glVertex2f(14, 2);
    glVertex2f(14, 14);
    glVertex2f(2, 14);
    glEnd();
    glColor3f(0, 1, 0);
    glBegin(GL_POLYGON);
    glVertex2f(18, 2);
    glVertex2f(30, 2);
    glVertex2f(30, 14);
    glVertex2f(18, 14);
    glEnd();
    glColor3f(0, 0, 1);
    glBegin(GL_QUAD_STRIP);
    glVertex2f(34, 2);
    glVertex2f(34, 14);
    glVertex2f(46, 2);
    glVertex2f(46, 14);
    glEnd();
    glShadeModel(GL_FLAT);
    glBegin(GL_TRIANGLES);
    glColor3f(1, 0, 0);
    glVertex2f(50, 2);
    glColor3f(0, 1, 0);
    glVertex2f(62, 2);
    glColor3f(1, 1, 0);
    glVertex2f(50, 14);
    glEnd();
    glBegin(GL_QUADS);
    glColor3f(1, 0, 0);
    glVertex2f(2, 18);
    glColor3f(0, 1, 0);
    glVertex2f(14, 18);
    glColor3f(0, 0, 1);
    glVertex2f(14, 30);
    glColor3f(1, 0, 1);
    glVertex2f(2, 30);
    glEnd();
    glShadeModel(GL_SMOOTH);
    glBegin(GL_TRIANGLE_STRIP);
    glColor3f(1, 1, 1);
    glVertex2f(18, 18);
    glVertex2f(30, 18);
    glColor3f(0, 0, 0);
    glVertex2f(18, 30);
    glVertex2f(30, 30);
    glEnd();
    glRecti(34, 18, 46, 30);
    printf("fan %08x polygon %08x quad strip %08x flat triangle %08x flat quad %08x\n", px(8, 8), px(24, 8), px(40, 8),
           px(52, 4), px(8, 24));
    printf("smooth strip %08x %08x rect %08x empty %08x\n", px(24, 19), px(24, 29), px(40, 24), px(60, 60));
}

static void arrays(void)
{
    static const GLfloat verts[] = {2, 34, 14, 34, 14, 46, 2, 46, 18, 34, 30, 34, 30, 46, 18, 46};
    static const GLubyte colors[] = {255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255,
                                     0, 255, 255, 255, 0, 255, 255, 255, 0, 255, 255, 255, 0, 255, 255, 255};
    static const GLushort indices[] = {4, 5, 6, 4, 6, 7};
    static const GLubyte small[] = {0, 1, 2, 3};
    clear();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, verts);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, colors);
    glDrawArrays(GL_QUADS, 0, 4);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, indices);
    glDisableClientState(GL_COLOR_ARRAY);
    glColor3f(1, 1, 0);
    glTranslatef(32, 0, 0);
    glDrawElements(GL_QUADS, 4, GL_UNSIGNED_BYTE, small);
    glLoadIdentity();
    printf("arrays %08x elements %08x byte quad %08x\n", px(8, 40), px(24, 40), px(40, 40));
    static const GLfloat interleaved[] = {0, 0, 1, 1, 0, 0, 1, 50, 50, 0, 0, 0, 1, 1, 0, 0, 1, 62, 50, 0,
                                          0, 0, 1, 1, 0, 0, 1, 62, 62, 0, 0, 0, 1, 1, 0, 0, 1, 50, 62, 0};
    glInterleavedArrays(GL_C4F_N3F_V3F, 0, interleaved);
    glDrawArrays(GL_QUADS, 0, 4);
    printf("interleaved %08x normal array %d\n", px(56, 56), glIsEnabled(GL_NORMAL_ARRAY));
    glDisableClientState(GL_NORMAL_ARRAY);
    static const GLfloat c4v2[] = {1, 0, 1, 1, 50, 34, 1, 0, 1, 1, 62, 34, 1, 0, 1, 1, 62, 46, 1, 0, 1, 1, 50, 46};
    glColorPointer(4, GL_FLOAT, 6 * sizeof(GLfloat), c4v2);
    glVertexPointer(2, GL_FLOAT, 6 * sizeof(GLfloat), c4v2 + 4);
    glEnableClientState(GL_COLOR_ARRAY);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    GLint size = 0, stride = 0;
    glGetIntegerv(GL_COLOR_ARRAY_SIZE, &size);
    glGetIntegerv(GL_VERTEX_ARRAY_STRIDE, &stride);
    GLvoid *pointer = NULL;
    glGetPointerv(GL_VERTEX_ARRAY_POINTER, &pointer);
    printf("strided %08x size %d stride %d pointer %d enabled %d\n", px(56, 40), size, stride, pointer == c4v2 + 4,
           glIsEnabled(GL_COLOR_ARRAY));
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static void environments(void)
{
    static const unsigned char rgba[4] = {255, 128, 0, 128}, alpha[1] = {128}, lum[1] = {64};
    GLuint t_rgba = texture(GL_RGBA, GL_RGBA, rgba, 4), t_alpha = texture(GL_ALPHA, GL_ALPHA, alpha, 1),
           t_lum = texture(GL_LUMINANCE, GL_LUMINANCE, lum, 1);
    GLenum modes[] = {GL_MODULATE, GL_REPLACE, GL_DECAL, GL_BLEND, GL_ADD};
    const char *names[] = {"modulate", "replace", "decal", "blend", "add"};
    GLuint textures[] = {t_rgba, t_alpha, t_lum};
    static const GLfloat env[4] = {0, 0, 1, 1};
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, env);
    glEnable(GL_TEXTURE_2D);
    for (int m = 0; m < 5; ++m) {
        clear();
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, (GLint)modes[m]);
        for (int t = 0; t < 3; ++t) {
            glBindTexture(GL_TEXTURE_2D, textures[t]);
            glColor4f(0.5f, 1, 0.5f, 1);
            quad(2 + t * 20, 2, 18 + t * 20, 18);
        }
        printf("%-9s rgba %08x alpha %08x luminance %08x\n", names[m], px(10, 10), px(30, 10), px(50, 10));
    }
    clear();
    glBindTexture(GL_TEXTURE_2D, t_rgba);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_INTERPOLATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_CONSTANT);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE2_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND2_RGB, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PRIMARY_COLOR);
    glColor4f(1, 1, 1, 0.25f);
    quad(2, 2, 18, 18);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_ADD_SIGNED);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 2);
    glColor4f(0.25f, 0.5f, 0.75f, 1);
    quad(22, 2, 38, 18);
    GLint mode = 0, combine = 0;
    glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &mode);
    glGetTexEnviv(GL_TEXTURE_ENV, GL_COMBINE_RGB, &combine);
    printf("combine interpolate %08x add signed %08x mode %x rgb %x\n", px(10, 10), px(30, 10), mode, combine);
    glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    clear();
    glMatrixMode(GL_TEXTURE);
    glScalef(0.25f, 0.25f, 1);
    glMatrixMode(GL_MODELVIEW);
    glBindTexture(GL_TEXTURE_2D, t_rgba);
    unsigned char checker[4 * 4 * 4];
    for (int k = 0; k < 16; ++k) {
        int on = ((k & 3) ^ (k >> 2)) & 1;
        checker[k * 4 + 0] = on ? 255 : 0;
        checker[k * 4 + 1] = on ? 255 : 0;
        checker[k * 4 + 2] = 255;
        checker[k * 4 + 3] = 255;
    }
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, checker);
    glColor4f(1, 1, 1, 1);
    quad(2, 2, 34, 34);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    printf("texture matrix texels %08x %08x\n", px(4, 4), px(30, 30));
    glDisable(GL_TEXTURE_2D);
    GLuint rect;
    glGenTextures(1, &rect);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, rect);
    unsigned char strip[8 * 2 * 4];
    for (int k = 0; k < 16; ++k) {
        strip[k * 4 + 0] = (k % 8) < 4 ? 255 : 0;
        strip[k * 4 + 1] = 0;
        strip[k * 4 + 2] = (k % 8) < 4 ? 0 : 255;
        strip[k * 4 + 3] = 255;
    }
    glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA, 8, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, strip);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    clear();
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex2f(0, 40);
    glTexCoord2f(8, 0);
    glVertex2f(64, 40);
    glTexCoord2f(8, 2);
    glVertex2f(64, 60);
    glTexCoord2f(0, 2);
    glVertex2f(0, 60);
    glEnd();
    glDisable(GL_TEXTURE_RECTANGLE_ARB);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    printf("rectangle %08x %08x enabled %d\n", px(10, 50), px(54, 50), glIsEnabled(GL_TEXTURE_RECTANGLE_ARB));
    glDeleteTextures(1, &rect);
    glDeleteTextures(1, &t_rgba);
    glDeleteTextures(1, &t_alpha);
    glDeleteTextures(1, &t_lum);
}

static void fragment_ops(void)
{
    clear();
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glColor4f(1, 0, 0, 0.25f);
    quad(2, 2, 18, 18);
    glColor4f(0, 1, 0, 0.75f);
    quad(22, 2, 38, 18);
    GLint func = 0;
    GLfloat ref = 0;
    glGetIntegerv(GL_ALPHA_TEST_FUNC, &func);
    glGetFloatv(GL_ALPHA_TEST_REF, &ref);
    glDisable(GL_ALPHA_TEST);
    printf("alpha test %08x %08x func %x ref %g\n", px(10, 10), px(30, 10), func, ref);
    clear();
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 0);
    glFogf(GL_FOG_END, 2);
    static const GLfloat fog_color[4] = {0, 0, 1, 1};
    glFogfv(GL_FOG_COLOR, fog_color);
    glColor4f(1, 0, 0, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(0, 0, -1);
    quad(2, 2, 18, 18);
    glPopMatrix();
    glFogi(GL_FOG_MODE, GL_EXP);
    glFogf(GL_FOG_DENSITY, 1);
    glPushMatrix();
    glTranslatef(0, 0, -0.5f);
    quad(22, 2, 38, 18);
    glPopMatrix();
    glDisable(GL_FOG);
    printf("fog linear %08x exp %08x\n", px(10, 10), px(30, 10));
    clear();
    glEnable(GL_COLOR_SUM);
    glSecondaryColor3f(0, 0.5f, 0);
    glColor4f(0.5f, 0, 0, 1);
    quad(2, 2, 18, 18);
    glDisable(GL_COLOR_SUM);
    glSecondaryColor3f(0, 0, 0);
    printf("color sum %08x\n", px(10, 10));
}

static void lighting(void)
{
    clear();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    static const GLfloat position[4] = {0, 0, 1, 0}, diffuse[4] = {1, 1, 1, 1}, ambient[4] = {0.25f, 0, 0, 1};
    static const GLfloat material[4] = {0.5f, 1, 0.5f, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, position);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, material);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glNormal3f(0, 0, 1);
    quad(2, 2, 18, 18);
    glNormal3f(0, 0.6f, 0.8f);
    quad(22, 2, 38, 18);
    glEnable(GL_COLOR_MATERIAL);
    glColor3f(0, 0, 1);
    glNormal3f(0, 0, 1);
    quad(42, 2, 58, 18);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_LIGHTING);
    GLfloat got[4] = {0};
    glGetLightfv(GL_LIGHT0, GL_DIFFUSE, got);
    printf("lit %08x %08x color material %08x diffuse %g lighting %d light0 %d\n", px(10, 10), px(30, 10), px(50, 10),
           got[0], glIsEnabled(GL_LIGHTING), glIsEnabled(GL_LIGHT0));
}

static void clipping(void)
{
    clear();
    GLdouble plane[4] = {-1, 0, 0, 32};
    glClipPlane(GL_CLIP_PLANE0, plane);
    glEnable(GL_CLIP_PLANE0);
    glColor3f(1, 1, 1);
    quad(2, 2, 62, 18);
    glDisable(GL_CLIP_PLANE0);
    GLdouble back[4] = {0};
    glGetClipPlane(GL_CLIP_PLANE0, back);
    printf("clip plane %08x %08x stored %g %g\n", px(16, 10), px(48, 10), back[0], back[3]);
}

static void stacks(void)
{
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
    glEnable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glColor3f(0, 0, 1);
    glAlphaFunc(GL_LESS, 0.25f);
    glPopAttrib();
    GLfloat color[4];
    glGetFloatv(GL_CURRENT_COLOR, color);
    GLint func;
    glGetIntegerv(GL_ALPHA_TEST_FUNC, &func);
    printf("pop attrib alpha %d blend %d color %g %g %g func %x\n", glIsEnabled(GL_ALPHA_TEST), glIsEnabled(GL_BLEND),
           color[0], color[1], color[2], func);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glEnableClientState(GL_VERTEX_ARRAY);
    glPopClientAttrib();
    GLint depth = -1;
    glGetIntegerv(GL_ATTRIB_STACK_DEPTH, &depth);
    printf("pop client attrib vertex array %d attrib depth %d\n", glIsEnabled(GL_VERTEX_ARRAY), depth);
    GLuint list = glGenLists(2);
    glNewList(list, GL_COMPILE);
    glColor3f(1, 0, 1);
    glBegin(GL_TRIANGLES);
    glVertex2f(2, 2);
    glVertex2f(30, 2);
    glVertex2f(2, 30);
    glEnd();
    glEndList();
    glNewList(list + 1, GL_COMPILE);
    glTranslatef(32, 0, 0);
    glCallList(list);
    glEndList();
    clear();
    glColor3f(1, 1, 1);
    glPushMatrix();
    glCallList(list + 1);
    glPopMatrix();
    GLfloat after[4];
    glGetFloatv(GL_CURRENT_COLOR, after);
    printf("lists %08x %08x is list %d color %g %g %g\n", px(6, 6), px(38, 6), glIsList(list + 1), after[0], after[1], after[2]);
    glDeleteLists(list, 2);
    glRasterPos2f(10, 20);
    GLfloat raster[4];
    GLboolean valid = 0;
    glGetFloatv(GL_CURRENT_RASTER_POSITION, raster);
    glGetBooleanv(GL_CURRENT_RASTER_POSITION_VALID, &valid);
    printf("raster %g %g valid %d\n", raster[0], raster[1], valid);
    glRasterPos2f(-100, 20);
    glGetBooleanv(GL_CURRENT_RASTER_POSITION_VALID, &valid);
    printf("raster outside valid %d\n", valid);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8,
                                            kCGLPFADepthSize, 16, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj ctx = NULL;
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);
    GLuint fbo, color, depth;
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glGenRenderbuffersEXT(1, &depth);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, W, H);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, depth);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH_COMPONENT24, W, H);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, depth);
    printf("complete %d\n", glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT);
    glViewport(0, 0, W, H);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, W, 0, H, -2, 2);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    GLint units = 0, lights = 0, planes = 0;
    glGetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
    glGetIntegerv(GL_MAX_LIGHTS, &lights);
    glGetIntegerv(GL_MAX_CLIP_PLANES, &planes);
    printf("units %d lights %d clip planes %d\n", units, lights, planes);
    GLfloat current[4];
    glGetFloatv(GL_CURRENT_COLOR, current);
    printf("initial color %g %g %g %g\n", current[0], current[1], current[2], current[3]);
    matrices();
    primitives();
    arrays();
    environments();
    fragment_ops();
    lighting();
    clipping();
    stacks();
    printf("final error %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(format);
    return 0;
}
