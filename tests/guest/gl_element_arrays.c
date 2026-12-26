// sdk: 10.6
// GL_APPLE_element_array: draws take their indices from an element pointer.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static unsigned char out[32 * 32 * 4];

static void grid(const char *label)
{
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, out);
    int count = 0, x0 = 99, y0 = 99, x1 = -1, y1 = -1;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const unsigned char *p = out + (y * 32 + x) * 4;
            if (!(p[0] | p[1] | p[2])) continue;
            ++count;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    printf("%s: %d pixels x %d to %d y %d to %d error %x\n", label, count, x0, x1, y0, y1, glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFAPBuffer, 0};
    CGLPixelFormatObj format = NULL;
    GLint n = 0;
    CGLChoosePixelFormat(attributes, &format, &n);
    CGLContextObj ctx = NULL;
    CGLCreateContext(format, NULL, &ctx);
    CGLPBufferObj buffer = NULL;
    CGLCreatePBuffer(32, 32, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, 0, &buffer);
    CGLSetPBuffer(ctx, buffer, 0, 0, 0);
    printf("context %d\n", CGLSetCurrentContext(ctx) == kCGLNoError);
    printf("element arrays %d\n", strstr((const char *)glGetString(GL_EXTENSIONS), "GL_APPLE_element_array") != NULL);
    glViewport(0, 0, 32, 32);
    glMatrixMode(GL_PROJECTION);
    glOrtho(0, 32, 0, 32, -1, 1);
    glClear(GL_COLOR_BUFFER_BIT);

    static const GLfloat corners[] = {0, 0, 4, 0, 0, 4, 4, 4, 10, 10, 13, 10, 10, 13, 13, 13, 20, 20, 30, 20, 20, 22, 30, 22};
    static const GLushort shorts[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    static const GLuint longs[] = {8, 9, 10, 11, 0, 1, 2, 3};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glElementPointerAPPLE(GL_UNSIGNED_SHORT, shorts);
    glEnableClientState(GL_ELEMENT_ARRAY_APPLE);
    printf("enabled %d error %x\n", glIsEnabled(GL_ELEMENT_ARRAY_APPLE), glGetError());
    glDrawElementArrayAPPLE(GL_TRIANGLE_STRIP, 0, 4);
    grid("first four");
    glDrawElementArrayAPPLE(GL_TRIANGLE_STRIP, 4, 4);
    grid("next four");
    glDrawRangeElementArrayAPPLE(GL_TRIANGLE_STRIP, 8, 11, 8, 4);
    grid("a range");
    static const GLint first[] = {0, 8};
    static const GLsizei count[] = {4, 4};
    glMultiDrawElementArrayAPPLE(GL_TRIANGLE_STRIP, first, count, 2);
    grid("two");
    glMultiDrawRangeElementArrayAPPLE(GL_TRIANGLE_STRIP, 0, 11, first, count, 2);
    grid("two in a range");
    glElementPointerAPPLE(GL_UNSIGNED_INT, longs);
    glDrawElementArrayAPPLE(GL_TRIANGLE_STRIP, 0, 4);
    grid("longs");
    glDisableClientState(GL_ELEMENT_ARRAY_APPLE);
    printf("disabled %d\n", glIsEnabled(GL_ELEMENT_ARRAY_APPLE));
    GLint filter = 0;
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    static const GLint nearest[] = {GL_NEAREST};
    glTexParameterIivEXT(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest);
    glGetTexParameterIivEXT(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &filter);
    printf("filter %x error %x\n", filter, glGetError());
    GLdouble plane[4] = {9, 9, 9, 9};
    glGetTexGendv(GL_S, GL_OBJECT_PLANE, plane);
    printf("plane %.0f %.0f %.0f %.0f error %x\n", plane[0], plane[1], plane[2], plane[3], glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPBuffer(buffer);
    CGLDestroyPixelFormat(format);
    return 0;
}
