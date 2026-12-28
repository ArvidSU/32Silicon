// sdk: 10.6
// sRGB is switched on and off between draws that write colors and draws that only write depths or stencil values.
#include "gl_offscreen.h"

enum { SIZE = 32 };

static void quad(float z, float x0, float x1)
{
    glBegin(GL_QUADS);
    glVertex3f(x0, -1, z); glVertex3f(x1, -1, z); glVertex3f(x1, 1, z); glVertex3f(x0, 1, z);
    glEnd();
}

static void show(const char *what, GLuint from, GLuint to)
{
    unsigned char p[SIZE * 4];
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, from);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, to);
    glBlitFramebufferEXT(0, 0, SIZE, SIZE, 0, 0, SIZE, SIZE, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, to);
    glReadPixels(0, SIZE / 2, SIZE, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%-34s", what);
    for (int x = 2; x < SIZE; x += 8) printf(" %3d,%3d,%3d,%3d", p[x * 4], p[x * 4 + 1], p[x * 4 + 2], p[x * 4 + 3]);
    printf("  error %x\n", glGetError());
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, from);
}

static void srgb(int on) { (on ? glEnable : glDisable)(GL_FRAMEBUFFER_SRGB_EXT); }
static void colors(int on) { glColorMask((GLboolean)on, (GLboolean)on, (GLboolean)on, (GLboolean)on); }

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    static const struct { GLenum format; int samples; const char *name; } kinds[] = {
        {GL_SRGB8_ALPHA8_EXT, 2, "srgb, 2 samples"}, {GL_SRGB8_ALPHA8_EXT, 0, "srgb"}, {GL_RGBA8, 0, "not srgb"}};
    for (int k = 0; k < 3; ++k) {
        GLuint f[2], r[2], t;
        glGenFramebuffersEXT(2, f);
        glGenRenderbuffersEXT(2, r);
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint)kinds[k].format, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, f[1]);
        glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, t, 0);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, f[0]);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, r[0]);
        glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, kinds[k].samples, kinds[k].format, SIZE, SIZE);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, r[0]);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, r[1]);
        glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, kinds[k].samples, GL_DEPTH24_STENCIL8_EXT, SIZE, SIZE);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, r[1]);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, r[1]);
        printf("%s: framebuffer %x\n", kinds[k].name, glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT));
        glViewport(0, 0, SIZE, SIZE);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_DEPTH_TEST);

        srgb(1);
        colors(1);
        glClearColor(0.5f, 0.25f, 0.125f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glColor4f(0.25f, 0.5f, 0.75f, 0.5f);
        quad(0, -1, -0.5f);
        srgb(0);
        colors(0);
        quad(-0.5f, 0, 0.5f); // only depths
        srgb(1);
        colors(1);
        glColor4f(0.75f, 0.5f, 0.25f, 1);
        quad(-0.25f, -0.5f, 1);
        show("depths between colors", f[0], f[1]);

        srgb(0);
        colors(0);
        quad(-0.5f, 0.5f, 1);
        colors(1); // the switch from before counts now
        glColor4f(0.75f, 0.5f, 0.25f, 1);
        quad(-0.75f, -1, 0);
        show("colors after the depths", f[0], f[1]);

        srgb(1);
        quad(-0.8f, -1, -0.5f);
        srgb(0);
        colors(0);
        quad(-0.9f, -1, -0.5f);
        srgb(1);
        colors(1);
        quad(-0.95f, 0, 0.5f);
        srgb(0);
        glClear(GL_DEPTH_BUFFER_BIT); // no colors either
        srgb(1);
        glColor4f(0.1f, 0.2f, 0.3f, 1);
        quad(0.5f, 0.5f, 1);
        show("a depth clear in between", f[0], f[1]);

        srgb(1);
        glColor4f(0.6f, 0.6f, 0.6f, 1);
        quad(0.4f, -1, 0);
        srgb(0);
        colors(0);
        quad(0.3f, -1, 0);
        colors(1);
        glEnable(GL_SCISSOR_TEST);
        glScissor(8, 0, 16, SIZE);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        show("a color clear after the switch", f[0], f[1]);

        srgb(0);
        glPushAttrib(GL_ENABLE_BIT);
        srgb(1);
        glClear(GL_DEPTH_BUFFER_BIT);
        quad(0, -1, 0);
        glPopAttrib();
        quad(0, 0, 1);
        show("switched back by glPopAttrib", f[0], f[1]);

        srgb(1);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glColor4f(0.1f, 0.1f, 0.1f, 0);
        quad(0, -1, 1);
        srgb(0);
        colors(0);
        quad(0, -1, 1);
        glColorMask(GL_TRUE, GL_FALSE, GL_FALSE, GL_FALSE);
        quad(0, -1, 1);
        srgb(1);
        glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_FALSE);
        quad(0, -1, 1);
        glDisable(GL_BLEND);
        colors(1);
        show("added with some channels masked", f[0], f[1]);
        glDisable(GL_DEPTH_TEST);
        srgb(0);
    }
    return 0;
}
