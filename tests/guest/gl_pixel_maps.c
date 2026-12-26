// sdk: 10.6
// Pixel transfer: scale, bias and pixel maps for colors, indices, stencil values and depths, wherever images pass.
#include "gl_offscreen.h"

static const GLubyte source[16] = {0, 64, 128, 255, 10, 20, 30, 40, 100, 150, 200, 250, 255, 255, 255, 255};
static GLubyte out[4096];

static void show(const char *label, int n)
{
    printf("%s:", label);
    for (int k = 0; k < n; ++k) printf(" %d", out[k]);
    printf(" error %x\n", glGetError());
}

static void plain(void)
{
    static const GLenum scales[] = {GL_RED_SCALE, GL_GREEN_SCALE, GL_BLUE_SCALE, GL_ALPHA_SCALE, GL_DEPTH_SCALE};
    static const GLenum others[] = {GL_RED_BIAS, GL_GREEN_BIAS, GL_BLUE_BIAS, GL_ALPHA_BIAS, GL_DEPTH_BIAS, GL_MAP_COLOR, GL_MAP_STENCIL, GL_INDEX_SHIFT, GL_INDEX_OFFSET};
    for (int k = 0; k < 5; ++k) glPixelTransferf(scales[k], 1);
    for (int k = 0; k < 9; ++k) glPixelTransferf(others[k], 0);
}

static void set(int kind)
{
    static const GLfloat falling[4] = {1, 0.5, 0.25, 0};
    plain();
    if (kind & 1) {
        glPixelTransferf(GL_RED_SCALE, 2);
        glPixelTransferf(GL_GREEN_SCALE, 0.5);
        glPixelTransferf(GL_ALPHA_SCALE, -1);
    }
    if (kind & 2) {
        glPixelTransferf(GL_BLUE_BIAS, 0.25);
        glPixelTransferf(GL_RED_BIAS, -0.2);
        glPixelTransferi(GL_ALPHA_BIAS, 1);
    }
    if (kind & 4) {
        glPixelMapfv(GL_PIXEL_MAP_R_TO_R, 4, falling);
        glPixelTransferi(GL_MAP_COLOR, 1);
    }
}

static void maps(void)
{
    static const GLenum all[] = {GL_PIXEL_MAP_I_TO_I, GL_PIXEL_MAP_S_TO_S, GL_PIXEL_MAP_I_TO_R, GL_PIXEL_MAP_I_TO_G, GL_PIXEL_MAP_I_TO_B,
                                 GL_PIXEL_MAP_I_TO_A, GL_PIXEL_MAP_R_TO_R, GL_PIXEL_MAP_G_TO_G, GL_PIXEL_MAP_B_TO_B, GL_PIXEL_MAP_A_TO_A};
    static const GLfloat values[8] = {0, 0.25, 2.6, -1, 1, 0, 3, 7};
    GLint v;
    GLfloat f[256];
    GLuint u[256];
    GLushort s[256];
    glGetIntegerv(GL_MAX_PIXEL_MAP_TABLE, &v);
    printf("longest %d\n", v);
    for (int k = 0; k < 10; ++k) {
        GLint before, after;
        glGetIntegerv(all[k] + GL_PIXEL_MAP_I_TO_I_SIZE - GL_PIXEL_MAP_I_TO_I, &before);
        glGetPixelMapfv(all[k], f);
        printf("map %x: %d (%g)", all[k], before, f[0]);
        glPixelMapfv(all[k], 8, values);
        glGetIntegerv(all[k] + GL_PIXEL_MAP_I_TO_I_SIZE - GL_PIXEL_MAP_I_TO_I, &after);
        glGetPixelMapfv(all[k], f);
        glGetPixelMapuiv(all[k], u);
        glGetPixelMapusv(all[k], s);
        printf(" %d:", after);
        for (int i = 0; i < 8; ++i)
            if (i != 3) printf(" %g/%u/%u", f[i], u[i], s[i]);
        printf(" error %x\n", glGetError());
    }
    static const GLuint wide[4] = {0, 1073741824, 4294967295u, 5};
    static const GLushort narrow[4] = {0, 16384, 65535, 5};
    glPixelMapuiv(GL_PIXEL_MAP_G_TO_G, 4, wide);
    glPixelMapusv(GL_PIXEL_MAP_B_TO_B, 4, narrow);
    glPixelMapusv(GL_PIXEL_MAP_S_TO_S, 4, narrow);
    glGetPixelMapfv(GL_PIXEL_MAP_G_TO_G, f);
    printf("wide %g %g %g", f[0], f[1], f[2]);
    glGetPixelMapfv(GL_PIXEL_MAP_B_TO_B, f);
    printf(" narrow %g %g %g", f[0], f[1], f[2]);
    glGetPixelMapfv(GL_PIXEL_MAP_S_TO_S, f);
    printf(" stencil %g %g %g\n", f[0], f[1], f[2]);
    static const struct {
        GLenum map;
        GLsizei n;
    } wrong[] = {{GL_PIXEL_MAP_R_TO_R, 3}, {GL_PIXEL_MAP_I_TO_R, 3}, {GL_PIXEL_MAP_S_TO_S, 3}, {GL_PIXEL_MAP_R_TO_R, 0}, {GL_PIXEL_MAP_R_TO_R, -1}, {GL_PIXEL_MAP_R_TO_R, 512}, {0x1234, 4}};
    static const GLfloat many[512];
    for (int k = 0; k < 7; ++k) {
        glPixelMapfv(wrong[k].map, wrong[k].n, many);
        printf("map %x of %d: error %x\n", wrong[k].map, wrong[k].n, glGetError());
    }
}

