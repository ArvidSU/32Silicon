#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CGLContextObj offscreen_context;
static CGLPBufferObj offscreen_buffer;
static CGLPixelFormatObj offscreen_format;

static int offscreen_open(int width, int height, int stencil, int accum)
{
    CGLPixelFormatAttribute attributes[16] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFADepthSize, 24, kCGLPFAPBuffer};
    int k = 7;
    if (stencil) {
        attributes[k++] = kCGLPFAStencilSize;
        attributes[k++] = 8;
    }
    if (accum) {
        attributes[k++] = kCGLPFAAccumSize;
        attributes[k++] = accum;
    }
    GLint n = 0;
    CGLChoosePixelFormat(attributes, &offscreen_format, &n);
    if (!offscreen_format || CGLCreateContext(offscreen_format, NULL, &offscreen_context)) return 0;
    CGLCreatePBuffer(width, height, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, 0, &offscreen_buffer);
    CGLSetPBuffer(offscreen_context, offscreen_buffer, 0, 0, 0);
    if (CGLSetCurrentContext(offscreen_context)) return 0;
    glViewport(0, 0, width, height);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | (stencil ? GL_STENCIL_BUFFER_BIT : 0));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    return 1;
}

static void offscreen_close(void)
{
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(offscreen_context);
    CGLDestroyPBuffer(offscreen_buffer);
    CGLDestroyPixelFormat(offscreen_format);
}
