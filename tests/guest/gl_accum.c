// sdk: 10.6
// The accumulation buffer. The expected results are those of Apple's OpenGL in a window; 32Silicon's stand-in for a pixel buffer has none
// there, so this test fails with S32_MGL=0.
#include "gl_offscreen.h"

static unsigned char pixels[32 * 32 * 4];

static void bits(const char *label)
{
    static const GLenum names[] = {GL_ACCUM_RED_BITS, GL_ACCUM_GREEN_BITS, GL_ACCUM_BLUE_BITS, GL_ACCUM_ALPHA_BITS};
    GLfloat c[4];
    printf("%s: bits", label);
    for (int k = 0; k < 4; ++k) {
        GLint v = -1;
        glGetIntegerv(names[k], &v);
        printf(" %d", v);
    }
    glGetFloatv(GL_ACCUM_CLEAR_VALUE, c);
    printf(" clear value %.2f %.2f %.2f %.2f error %x\n", c[0], c[1], c[2], c[3], glGetError());
}

static void show(const char *label)
{
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    const unsigned char *a = pixels + (3 * 32 + 3) * 4, *b = pixels + (20 * 32 + 20) * 4;
    printf("%s: %d %d %d %d | %d %d %d %d error %x\n", label, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], glGetError());
}

static void corner(const char *label)
{
    glReadPixels(3, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    printf("%s: %d %d %d %d error %x\n", label, pixels[0], pixels[1], pixels[2], pixels[3], glGetError());
}

static void accum(const char *label, GLenum op, GLfloat value)
{
    glAccum(op, value);
    GLenum error = glGetError();
    printf("%s %g error %x; ", label, value, error);
}

static void run(int size)
{
    GLint value = -1;
    printf("size %d context %d\n", size, offscreen_open(32, 32, 1, size));
    CGLDescribePixelFormat(offscreen_format, 0, kCGLPFAAccumSize, &value);
    printf("format %d\n", value);
    bits("start");
    glClearAccum(2, -3, 0.5f, 0.25f);
    bits("clear value set");
    glClear(GL_ACCUM_BUFFER_BIT);
    printf("cleared error %x\n", glGetError());
    accum("return", GL_RETURN, 1);
    show("cleared");
    accum("return", GL_RETURN, 0.5f);
    show("half of it");
    glClearColor(0.2f, 0.4f, 0.6f, 0.8f);
    glClear(GL_COLOR_BUFFER_BIT);
    accum("load", GL_LOAD, 0.5f);
    accum("return", GL_RETURN, 1);
    show("loaded");
    glClear(GL_COLOR_BUFFER_BIT);
    accum("accum", GL_ACCUM, 0.5f);
    accum("return", GL_RETURN, 1);
    show("accumulated");
    accum("mult", GL_MULT, 0.5f);
    accum("return", GL_RETURN, 1);
    show("multiplied");
    accum("add", GL_ADD, 0.25f);
    accum("return", GL_RETURN, 1);
    show("added");
    accum("add", GL_ADD, -0.5f);
    accum("return", GL_RETURN, 1);
    show("below zero");
    accum("return", GL_RETURN, -1);
    show("negated");
    accum("load", GL_LOAD, 4);
    accum("mult", GL_MULT, 4);
    accum("return", GL_RETURN, 1 / 16.0f);
    show("beyond one");

    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glColorMask(1, 0, 1, 0);
    glClearAccum(0.5f, 0.5f, 0.5f, 0.5f);
    glClear(GL_ACCUM_BUFFER_BIT);
    accum("return", GL_RETURN, 1);
    show("color mask");
    glColorMask(1, 1, 1, 1);
    accum("return", GL_RETURN, 1);
    show("no color mask");
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 10, 10);
    glClearAccum(0.25f, 0.25f, 0.25f, 0.25f);
    glClear(GL_ACCUM_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    accum("return", GL_RETURN, 1);
    show("clear with a scissor");
    glEnable(GL_SCISSOR_TEST);
    accum("add", GL_ADD, 0.25f);
    accum("mult", GL_MULT, 0.5f);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    accum("accum", GL_ACCUM, 0.25f);
    accum("return", GL_RETURN, 1);
    glDisable(GL_SCISSOR_TEST);
    show("everything with a scissor");
    accum("return", GL_RETURN, 1);
    show("without it");
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_NEVER);
    accum("return", GL_RETURN, 1);
    show("blending does not count");
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    glPushAttrib(GL_ACCUM_BUFFER_BIT);
    glClearAccum(1, 1, 1, 1);
    glPopAttrib();
    bits("popped");
    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glClearAccum(0, 1, 0, 1);
    glClear(GL_ACCUM_BUFFER_BIT);
    glAccum(GL_RETURN, 1);
    glEndList();
    bits("compiled");
    glCallList(list);
    show("called");
    glBegin(GL_POINTS);
    glAccum(GL_ADD, 1);
    glEnd();
    printf("inside glBegin error %x\n", glGetError());

    GLuint framebuffer, texture, names[4];
    glGenFramebuffersEXT(1, &framebuffer);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 32, 32, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    bits("a framebuffer object");
    accum("accum", GL_ACCUM, 1);
    glClear(GL_ACCUM_BUFFER_BIT);
    printf("clear error %x\n", glGetError());
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    glSelectBuffer(4, names);
    /* After this, Apple's OpenGL still returns only what the disabled scissor covers. */
    glRenderMode(GL_SELECT);
    accum("add while selecting", GL_ADD, 0.1f);
    glRenderMode(GL_RENDER);
    glClear(GL_COLOR_BUFFER_BIT);
    accum("return", GL_RETURN, 1);
    corner("after that");
    glEnable(GL_RASTERIZER_DISCARD_EXT);
    accum("add while discarding", GL_ADD, 0.2f);
    glDisable(GL_RASTERIZER_DISCARD_EXT);
    glClear(GL_COLOR_BUFFER_BIT);
    accum("return", GL_RETURN, 1);
    corner("after that");

    glMatrixMode(GL_MODELVIEW);
    for (int k = 0; k < 4; ++k) {
        glClear(GL_COLOR_BUFFER_BIT);
        glColor4f(1, 1, 1, 1);
        glRectf(-1 + k * 0.25f, -1, -0.5f + k * 0.25f, 1);
        glAccum(k ? GL_ACCUM : GL_LOAD, 0.25f);
    }
    glAccum(GL_RETURN, 1);
    glReadPixels(0, 9, 32, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    printf("four moving pictures:");
    for (int k = 0; k < 32; k += 2) printf(" %d", pixels[k * 4 + 1]);
    printf(" error %x\n", glGetError());
    offscreen_close();
}

int main(void)
{
    run(0);
    run(64);
    return 0;
}