static void colors(void)
{
    for (int kind = 0; kind < 8; ++kind) {
        printf("-- %d\n", kind);
        set(kind);
        glRasterPos2i(-1, -1);
        glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, source);
        plain();
        glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("draw", 16);
        glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, source);
        set(kind);
        glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("read", 16);
        glReadPixels(0, 0, 4, 1, GL_LUMINANCE, GL_UNSIGNED_BYTE, out);
        show("read luminance", 4);
        glReadPixels(0, 0, 4, 1, GL_BGR, GL_UNSIGNED_BYTE, out);
        show("read bgr", 12);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, source);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("texture", 16);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 1, 0, 2, 1, GL_RGBA, GL_UNSIGNED_BYTE, source + 8);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("part", 16);
        glTexImage1D(GL_TEXTURE_1D, 0, GL_LUMINANCE8, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, source);
        glGetTexImage(GL_TEXTURE_1D, 0, GL_RED, GL_UNSIGNED_BYTE, out);
        show("luminance", 4);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, 4, 1);
        glCopyTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, 0, 0, 4, 1, 0);
        glRasterPos2f(-1, 0);
        glCopyPixels(0, 0, 4, 1, GL_COLOR);
        plain();
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("copied part", 16);
        glGetTexImage(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("copied", 16);
        glReadPixels(0, 8, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
        show("copied pixels", 16);
    }
}

