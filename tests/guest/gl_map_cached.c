#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>
#include <string.h>

static const char *vertex_source = "#version 150\nin vec2 pos;\nin vec4 tint_in;\nout vec4 tint;\n"
                                   "void main() { tint = tint_in; gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fragment_source = "#version 150\nin vec4 tint;\nout vec4 color;\nvoid main() { color = tint; }\n";

static unsigned pixel(void)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

static GLuint shader(GLenum kind, const char *source)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    return s;
}

static void fill(GLuint buffer, GLintptr offset, float r, float g, float b, GLbitfield extra)
{
    const float corners[6] = {-1, -1, 3, -1, -1, 3};
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    float *p = glMapBufferRange(GL_ARRAY_BUFFER, offset, 3 * 6 * sizeof(float),
                                GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT | extra);
    for (int k = 0; k < 3; ++k) {
        p[k * 6 + 0] = corners[k * 2];
        p[k * 6 + 1] = corners[k * 2 + 1];
        p[k * 6 + 2] = r;
        p[k * 6 + 3] = g;
        p[k * 6 + 4] = b;
        p[k * 6 + 5] = 1;
    }
    glUnmapBuffer(GL_ARRAY_BUFFER);
}

static void draw_at(GLintptr offset)
{
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (const void *)offset);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (const void *)(offset + 2 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                                            kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj context = NULL;
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);

    GLuint texture, framebuffer;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, 16, 16);

    GLuint program = glCreateProgram();
    glAttachShader(program, shader(GL_VERTEX_SHADER, vertex_source));
    glAttachShader(program, shader(GL_FRAGMENT_SHADER, fragment_source));
    glBindAttribLocation(program, 0, "pos");
    glBindAttribLocation(program, 1, "tint_in");
    glBindFragDataLocation(program, 0, "color");
    glLinkProgram(program);
    glUseProgram(program);

    GLuint array, ring;
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glGenBuffers(1, &ring);
    glBindBuffer(GL_ARRAY_BUFFER, ring);
    glBufferData(GL_ARRAY_BUFFER, 65536, NULL, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);

    fill(ring, 0, 1, 0, 0, 0);
    draw_at(0);
    printf("first map %08x\n", pixel());
    fill(ring, 4096, 0, 1, 0, 0);
    draw_at(4096);
    printf("second map of the same storage %08x\n", pixel());
    fill(ring, 0, 0, 0, 1, 0);
    draw_at(0);
    printf("rewritten region %08x\n", pixel());
    float back[6] = {0};
    glGetBufferSubData(GL_ARRAY_BUFFER, 4096, sizeof(back), back);
    printf("read back %g %g %g %g\n", back[2], back[3], back[4], back[5]);

    fill(ring, 0, 1, 1, 0, GL_MAP_INVALIDATE_BUFFER_BIT);
    draw_at(0);
    printf("after invalidating the buffer %08x\n", pixel());
    fill(ring, 8192, 0, 1, 1, 0);
    draw_at(8192);
    printf("after invalidating, a cached map again %08x\n", pixel());

    glBufferData(GL_ARRAY_BUFFER, 32768, NULL, GL_STREAM_DRAW);
    fill(ring, 0, 1, 0, 1, 0);
    draw_at(0);
    printf("after respecifying the storage %08x\n", pixel());
    fill(ring, 16384, 1, 1, 1, 0);
    draw_at(16384);
    printf("and a cached map of the new storage %08x\n", pixel());
    printf("errors %x\n", glGetError());
    glDeleteBuffers(1, &ring);
    glDeleteVertexArrays(1, &array);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
