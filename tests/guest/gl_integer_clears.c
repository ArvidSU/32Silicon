// sdk: 10.6
// glClearColorIi and glClearColorIui on integer textures.
#include "gl_offscreen.h"

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    static const GLenum formats[] = {GL_RGBA8I_EXT, GL_RGBA8UI_EXT, GL_RGBA16I_EXT, GL_RGBA16UI_EXT, GL_RGBA32I_EXT, GL_RGBA32UI_EXT};
    GLuint framebuffer;
    GLboolean integers = 9;
    glGenFramebuffersEXT(1, &framebuffer);
    glGetBooleanv(GL_RGBA_INTEGER_MODE_EXT, &integers);
    printf("integers %d\n", integers);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glBindTexture(GL_TEXTURE_2D, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glClearColor(0.25f, 0.5f, 0.75f, 1);
    for (int k = 0; k < 6; ++k) {
        GLint p[4] = {9, 9, 9, 9};
        GLuint u[4] = {9, 9, 9, 9};
        glTexImage2D(GL_TEXTURE_2D, 0, formats[k], 4, 4, 0, GL_RGBA_INTEGER_EXT, GL_INT, NULL);
        glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, 1, 0);
        if (k & 1) glClearColorIuiEXT(1, 200, 300, 70000);
        else glClearColorIiEXT(-1, -200, 300, 70000);
        glClear(GL_COLOR_BUFFER_BIT);
        glReadPixels(1, 1, 1, 1, GL_RGBA_INTEGER_EXT, GL_INT, p);
        glReadPixels(1, 1, 1, 1, GL_RGBA_INTEGER_EXT, GL_UNSIGNED_INT, u);
        glGetBooleanv(GL_RGBA_INTEGER_MODE_EXT, &integers);
        printf("%x integers %d: %d %d %d %d | %u %u %u %u error %x\n", formats[k], integers, p[0], p[1], p[2], p[3], u[0], u[1], u[2], u[3],
               glGetError());
    }
    GLfloat color[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, color);
    printf("clear color %.2f %.2f %.2f %.2f\n", color[0], color[1], color[2], color[3]);
    unsigned char p[4];
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    glClearColor(0.2f, 0.4f, 0.6f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("ordinary clear %d %d %d %d error %x\n", p[0], p[1], p[2], p[3], glGetError());
    offscreen_close();
    return 0;
}
