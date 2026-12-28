#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <OpenGL/gl3ext.h>
#include <stdio.h>
#include <string.h>

/* How a game with OpenGL's multithreaded engine fills buffers through glMapBufferRange: several open at once, thrown away, added
   to while earlier parts are still being drawn, read back, and with pixels in buffers. Every rectangle has to show what its
   buffer held when it was drawn. */

enum { SIZE = 64, CELLS = 16, CORNERS = 12 * sizeof(float) };
static CGLContextObj context;
static GLint colour_at;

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

static void draw(int c, GLint first)
{
    glUniform4f(colour_at, (float)(c * 15) / 255, (float)(255 - c * 15) / 255, 0.2f, 1);
    glDrawArrays(GL_TRIANGLES, first, 6);
}

static void source(size_t offset) { glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const void *)offset); }

static GLuint shader(GLenum kind, const char *text)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &text, NULL);
    glCompileShader(s);
    return s;
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                                            kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);
    printf("engine %d\n", CGLEnable(context, kCGLCEMPEngine));

    GLuint program = glCreateProgram(), array, texture, framebuffer, b[4];
    glAttachShader(program, shader(GL_VERTEX_SHADER, "#version 150\nin vec2 p; void main() { gl_Position = vec4(p, 0, 1); }\n"));
    glAttachShader(program, shader(GL_FRAGMENT_SHADER, "#version 150\nuniform vec4 c; out vec4 o; void main() { o = c; }\n"));
    glBindAttribLocation(program, 0, "p");
    glLinkProgram(program);
    glUseProgram(program);
    colour_at = glGetUniformLocation(program, "c");
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glEnableVertexAttribArray(0);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glViewport(0, 0, SIZE, SIZE);
    glGenBuffers(4, b);

    {
        float black[4] = {0, 0, 0, 1};
        glClearBufferfv(GL_COLOR, 0, black);
        black[0] = black[1] = black[2] = 1;
    }
    unsigned char corner[4] = {9, 9, 9, 9};
    glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, corner);
    printf("cleared to %d %d %d %d\n", corner[0], corner[1], corner[2], corner[3]);

    for (int c = 0; c < CELLS; c += 4) {
        float *v[4];
        for (int k = 0; k < 4; ++k) {
            glBindBuffer(GL_ARRAY_BUFFER, b[k]);
            glBufferData(GL_ARRAY_BUFFER, CORNERS, NULL, GL_DYNAMIC_DRAW);
            v[k] = glMapBufferRange(GL_ARRAY_BUFFER, 0, CORNERS, GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
        }
        for (int k = 3; k >= 0; --k)
            if (v[k]) rectangle(v[k], c + k, 0);
        for (int k = 0; k < 4; ++k) {
            glBindBuffer(GL_ARRAY_BUFFER, b[k]);
            glUnmapBuffer(GL_ARRAY_BUFFER);
            source(0);
            draw(c + k, 0);
        }
    }
    printf("four open at once: drawn %d\n", cells(0));

    glBindBuffer(GL_ARRAY_BUFFER, b[0]);
    glBufferData(GL_ARRAY_BUFFER, CORNERS, NULL, GL_DYNAMIC_DRAW);
    source(0);
    for (int c = 0; c < CELLS; ++c) {
        float *v = glMapBufferRange(GL_ARRAY_BUFFER, 0, CORNERS, GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
        if (v) rectangle(v, c, 1);
        glUnmapBuffer(GL_ARRAY_BUFFER);
        draw(c, 0);
    }
    printf("thrown away each time: drawn %d\n", cells(1));

    glBufferData(GL_ARRAY_BUFFER, 4 * CORNERS, NULL, GL_DYNAMIC_DRAW);
    source(0);
    for (int c = 0; c < CELLS; ++c) {
        GLbitfield how = GL_MAP_WRITE_BIT | (c % 4 ? GL_MAP_UNSYNCHRONIZED_BIT : GL_MAP_INVALIDATE_BUFFER_BIT);
        float *v = glMapBufferRange(GL_ARRAY_BUFFER, c % 4 * CORNERS, CORNERS, how);
        if (v) rectangle(v, c, 2);
        glUnmapBuffer(GL_ARRAY_BUFFER);
        draw(c, c % 4 * 6);
    }
    printf("added to: drawn %d\n", cells(2));

    glBufferData(GL_ARRAY_BUFFER, 2 * CORNERS, NULL, GL_DYNAMIC_DRAW);
    source(0);
    for (int c = 0; c < CELLS; ++c) {
        float *v = glMapBufferRange(GL_ARRAY_BUFFER, c % 2 * CORNERS, CORNERS, GL_MAP_WRITE_BIT | GL_MAP_FLUSH_EXPLICIT_BIT);
        if (v) rectangle(v, c, 3);
        glFlushMappedBufferRange(GL_ARRAY_BUFFER, 0, CORNERS);
        glUnmapBuffer(GL_ARRAY_BUFFER);
        draw(c, c % 2 * 6);
    }
    printf("written where nothing is said about waiting: drawn %d\n", cells(3));

    float whole[24], back[24];
    for (int k = 0; k < 2; ++k) rectangle(whole + 12 * k, k, 4);
    glBufferData(GL_ARRAY_BUFFER, sizeof(whole), whole, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 4, 4, &whole[23]);
    memset(back, 0, sizeof(back));
    float *v = glMapBufferRange(GL_ARRAY_BUFFER, 0, sizeof(whole), GL_MAP_READ_BIT);
    if (v) memcpy(back, v, sizeof(back));
    glUnmapBuffer(GL_ARRAY_BUFFER);
    whole[1] = whole[23];
    printf("read back: %d\n", !memcmp(back, whole, sizeof(whole)));

    /* pixels go to a texture from a buffer and come back into one */
    GLuint pixels[2], tile;
    glGenBuffers(2, pixels);
    glGenTextures(1, &tile);
    glBindTexture(GL_TEXTURE_2D, tile);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pixels[0]);
    int same = 0;
    for (int round = 0; round < 8; ++round) {
        glBufferData(GL_PIXEL_UNPACK_BUFFER, 64, NULL, GL_STREAM_DRAW);
        unsigned char *up = glMapBufferRange(GL_PIXEL_UNPACK_BUFFER, 0, 64, GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
        for (int k = 0; up && k < 64; ++k) up[k] = (unsigned char)(k * 3 + round);
        glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pixels[1]);
        glBufferData(GL_PIXEL_PACK_BUFFER, 64, NULL, GL_STREAM_READ);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        const unsigned char *down = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, 64, GL_MAP_READ_BIT);
        int right = down != NULL;
        for (int k = 0; right && k < 64; ++k) right = down[k] == (unsigned char)(k * 3 + round);
        same += right;
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    printf("pixels through buffers: %d of 8\n", same);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);

    /* the context is put aside and taken up again between two calls, as some games do for every one */
    glBufferData(GL_ARRAY_BUFFER, CORNERS, NULL, GL_DYNAMIC_DRAW);
    source(0);
    int kept = 0;
    for (int c = 0; c < CELLS; ++c) {
        float *w = glMapBufferRange(GL_ARRAY_BUFFER, 0, CORNERS, GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
        CGLSetCurrentContext(NULL);
        kept += CGLGetCurrentContext() == NULL;
        if (w) rectangle(w, c, 5);
        CGLSetCurrentContext(context);
        kept += CGLGetCurrentContext() == context;
        glUnmapBuffer(GL_ARRAY_BUFFER);
        draw(c, 0);
    }
    printf("put aside: %d, drawn %d\n", kept, cells(5));
    printf("a buffer twice open: ");
    glMapBufferRange(GL_ARRAY_BUFFER, 0, CORNERS, GL_MAP_WRITE_BIT);
    void *twice = glMapBufferRange(GL_ARRAY_BUFFER, 0, CORNERS, GL_MAP_WRITE_BIT);
    printf("%d, error %x", twice != NULL, glGetError());
    glUnmapBuffer(GL_ARRAY_BUFFER);
    twice = glMapBufferRange(GL_ARRAY_BUFFER, 0, 2 * CORNERS, GL_MAP_WRITE_BIT);
    printf(", past its end %d, error %x\n", twice != NULL, glGetError());
    glFinish();
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
