// sdk: 10.6
// Convolution of images on their way in and out. With GL_REPLICATE_BORDER Apple's leaves the pixels at the edge as
// they were, its filters without alpha make alpha zero or add the colors up, and textures through a separable filter
// keep their size: OpenGL's rules differ, and none of that is compared here.
#include "gl_offscreen.h"

static GLubyte image[8 * 8 * 4], out[4096];
static const GLubyte row[16] = {0, 64, 128, 255, 10, 20, 30, 40, 100, 150, 200, 250, 60, 70, 80, 90};

static void show(const char *label, const GLubyte *p, int n)
{
    printf("%s:", label);
    for (int k = 0; k < n; ++k) printf(" %d", p[k]);
    printf(" error %x\n", glGetError());
}

static void reds(const char *label, int w, int h, int wide)
{
    printf("%s:", label);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) printf(" %d", out[(y * wide + x) * 4]);
        printf(" /");
    }
    printf(" error %x\n", glGetError());
}

static void describe(GLenum target)
{
    static const GLenum names[] = {GL_CONVOLUTION_FORMAT, GL_CONVOLUTION_WIDTH, GL_CONVOLUTION_HEIGHT, GL_MAX_CONVOLUTION_WIDTH, GL_MAX_CONVOLUTION_HEIGHT, GL_CONVOLUTION_BORDER_MODE};
    printf("filter %x:", target);
    for (int k = 0; k < 6; ++k) {
        GLint v = -7;
        glGetConvolutionParameteriv(target, names[k], &v);
        printf(" %x", v);
        if (glGetError()) printf("!");
    }
    printf("\n");
}

static void everywhere(const char *label, int w, int h)
{
    printf("-- %s\n", label);
    memset(out, 0, sizeof(out));
    if (!glIsEnabled(GL_SEPARABLE_2D)) {
        GLint tw, th;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &tw);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &th);
        printf("texture %d by %d\n", tw, th);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        reds("texture", tw, th, tw);
    }
    glClear(GL_COLOR_BUFFER_BIT);
    glRasterPos2i(-1, -1);
    glDrawPixels(8, 8, GL_RGBA, GL_UNSIGNED_BYTE, image);
    GLboolean plain = glIsEnabled(GL_CONVOLUTION_2D), separable = glIsEnabled(GL_SEPARABLE_2D);
    glDisable(GL_CONVOLUTION_2D);
    glDisable(GL_SEPARABLE_2D);
    glReadPixels(0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, out);
    reds("drawn", w, h, 8);
    glDrawPixels(8, 8, GL_RGBA, GL_UNSIGNED_BYTE, image);
    if (plain) glEnable(GL_CONVOLUTION_2D);
    if (separable) glEnable(GL_SEPARABLE_2D);
    memset(out, 7, sizeof(out));
    glReadPixels(0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, out);
    reds("read", 8, 8, 8);
}

