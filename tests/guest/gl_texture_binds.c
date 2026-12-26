#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>

static unsigned pixel(void)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

static void fill(GLuint texture, unsigned char r, unsigned char g, unsigned char b)
{
    unsigned char texels[4 * 4 * 4];
    for (int k = 0; k < 16; ++k) {
        texels[4 * k] = r;
        texels[4 * k + 1] = g;
        texels[4 * k + 2] = b;
        texels[4 * k + 3] = 255;
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

static unsigned draw(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex2f(-1, -1);
    glTexCoord2f(1, 0);
    glVertex2f(1, -1);
    glTexCoord2f(1, 1);
    glVertex2f(1, 1);
    glTexCoord2f(0, 1);
    glVertex2f(-1, 1);
    glEnd();
    return pixel();
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj context = NULL;
    printf("create %d\n", CGLCreateContext(format, NULL, &context));
    CGLSetCurrentContext(context);
    GLuint target, framebuffer;
    glGenTextures(1, &target);
    glBindTexture(GL_TEXTURE_2D, target);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffersEXT(1, &framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, target, 0);
    glViewport(0, 0, 16, 16);

    GLuint red, green, blue;
    glGenTextures(1, &red);
    glGenTextures(1, &green);
    fill(red, 255, 0, 0);
    fill(green, 0, 255, 0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, red);
    printf("red %08x\n", draw());
    glBindTexture(GL_TEXTURE_2D, red);
    printf("red again %08x\n", draw());
    glBindTexture(GL_TEXTURE_2D, green);
    printf("green %08x\n", draw());

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, red);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, green);
    printf("unit 0 keeps green %08x\n", draw());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);

    glDeleteTextures(1, &green);
    GLint bound = -1;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    printf("deleting the bound texture unbinds it %d\n", bound);
    glGenTextures(1, &blue);
    fill(blue, 0, 0, 255);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindTexture(GL_TEXTURE_2D, blue);
    printf("a new texture %s the old name: %08x\n", blue == green ? "reusing" : "not reusing", draw());

    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glBindTexture(GL_TEXTURE_2D, red);
    glEndList();
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    printf("compiling does not bind %d\n", (GLuint)bound == blue);
    glBindTexture(GL_TEXTURE_2D, blue);
    printf("still blue %08x\n", draw());
    glCallList(list);
    printf("the list binds red %08x\n", draw());
    glBindTexture(GL_TEXTURE_2D, blue);
    printf("blue after the list %08x\n", draw());

    glPushAttrib(GL_TEXTURE_BIT);
    glBindTexture(GL_TEXTURE_2D, red);
    printf("red inside the attribute push %08x\n", draw());
    glPopAttrib();
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    printf("the pop restores blue %d\n", (GLuint)bound == blue);
    glBindTexture(GL_TEXTURE_2D, red);
    printf("red after the pop %08x\n", draw());

    glPushAttrib(GL_TEXTURE_BIT);
    glActiveTexture(GL_TEXTURE1);
    glPopAttrib();
    GLint active = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glBindTexture(GL_TEXTURE_2D, blue);
    printf("active unit after the pop %d, blue %08x\n", active - GL_TEXTURE0, draw());
    printf("errors %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