static void indices(void)
{
    static const GLfloat levels[4] = {1, 0.6, 0.2, 0};
    static const GLuint stencils[4] = {4, 3, 2, 1};
    static const GLubyte index[4] = {0, 1, 2, 3}, bits[1] = {0x50};
    static const GLfloat depths[4] = {0, 0.25, 0.5, 1};
    GLfloat f[8];
    for (int k = 0; k < 4; ++k) glPixelMapfv(GL_PIXEL_MAP_I_TO_R + k, 4, levels);
    glPixelMapuiv(GL_PIXEL_MAP_S_TO_S, 4, stencils);
    glRasterPos2i(-1, -1);
    glDrawPixels(4, 1, GL_COLOR_INDEX, GL_UNSIGNED_BYTE, index);
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("indices", 16);
    glDrawPixels(4, 1, GL_COLOR_INDEX, GL_BITMAP, bits);
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("bits", 16);
    glPixelTransferi(GL_INDEX_SHIFT, 1);
    glPixelTransferi(GL_INDEX_OFFSET, 1);
    glDrawPixels(4, 1, GL_COLOR_INDEX, GL_UNSIGNED_BYTE, index);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 1, 0, GL_COLOR_INDEX, GL_UNSIGNED_BYTE, index);
    plain();
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("shifted", 16);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("shifted texture", 16);

    glDrawPixels(4, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, index);
    glReadPixels(0, 0, 5, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, out);
    show("stencil", 5);
    glPixelTransferi(GL_MAP_STENCIL, 1);
    glDrawPixels(4, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, index);
    plain();
    glReadPixels(0, 0, 5, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, out);
    show("stencil mapped", 5);
    glPixelTransferi(GL_INDEX_SHIFT, 1);
    glPixelTransferi(GL_INDEX_OFFSET, 3);
    glReadPixels(0, 0, 5, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, out);
    show("stencil read", 5);
    glRasterPos2f(-1, 0);
    glPixelZoom(2, 2);
    glCopyPixels(0, 0, 4, 1, GL_STENCIL);
    glPixelZoom(1, 1);
    plain();
    glReadPixels(0, 8, 9, 2, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, out);
    show("stencil copied", 18);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glColorMask(0, 0, 0, 0);
    glRasterPos2i(-1, -1);
    glPixelTransferf(GL_DEPTH_SCALE, 0.5);
    glPixelTransferf(GL_DEPTH_BIAS, 0.25);
    glDrawPixels(4, 1, GL_DEPTH_COMPONENT, GL_FLOAT, depths);
    plain();
    glReadPixels(0, 0, 5, 1, GL_DEPTH_COMPONENT, GL_FLOAT, f);
    printf("depth %.4f %.4f %.4f %.4f %.4f error %x\n", f[0], f[1], f[2], f[3], f[4], glGetError());
    glPixelTransferf(GL_DEPTH_SCALE, 2);
    glReadPixels(0, 0, 4, 1, GL_DEPTH_COMPONENT, GL_FLOAT, f);
    printf("depth read %.4f %.4f %.4f %.4f error %x\n", f[0], f[1], f[2], f[3], glGetError());
    glRasterPos2f(-1, 0);
    glPixelTransferf(GL_DEPTH_SCALE, 0.5);
    glCopyPixels(0, 0, 4, 1, GL_DEPTH);
    plain();
    glReadPixels(0, 8, 4, 1, GL_DEPTH_COMPONENT, GL_FLOAT, f);
    printf("depth copied %.4f %.4f %.4f %.4f error %x\n", f[0], f[1], f[2], f[3], glGetError());
    glColorMask(1, 1, 1, 1);
    glDepthFunc(GL_LESS);
    glColor3f(0, 1, 0);
    glRasterPos3f(-1, -1, 0);
    static const GLfloat nearer[4] = {0.2, 0.5, 0.4, 0.9};
    glDrawPixels(4, 1, GL_DEPTH_COMPONENT, GL_FLOAT, nearer);
    glReadPixels(0, 0, 4, 1, GL_RGB, GL_UNSIGNED_BYTE, out);
    show("where depths pass", 12);
    glReadPixels(0, 0, 4, 1, GL_DEPTH_COMPONENT, GL_FLOAT, f);
    printf("depth left %.4f %.4f %.4f %.4f error %x\n", f[0], f[1], f[2], f[3], glGetError());
    glDisable(GL_DEPTH_TEST);
}

static void state(void)
{
    GLfloat scale;
    GLint shift, map;
    glPixelTransferf(0x1234, 1);
    printf("wrong name error %x\n", glGetError());
    glPixelTransferf(GL_RED_SCALE, 2.5);
    glPixelTransferi(GL_INDEX_SHIFT, -1);
    glPixelTransferi(GL_MAP_COLOR, 5);
    glPushAttrib(GL_PIXEL_MODE_BIT);
    plain();
    glPopAttrib();
    glGetFloatv(GL_RED_SCALE, &scale);
    glGetIntegerv(GL_INDEX_SHIFT, &shift);
    glGetIntegerv(GL_MAP_COLOR, &map);
    printf("restored %g %d %d error %x\n", scale, shift, map, glGetError());
    plain();
    GLuint list = glGenLists(1);
    GLubyte image[24];
    memset(image, 99, sizeof(image));
    memcpy(image + 4, source, 16);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 1);
    glNewList(list, GL_COMPILE);
    glPixelTransferf(GL_GREEN_BIAS, 0.4);
    glDrawPixels(4, 1, GL_RGBA, GL_UNSIGNED_BYTE, image);
    glPixelTransferf(GL_GREEN_BIAS, 0);
    glEndList();
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    memset(image, 0, sizeof(image));
    glRasterPos2i(-1, -1);
    glCallList(list);
    glReadPixels(0, 0, 4, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
    show("from a list", 16);
    GLfloat bias;
    glGetFloatv(GL_GREEN_BIAS, &bias);
    printf("bias %g error %x\n", bias, glGetError());
    glPixelStorei(GL_PACK_SWAP_BYTES, 1);
    glReadPixels(0, 0, 2, 1, GL_RGBA, GL_UNSIGNED_SHORT, out);
    show("swapped", 16);
    glPixelStorei(GL_PACK_SWAP_BYTES, 0);
}

int main(void)
{
    printf("context %d\n", offscreen_open(16, 16, 1, 0));
    maps();
    colors();
    indices();
    state();
    offscreen_close();
    return 0;
}
