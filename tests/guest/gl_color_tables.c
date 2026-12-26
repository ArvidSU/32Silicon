// sdk: 10.6
// Color tables in their three places and the color matrix. OpenGL applies a scale and bias after the color matrix,
// which Apple's stores and leaves out, and glPopAttrib brings back what was enabled, which Apple's does not do; neither
// is compared here.
#include "gl_offscreen.h"

static const GLubyte source[16] = {0, 64, 128, 255, 10, 20, 30, 40, 100, 150, 200, 250, 255, 255, 255, 255};
static const GLubyte entries[16] = {255, 0, 0, 10, 0, 255, 0, 20, 0, 0, 255, 30, 128, 128, 128, 40};
static GLubyte out[1024];

static void show(const char *label, int n)
{
    printf("%s:", label);
    for (int k = 0; k < n; ++k) printf(" %d", out[k]);
    printf(" error %x\n", glGetError());
}

static void read(const char *label)
{
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show(label, 16);
}

static void describe(GLenum target)
{
    static const GLenum names[] = {GL_COLOR_TABLE_FORMAT, GL_COLOR_TABLE_WIDTH, GL_COLOR_TABLE_RED_SIZE, GL_COLOR_TABLE_GREEN_SIZE,
                                   GL_COLOR_TABLE_BLUE_SIZE, GL_COLOR_TABLE_ALPHA_SIZE, GL_COLOR_TABLE_LUMINANCE_SIZE, GL_COLOR_TABLE_INTENSITY_SIZE};
    printf("table %x:", target);
    for (int k = 0; k < 8; ++k) {
        GLint v = -7;
        glGetColorTableParameteriv(target, names[k], &v);
        printf(" %x", v);
    }
    printf(" error %x\n", glGetError());
}

static void load(GLenum internal) { glColorTable(GL_COLOR_TABLE, internal, 4, GL_RGBA, GL_UNSIGNED_BYTE, entries); }

