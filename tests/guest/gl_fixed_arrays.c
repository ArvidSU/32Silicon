// Client-side vertex arrays in a legacy context: doubles, odd strides, short and byte types, array elements,
// range draws, mixed buffer and client arrays, generic attribute 0 inside begin/end and batched immediate mode
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

enum { W = 64, H = 64 };

static unsigned px(int x, int y)
{
    unsigned char p[4] = {0};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return (unsigned)(p[0] & ~3) << 24 | (unsigned)(p[1] & ~3) << 16 | (unsigned)(p[2] & ~3) << 8 | (unsigned)(p[3] & ~3);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj ctx = NULL;
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);
    GLuint fbo, color;
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, W, H);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glViewport(0, 0, W, H);
    glMatrixMode(GL_PROJECTION);
    glOrtho(0, W, 0, H, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);

    static const GLdouble dverts[] = {2, 2, 14, 2, 14, 14, 2, 14};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_DOUBLE, 0, dverts);
    glColor3f(1, 0, 0);
    glDrawArrays(GL_QUADS, 0, 4);

    static const GLshort sverts[] = {18, 2, 7, 30, 2, 7, 30, 14, 7, 18, 14, 7};
    static const GLubyte rgb[] = {0, 255, 0, 0, 255, 0, 0, 255, 0, 0, 255, 0};
    glVertexPointer(2, GL_SHORT, 3 * sizeof(GLshort), sverts);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(3, GL_UNSIGNED_BYTE, 0, rgb);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    glDisableClientState(GL_COLOR_ARRAY);

    static const GLfloat many[] = {0, 0, 0, 0, 34, 2, 46, 2, 46, 14, 34, 14};
    static const GLuint big_indices[] = {2, 3, 4, 2, 4, 5};
    glVertexPointer(2, GL_FLOAT, 0, many);
    glColor3f(0, 0, 1);
    glDrawRangeElements(GL_TRIANGLES, 2, 5, 6, GL_UNSIGNED_INT, big_indices);

    glColor3f(1, 1, 0);
    glBegin(GL_QUADS);
    glArrayElement(2);
    glArrayElement(3);
    glArrayElement(4);
    glArrayElement(5);
    glEnd();
    printf("double %08x short fan %08x range %08x\n", px(8, 8), px(24, 8), px(40, 4));

    glClear(GL_COLOR_BUFFER_BIT);
    GLuint vbo;
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    static const GLfloat bverts[] = {2, 18, 30, 18, 30, 30, 2, 30};
    glBufferData(GL_ARRAY_BUFFER, sizeof(bverts), bverts, GL_STATIC_DRAW);
    glVertexPointer(2, GL_FLOAT, 0, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    static const GLfloat colors[] = {1, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1};
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_FLOAT, 0, colors);
    static const GLubyte quad_indices[] = {0, 1, 2, 3};
    glDrawElements(GL_QUADS, 4, GL_UNSIGNED_BYTE, quad_indices);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    printf("buffer positions with client colours %08x\n", px(16, 24));

    glColor3f(0, 1, 1);
    glBegin(GL_TRIANGLES);
    glVertexAttrib2f(0, 34, 18);
    glVertexAttrib2f(0, 62, 18);
    glVertexAttrib2f(0, 34, 46);
    glEnd();
    printf("generic attribute 0 %08x\n", px(38, 22));

    glClear(GL_COLOR_BUFFER_BIT);
    for (int k = 0; k < 16; ++k) {
        glColor3f((k & 1) ? 1.0f : 0.0f, (k & 2) ? 1.0f : 0.0f, (k & 4) ? 1.0f : 0.0f);
        glBegin(GL_QUADS);
        float x = (float)(k % 4) * 16, y = (float)(k / 4) * 16;
        glVertex2f(x + 1, y + 1);
        glVertex2f(x + 15, y + 1);
        glVertex2f(x + 15, y + 15);
        glVertex2f(x + 1, y + 15);
        glEnd();
    }
    printf("batched quads %08x %08x %08x %08x\n", px(8, 8), px(24, 8), px(40, 24), px(56, 56));
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glColor3f(0.25f, 0.25f, 0.25f);
    for (int k = 0; k < 3; ++k) {
        glBegin(GL_TRIANGLE_STRIP);
        glVertex2f(0, 0);
        glVertex2f(64, 0);
        glVertex2f(0, 64);
        glVertex2f(64, 64);
        glEnd();
    }
    glDisable(GL_BLEND);
    printf("blended passes %08x\n", px(8, 8));
    printf("final error %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(format);
    return 0;
}