int main(void)
{
    static const GLfloat cross[9] = {0, 0.125, 0, 0.125, 0.5, 0.125, 0, 0.125, 0}, side[3] = {0.25, 0.5, 0.25}, up[3] = {0, 1, 0};
    GLfloat f[64], g[64];
    for (int k = 0; k < 64; ++k) {
        image[4 * k] = (GLubyte)(k % 8 * 24 + k / 8 * 8);
        image[4 * k + 1] = (GLubyte)(k * 4);
        image[4 * k + 2] = (GLubyte)(k % 3 * 100);
        image[4 * k + 3] = 200;
    }
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    describe(GL_CONVOLUTION_1D);
    describe(GL_CONVOLUTION_2D);
    describe(GL_SEPARABLE_2D);

    glConvolutionFilter2D(GL_CONVOLUTION_2D, GL_INTENSITY, 3, 3, GL_RED, GL_FLOAT, cross);
    describe(GL_CONVOLUTION_2D);
    glGetConvolutionFilter(GL_CONVOLUTION_2D, GL_RED, GL_FLOAT, f);
    printf("weights %g %g %g %g\n", f[0], f[1], f[4], f[5]);
    glEnable(GL_CONVOLUTION_2D);
    everywhere("reduced", 6, 6);
    static const GLfloat edge[4] = {1, 0.5, 0.25, 0};
    glConvolutionParameteri(GL_CONVOLUTION_2D, GL_CONVOLUTION_BORDER_MODE, GL_CONSTANT_BORDER);
    glConvolutionParameterfv(GL_CONVOLUTION_2D, GL_CONVOLUTION_BORDER_COLOR, edge);
    everywhere("one color around", 5, 6);
    glConvolutionParameteri(GL_CONVOLUTION_2D, GL_CONVOLUTION_BORDER_MODE, GL_REPLICATE_BORDER);
    glGetConvolutionParameterfv(GL_CONVOLUTION_2D, GL_CONVOLUTION_BORDER_COLOR, f);
    printf("border %g %g %g %g\n", f[0], f[1], f[2], f[3]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("inside", out + 9 * 4, 24);
    glPixelTransferf(GL_POST_CONVOLUTION_RED_SCALE, 0.5);
    glPixelTransferf(GL_POST_CONVOLUTION_GREEN_BIAS, 0.4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("inside, scaled", out + 9 * 4, 12);
    glDisable(GL_CONVOLUTION_2D);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("no filter, no scale", out + 9 * 4, 12);
    glPixelTransferf(GL_POST_CONVOLUTION_RED_SCALE, 1);
    glPixelTransferf(GL_POST_CONVOLUTION_GREEN_BIAS, 0);

    glSeparableFilter2D(GL_SEPARABLE_2D, GL_INTENSITY, 3, 3, GL_RED, GL_FLOAT, side, up);
    glGetSeparableFilter(GL_SEPARABLE_2D, GL_RED, GL_FLOAT, f, g, NULL);
    printf("row %g %g %g column %g %g %g error %x\n", f[0], f[1], f[2], g[0], g[1], g[2], glGetError());
    glEnable(GL_SEPARABLE_2D);
    everywhere("separable", 6, 6);
    glEnable(GL_CONVOLUTION_2D);
    glReadPixels(0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, out);
    reds("both", 6, 6, 8);
    glDisable(GL_CONVOLUTION_2D);
    glDisable(GL_SEPARABLE_2D);

    static const GLfloat scale[4] = {2, 2, 2, 2}, bias[4] = {0.5, 0.5, 0.5, 0.5};
    static const GLfloat two[8] = {0.25, 0.25, 0.25, 0.25, 0.25, 0.25, 0.25, 0.25};
    glConvolutionFilter1D(GL_CONVOLUTION_1D, GL_RGBA, 2, GL_RGBA, GL_FLOAT, two);
    glEnable(GL_CONVOLUTION_1D);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA8, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, row);
    GLint w;
    glGetTexLevelParameteriv(GL_TEXTURE_1D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexImage(GL_TEXTURE_1D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    printf("left %d\n", w);
    show("one dimension", out, 12);
    glConvolutionParameterfv(GL_CONVOLUTION_1D, GL_CONVOLUTION_FILTER_SCALE, scale);
    glConvolutionParameterfv(GL_CONVOLUTION_1D, GL_CONVOLUTION_FILTER_BIAS, bias);
    glConvolutionFilter1D(GL_CONVOLUTION_1D, GL_RGBA, 2, GL_RGBA, GL_FLOAT, two);
    glGetConvolutionFilter(GL_CONVOLUTION_1D, GL_RGBA, GL_FLOAT, f);
    printf("scaled weights %g %g %g %g error %x\n", f[0], f[1], f[4], f[7], glGetError());
    glDisable(GL_CONVOLUTION_1D);

    glRasterPos2i(-1, -1);
    glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, row);
    glCopyConvolutionFilter2D(GL_CONVOLUTION_2D, GL_RGBA8, 0, 0, 2, 1);
    glGetConvolutionFilter(GL_CONVOLUTION_2D, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("copied filter", out, 8);

    glConvolutionFilter2D(GL_CONVOLUTION_1D, GL_RGBA, 1, 1, GL_RGBA, GL_FLOAT, two);
    printf("wrong target: error %x\n", glGetError());
    glConvolutionFilter2D(GL_CONVOLUTION_2D, 0x99, 1, 1, GL_RGBA, GL_FLOAT, two);
    printf("wrong format: error %x\n", glGetError());
    glConvolutionFilter2D(GL_CONVOLUTION_2D, GL_RGBA, -1, 1, GL_RGBA, GL_FLOAT, two);
    printf("negative: error %x\n", glGetError());
    glConvolutionFilter2D(GL_CONVOLUTION_2D, GL_RGBA, 12, 1, GL_RGBA, GL_FLOAT, f);
    printf("too wide: error %x\n", glGetError());
    glConvolutionParameterf(GL_CONVOLUTION_2D, GL_CONVOLUTION_FILTER_SCALE, 1);
    printf("one number for four: error %x\n", glGetError());
    glGetConvolutionFilter(GL_SEPARABLE_2D, GL_RGBA, GL_FLOAT, f);
    printf("separable as plain: error %x\n", glGetError());
    offscreen_close();
    return 0;
}