int main(void)
{
    static const GLenum places[] = {GL_COLOR_TABLE, GL_POST_CONVOLUTION_COLOR_TABLE, GL_POST_COLOR_MATRIX_COLOR_TABLE};
    static const GLenum formats[] = {GL_ALPHA, GL_LUMINANCE8, GL_LUMINANCE_ALPHA, GL_INTENSITY, GL_RGB, GL_RGBA8};
    GLfloat f[16];
    GLint v;
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    glRasterPos2i(-1, -1);
    for (int k = 0; k < 3; ++k) describe(places[k]);
    printf("enabled %d %d %d\n", glIsEnabled(places[0]), glIsEnabled(places[1]), glIsEnabled(places[2]));

    static const struct {
        GLenum target, internal;
        GLsizei width;
        GLenum format, type;
    } wrong[] = {{GL_COLOR_TABLE, GL_RGBA, 3, GL_RGBA, GL_UNSIGNED_BYTE}, {GL_COLOR_TABLE, GL_RGBA, -1, GL_RGBA, GL_UNSIGNED_BYTE},
                 {GL_COLOR_TABLE, 0x99, 4, GL_RGBA, GL_UNSIGNED_BYTE}, {0x99, GL_RGBA, 4, GL_RGBA, GL_UNSIGNED_BYTE},
                 {GL_COLOR_TABLE, GL_RGBA, 4, GL_RGBA, 0x99}};
    for (int k = 0; k < 5; ++k) {
        glColorTable(wrong[k].target, wrong[k].internal, wrong[k].width, wrong[k].format, wrong[k].type, entries);
        printf("wrong %d: error %x\n", k, glGetError());
    }
    GLubyte *big = calloc(32768, 4);
    glColorTable(GL_COLOR_TABLE, GL_RGBA8, 32768, GL_RGBA, GL_UNSIGNED_BYTE, big);
    printf("too large: error %x\n", glGetError());
    free(big);
    glColorTable(GL_PROXY_COLOR_TABLE, GL_RGBA8, 256, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    describe(GL_PROXY_COLOR_TABLE);

    glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, source);
    for (int k = 0; k < 6; ++k) {
        load(formats[k]);
        describe(GL_COLOR_TABLE);
        glGetColorTable(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("entries", 16);
        glGetColorTable(GL_COLOR_TABLE, GL_BGR, GL_FLOAT, f);
        printf("bgr %.3f %.3f %.3f %.3f\n", f[0], f[1], f[2], f[3]);
        glEnable(GL_COLOR_TABLE);
        read("read");
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, source);
        glDisable(GL_COLOR_TABLE);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("texture", 16);
    }
    for (int k = 1; k < 3; ++k) {
        glColorTable(places[k], GL_RGBA8, 4, GL_RGBA, GL_UNSIGNED_BYTE, entries);
        glEnable(places[k]);
        read("later place");
        glDisable(places[k]);
    }
    glColorTable(GL_COLOR_TABLE, GL_RGBA8, 0, GL_RGBA, GL_UNSIGNED_BYTE, entries);
    printf("empty: error %x\n", glGetError());
    glEnable(GL_COLOR_TABLE);
    read("empty table");
    glDisable(GL_COLOR_TABLE);

    static const GLfloat scale[4] = {0.5, 1, 1, 2}, bias[4] = {0.25, 0, 0, 0.2}, ones[4] = {1, 1, 1, 1}, zeros[4];
    glColorTableParameterfv(GL_COLOR_TABLE, GL_COLOR_TABLE_SCALE, scale);
    glColorTableParameterfv(GL_COLOR_TABLE, GL_COLOR_TABLE_BIAS, bias);
    load(GL_RGBA8);
    glGetColorTable(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("scaled", 16);
    glGetColorTableParameterfv(GL_COLOR_TABLE, GL_COLOR_TABLE_SCALE, f);
    glGetColorTableParameterfv(GL_COLOR_TABLE, GL_COLOR_TABLE_BIAS, f + 4);
    printf("scale %g %g %g %g bias %g %g %g %g\n", f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7]);
    glColorTableParameterfv(GL_COLOR_TABLE, 0x99, scale);
    printf("wrong name: error %x\n", glGetError());
    glColorTableParameterfv(GL_COLOR_TABLE, GL_COLOR_TABLE_SCALE, ones);
    glColorTableParameterfv(GL_COLOR_TABLE, GL_COLOR_TABLE_BIAS, zeros);
    load(GL_RGBA8);
    glColorSubTable(GL_COLOR_TABLE, 1, 2, GL_RGBA, GL_UNSIGNED_BYTE, entries + 8);
    glGetColorTable(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("part", 16);
    glColorSubTable(GL_COLOR_TABLE, 3, 2, GL_RGBA, GL_UNSIGNED_BYTE, entries);
    printf("part too long: error %x\n", glGetError());
    glCopyColorSubTable(GL_COLOR_TABLE, 2, 0, 0, 2);
    glGetColorTable(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("copied part", 16);
    glCopyColorTable(GL_COLOR_TABLE, GL_RGB8, 0, 0, 4);
    glGetColorTable(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("copied", 16);

    GLuint list = glGenLists(1);
    GLubyte once[16];
    memcpy(once, entries, 16);
    glNewList(list, GL_COMPILE);
    glColorTable(GL_COLOR_TABLE, GL_RGBA8, 4, GL_RGBA, GL_UNSIGNED_BYTE, once);
    glEndList();
    memset(once, 0, 16);
    glCallList(list);
    glGetColorTable(GL_COLOR_TABLE, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("from a list", 16);

    static const GLfloat turn[16] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0.5};
    glMatrixMode(GL_COLOR);
    glGetIntegerv(GL_MATRIX_MODE, &v);
    printf("mode %x", v);
    glGetIntegerv(GL_MAX_COLOR_MATRIX_STACK_DEPTH, &v);
    printf(" deepest %d", v);
    glPushMatrix();
    glLoadMatrixf(turn);
    glGetIntegerv(GL_COLOR_MATRIX_STACK_DEPTH, &v);
    printf(" depth %d error %x\n", v, glGetError());
    glGetFloatv(GL_COLOR_MATRIX, f);
    for (int k = 0; k < 16; ++k) printf("%g ", f[k]);
    printf("\n");
    read("matrix");
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, source);
    glScalef(0.5, 2, 1);
    read("matrix and scale");
    glPopMatrix();
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("matrix texture", 16);
    read("popped");
    glPopMatrix();
    printf("pop error %x\n", glGetError());
    for (int k = 0; k < 10; ++k) glPushMatrix();
    printf("push error %x\n", glGetError());
    offscreen_close();
    return 0;
}
