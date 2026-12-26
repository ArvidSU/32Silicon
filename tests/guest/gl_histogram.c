// sdk: 10.6
// Histogram and minmax of the images that pass, with and without a sink.
#include "gl_offscreen.h"

static const GLubyte source[16] = {0, 64, 128, 255, 10, 20, 30, 40, 100, 150, 200, 250, 255, 255, 255, 255};
static GLubyte out[1024];

static void describe(GLenum target)
{
    static const GLenum names[] = {GL_HISTOGRAM_WIDTH, GL_HISTOGRAM_FORMAT, GL_HISTOGRAM_RED_SIZE, GL_HISTOGRAM_GREEN_SIZE, GL_HISTOGRAM_BLUE_SIZE,
                                   GL_HISTOGRAM_ALPHA_SIZE, GL_HISTOGRAM_LUMINANCE_SIZE};
    printf("histogram %x:", target);
    for (int k = 0; k < 7; ++k) {
        GLint v = -7;
        glGetHistogramParameteriv(target, names[k], &v);
        printf(" %x", v);
    }
    printf(" error %x\n", glGetError());
}

static void counts(const char *label, GLboolean reset)
{
    GLuint v[16];
    memset(v, 0x55, sizeof(v));
    glGetHistogram(GL_HISTOGRAM, reset, GL_RGBA, GL_UNSIGNED_INT, v);
    printf("%s:", label);
    for (int k = 0; k < 16; ++k) printf(" %u", v[k]);
    printf(" error %x\n", glGetError());
}

static void range(const char *label, GLboolean reset)
{
    GLfloat v[8];
    glGetMinmax(GL_MINMAX, reset, GL_RGBA, GL_FLOAT, v);
    printf("%s:", label);
    for (int k = 0; k < 8; ++k) printf(" %.3f", v[k]);
    printf(" error %x\n", glGetError());
}

static void bytes(const char *label)
{
    printf("%s:", label);
    for (int k = 0; k < 16; ++k) printf(" %d", out[k]);
    printf(" error %x\n", glGetError());
}

int main(void)
{
    GLint v;
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    glRasterPos2i(-1, -1);
    describe(GL_HISTOGRAM);
    glHistogram(GL_HISTOGRAM, 4, GL_RGBA8, GL_FALSE);
    describe(GL_HISTOGRAM);
    glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, source);
    counts("not enabled", GL_FALSE);
    glEnable(GL_HISTOGRAM);
    glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, source);
    counts("drawn", GL_FALSE);
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    counts("read, then reset", GL_TRUE);
    counts("after it", GL_FALSE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, source);
    counts("texture", GL_FALSE);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, 4, 1);
    counts("copied texture", GL_FALSE);
    glCopyPixels(0, 0, 4, 1, GL_COLOR);
    counts("copied pixels", GL_FALSE);
    GLubyte small[8];
    glGetHistogram(GL_HISTOGRAM, GL_FALSE, GL_BGR, GL_UNSIGNED_BYTE, out);
    glGetHistogram(GL_HISTOGRAM, GL_FALSE, GL_LUMINANCE, GL_UNSIGNED_BYTE, small);
    printf("as bytes %d %d %d %d luminance %d %d %d %d error %x\n", out[0], out[1], out[2], out[3], small[0], small[1], small[2], small[3], glGetError());
    glResetHistogram(GL_HISTOGRAM);
    counts("reset", GL_FALSE);

    glHistogram(GL_HISTOGRAM, 4, GL_RGBA, GL_TRUE);
    glGetHistogramParameteriv(GL_HISTOGRAM, GL_HISTOGRAM_SINK, &v);
    memset(out, 9, sizeof(out));
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    printf("sink %d\n", v);
    bytes("untouched");
    glDrawPixels(2, 1, GL_RGBA, GL_UNSIGNED_BYTE, source + 8);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, source);
    counts("counted", GL_FALSE);
    glDisable(GL_HISTOGRAM);
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    bytes("nothing drawn");
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    bytes("empty texture");

    static const struct {
        GLsizei width;
        GLenum internal;
    } wrong[] = {{3, GL_RGBA}, {-1, GL_RGBA}, {1 << 20, GL_RGBA}, {4, 0x99}, {4, GL_INTENSITY}};
    for (int k = 0; k < 5; ++k) {
        glHistogram(GL_HISTOGRAM, wrong[k].width, wrong[k].internal, GL_FALSE);
        printf("wrong %d: error %x\n", k, glGetError());
    }
    glHistogram(GL_PROXY_HISTOGRAM, 256, GL_RGB, GL_FALSE);
    describe(GL_PROXY_HISTOGRAM);

    glGetMinmaxParameteriv(GL_MINMAX, GL_MINMAX_FORMAT, &v);
    printf("minmax %x\n", v);
    range("at first", GL_FALSE);
    glMinmax(GL_MINMAX, GL_RGB, GL_FALSE);
    glEnable(GL_MINMAX);
    glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, source);
    range("everything", GL_FALSE);
    glResetMinmax(GL_MINMAX);
    range("reset", GL_FALSE);
    glDrawPixels(2, 1, GL_RGBA, GL_UNSIGNED_BYTE, source + 4);
    range("two pixels, then reset", GL_TRUE);
    range("after it", GL_FALSE);
    glPixelTransferf(GL_RED_SCALE, 4);
    glReadPixels(0, 0, 2, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    glPixelTransferf(GL_RED_SCALE, 1);
    range("after a scale", GL_FALSE);
    glMinmax(GL_MINMAX, GL_RGBA, GL_TRUE);
    memset(out, 9, sizeof(out));
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    bytes("untouched");
    glMinmax(0x99, GL_RGBA, GL_FALSE);
    printf("wrong target: error %x\n", glGetError());
    glMinmax(GL_MINMAX, GL_INTENSITY, GL_FALSE);
    printf("wrong format: error %x\n", glGetError());
    offscreen_close();
    return 0;
}
