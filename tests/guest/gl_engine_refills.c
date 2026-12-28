#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

/* Buffers that a program fills again and again, with OpenGL's multithreaded engine on: every triangle has to be drawn with what
   its buffer held then. */

enum { SIZE = 64, CELLS = 16 };
static CGLContextObj context;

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

static void colour(int c) { glColor3ub((GLubyte)(c * 15), (GLubyte)(255 - c * 15), 51); }

static volatile int inside, most, rounds;

static void *locker(void *arg)
{
    (void)arg;
    for (int k = 0; k < 20000; ++k) {
        CGLLockContext(context);
        int now = ++inside;
        if (k % 3 == 0) {
            CGLLockContext(context);
            CGLUnlockContext(context);
        }
        if (now > most) most = now;
        ++rounds;
        --inside;
        CGLUnlockContext(context);
    }
    return NULL;
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);
    printf("engine %d\n", CGLEnable(context, kCGLCEMPEngine));

    GLuint texture, framebuffer, buffers[3];
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffersEXT(1, &framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glViewport(0, 0, SIZE, SIZE);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnableClientState(GL_VERTEX_ARRAY);
    glGenBuffers(3, buffers);

    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glVertexPointer(2, GL_FLOAT, 0, 0);
    int maps = 0;
    for (int c = 0; c < CELLS; ++c) {
        glBufferData(GL_ARRAY_BUFFER, 12 * sizeof(float), NULL, GL_STREAM_DRAW);
        float *v = glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
        if (v) rectangle(v, c, 0), ++maps;
        maps += glUnmapBuffer(GL_ARRAY_BUFFER) == GL_TRUE;
        colour(c);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    printf("emptied, mapped and filled: %d, drawn %d\n", maps, cells(0));

    for (int c = 0; c < CELLS; ++c) {
        float v[12];
        rectangle(v, c, 1);
        glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STREAM_DRAW);
        memset(v, 0, sizeof(v));
        colour(c);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    printf("given anew: drawn %d\n", cells(1));

    for (int c = 0; c < CELLS; ++c) {
        float v[12];
        rectangle(v, c, 2);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(v), v);
        memset(v, 0, sizeof(v));
        colour(c);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    printf("changed in place: drawn %d\n", cells(2));

    /* two buffers open at the same time, and one filled long after it was emptied */
    for (int c = 0; c < CELLS; c += 2) {
        float *v[2];
        for (int k = 0; k < 2; ++k) {
            glBindBuffer(GL_ARRAY_BUFFER, buffers[1 + k]);
            glBufferData(GL_ARRAY_BUFFER, 12 * sizeof(float), NULL, GL_STREAM_DRAW);
            v[k] = glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
        }
        for (int k = 0; k < 2; ++k)
            if (v[k]) rectangle(v[k], c + k, 3);
        for (int k = 0; k < 2; ++k) {
            glBindBuffer(GL_ARRAY_BUFFER, buffers[1 + k]);
            glUnmapBuffer(GL_ARRAY_BUFFER);
            glVertexPointer(2, GL_FLOAT, 0, 0);
            colour(c + k);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
    }
    printf("two open at once: drawn %d\n", cells(3));

    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glVertexPointer(2, GL_FLOAT, 0, 0);
    float whole[24];
    for (int k = 0; k < 2; ++k) rectangle(whole + 12 * k, k, 4);
    glBufferData(GL_ARRAY_BUFFER, sizeof(whole), whole, GL_STREAM_DRAW);
    float *v = glMapBuffer(GL_ARRAY_BUFFER, GL_READ_WRITE);
    printf("what it was given can be read: %d\n", v && !memcmp(v, whole, sizeof(whole)));
    GLint mapped = 0, access = 0, size = 0;
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_MAPPED, &mapped);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_ACCESS, &access);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
    printf("mapped %d, access %x, size %d\n", mapped, access, size);
    glUnmapBuffer(GL_ARRAY_BUFFER);
    glBufferData(GL_ARRAY_BUFFER, 100, NULL, GL_STATIC_DRAW);
    v = glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
    void *pointer = NULL;
    glGetBufferPointerv(GL_ARRAY_BUFFER, GL_BUFFER_MAP_POINTER, &pointer);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_MAPPED, &mapped);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_ACCESS, &access);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
    printf("mapped %d, access %x, size %d, same pointer %d\n", mapped, access, size, pointer == v);
    printf("unmapped %d", glUnmapBuffer(GL_ARRAY_BUFFER));
    printf(", twice %d", glUnmapBuffer(GL_ARRAY_BUFFER));
    printf(", error %x\n", glGetError());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBufferData(GL_ARRAY_BUFFER, 100, NULL, GL_STATIC_DRAW);
    printf("without a buffer: error %x\n", glGetError());

    pthread_t threads[4];
    for (int k = 0; k < 4; ++k) pthread_create(&threads[k], NULL, locker, NULL);
    for (int k = 0; k < 4; ++k) pthread_join(threads[k], NULL);
    printf("lock: %d rounds, %d inside at most\n", rounds, most);
    glFinish();
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
