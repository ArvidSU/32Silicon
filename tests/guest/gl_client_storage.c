#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>

static void show(const char *label)
{
    GLint i = -1;
    GLboolean b = 7;
    GLfloat f = -1;
    glGetIntegerv(GL_UNPACK_CLIENT_STORAGE_APPLE, &i);
    glGetBooleanv(GL_UNPACK_CLIENT_STORAGE_APPLE, &b);
    glGetFloatv(GL_UNPACK_CLIENT_STORAGE_APPLE, &f);
    printf("%s %d %d %.0f\n", label, i, b, f);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, 0};
    CGLPixelFormatObj format;
    GLint screens;
    CGLContextObj ctx;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);
    show("at first");
    glPixelStorei(GL_UNPACK_CLIENT_STORAGE_APPLE, GL_TRUE);
    show("on");
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glPixelStorei(GL_UNPACK_CLIENT_STORAGE_APPLE, GL_FALSE);
    show("off");
    glPopClientAttrib();
    show("popped");
    printf("error %x\n", glGetError());
    return 0;
}
