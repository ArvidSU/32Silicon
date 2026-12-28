#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

/* Buffers that a game with OpenGL's multithreaded engine deletes right after drawing from them, while bound or not, and whose
   names it uses again at once. Every rectangle has to show what its buffer held when it was drawn. */

enum { SIZE = 64, CELLS = 16, CORNERS = 12 * sizeof(float) };

static void rectangle(float *v, int cell, int row)
{
    float w = 2.0f / CELLS, x = -1 + w * (float)cell, y = -1 + w * (float)row;
    const float corners[12] = {x, y, x + w, y, x + w, y + w, x, y, x + w, y + w, x, y + w};
    memcpy(v, corners, sizeof(corners));
}

static int cells(int row)
{
    int found = 0;
    for (int c = 0; c < CELLS; ++c) {
        unsigned char p[4] = {0};
        glReadPixels(c * SIZE / CELLS + 2, row * SIZE / CELLS + 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        if (p[0] == c * 15 && p[1] == 255 - c * 15 && p[2] == 51) ++found;
    }
    return found;
}

static void draw(int c)
{
    glVertexPointer(2, GL_FLOAT, 0, NULL);
    glColor4ub((GLubyte)(c * 15), (GLubyte)(255 - c * 15), 51, 255);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    CGLContextObj context;
    GLint screens = 0;
    float v[12];
    GLuint texture, framebuffer, b[4];
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);
    printf("engine %d\n", CGLEnable(context, kCGLCEMPEngine));
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffersEXT(1, &framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, SIZE, SIZE);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnableClientState(GL_VERTEX_ARRAY);

    for (int c = 0; c < CELLS; ++c) {
        GLuint one;
        glGenBuffers(1, &one);
        glBindBuffer(GL_ARRAY_BUFFER, one);
        rectangle(v, c, 0);
        glBufferData(GL_ARRAY_BUFFER, CORNERS, v, GL_STREAM_DRAW);
        draw(c);
        if (c % 2) glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDeleteBuffers(1, &one);
    }
    printf("a buffer for every draw: %d\n", cells(0));

    for (int c = 0; c < CELLS; ++c) {
        const GLuint mine = 777;
        glBindBuffer(GL_ARRAY_BUFFER, mine);
        rectangle(v, c, 1);
        glBufferData(GL_ARRAY_BUFFER, CORNERS, NULL, GL_STREAM_DRAW);
        void *to = glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
        if (to) memcpy(to, v, CORNERS);
        glUnmapBuffer(GL_ARRAY_BUFFER);
        draw(c);
        glDeleteBuffers(1, &mine);
    }
    printf("the same name again and again: %d\n", cells(1));

    for (int c = 0; c < CELLS; c += 4) {
        glGenBuffers(4, b);
        for (int k = 0; k < 4; ++k) {
            glBindBuffer(GL_ARRAY_BUFFER, b[k]);
            rectangle(v, c + k, 2);
            glBufferData(GL_ARRAY_BUFFER, CORNERS, v, GL_STATIC_DRAW);
        }
        for (int k = 3; k >= 0; --k) {
            glBindBuffer(GL_ARRAY_BUFFER, b[k]);
            draw(c + k);
        }
        glDeleteBuffers(4, b);
    }
    printf("four at once: %d\n", cells(2));

    GLint bound = -1;
    glGenBuffers(1, b);
    glBindBuffer(GL_ARRAY_BUFFER, b[0]);
    glBufferData(GL_ARRAY_BUFFER, CORNERS, v, GL_STATIC_DRAW);
    glDeleteBuffers(1, b);
    void *gone = glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
    printf("deleted while bound: mapped %d, error %x", gone != NULL, glGetError());
    glBufferData(GL_ARRAY_BUFFER, CORNERS, v, GL_STATIC_DRAW);
    printf(", filled error %x", glGetError());
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
    printf(", bound %d, still a buffer %d\n", bound, glIsBuffer(b[0]));

    /* indices, and pixels on their way into a texture */
    const GLushort order[6] = {0, 1, 2, 3, 4, 5};
    for (int c = 0; c < CELLS; ++c) {
        glGenBuffers(2, b);
        glBindBuffer(GL_ARRAY_BUFFER, b[0]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]);
        rectangle(v, c, 3);
        glBufferData(GL_ARRAY_BUFFER, CORNERS, v, GL_STREAM_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(order), order, GL_STREAM_DRAW);
        glVertexPointer(2, GL_FLOAT, 0, NULL);
        glColor4ub((GLubyte)(c * 15), (GLubyte)(255 - c * 15), 51, 255);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, NULL);
        glDeleteBuffers(2, b);
    }
    printf("with indices: %d\n", cells(3));

    GLuint tile;
    int same = 0;
    glGenTextures(1, &tile);
    glBindTexture(GL_TEXTURE_2D, tile);
    for (int round = 0; round < 8; ++round) {
        unsigned char up[64], down[64];
        for (int k = 0; k < 64; ++k) up[k] = (unsigned char)(k * 3 + round);
        glGenBuffers(1, b);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, b[0]);
        glBufferData(GL_PIXEL_UNPACK_BUFFER, 64, up, GL_STREAM_DRAW);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glDeleteBuffers(1, b);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, down);
        same += !memcmp(up, down, 64);
    }
    printf("pixels: %d of 8, error %x\n", same, glGetError());
    glFinish();
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
