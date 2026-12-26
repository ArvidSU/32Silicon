#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>
#include <string.h>

static const char *vertex_source = "#version 150\nin vec2 pos;\nvoid main() { gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fragment_source =
    "#version 150\nlayout(std140) uniform Tint { vec4 tint; };\nout vec4 color;\nvoid main() { color = tint; }\n";

static unsigned pixel(int x)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(x, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

static GLuint shader(GLenum kind, const char *source)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &source, NULL);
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
    CGLContextObj context = NULL;
    printf("create %d\n", CGLCreateContext(format, NULL, &context));
    CGLSetCurrentContext(context);

    GLuint texture, framebuffer;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, 16, 16);

    const float triangle[6] = {-1, -1, 3, -1, -1, 3};
    GLuint array, vertices;
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glGenBuffers(1, &vertices);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, sizeof(triangle), triangle, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);

    GLuint program = glCreateProgram();
    glAttachShader(program, shader(GL_VERTEX_SHADER, vertex_source));
    glAttachShader(program, shader(GL_FRAGMENT_SHADER, fragment_source));
    glBindAttribLocation(program, 0, "pos");
    glBindFragDataLocation(program, 0, "color");
    glLinkProgram(program);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    printf("linked %d\n", linked);
    glUseProgram(program);
    glUniformBlockBinding(program, glGetUniformBlockIndex(program, "Tint"), 0);

    const float red[4] = {1, 0, 0, 1}, green[4] = {0, 1, 0, 1}, blue[4] = {0, 0, 1, 1};
    GLuint uniforms;
    glGenBuffers(1, &uniforms);
    glBindBuffer(GL_UNIFORM_BUFFER, uniforms);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(red), red, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, uniforms);

    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 8, 16);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(green), green);
    glScissor(8, 0, 8, 16);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_SCISSOR_TEST);
    printf("first draw keeps the old data %08x\n", pixel(4));
    printf("second draw sees the new data %08x\n", pixel(12));

    GLint usage = 0, size = 0;
    glGetBufferParameteriv(GL_UNIFORM_BUFFER, GL_BUFFER_USAGE, &usage);
    glGetBufferParameteriv(GL_UNIFORM_BUFFER, GL_BUFFER_SIZE, &size);
    printf("usage kept %d size %d\n", usage == GL_DYNAMIC_DRAW, size);
    GLint bound = 0;
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &bound);
    printf("still bound %d\n", (GLuint)bound == uniforms);

    float pair[8];
    memcpy(pair, red, sizeof(red));
    memcpy(pair + 4, green, sizeof(green));
    glBufferData(GL_UNIFORM_BUFFER, sizeof(pair), pair, GL_STREAM_DRAW);
    glBufferSubData(GL_UNIFORM_BUFFER, 16, sizeof(blue), blue);
    float back[8] = {0};
    glGetBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(back), back);
    printf("partial update %g %g %g %g | %g %g %g %g\n", back[0], back[1], back[2], back[3], back[4], back[5], back[6],
           back[7]);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(pair), pair);
    glGetBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(back), back);
    printf("full update %g %g\n", back[0], back[4]);
    glGetBufferParameteriv(GL_UNIFORM_BUFFER, GL_BUFFER_USAGE, &usage);
    printf("stream usage kept %d\n", usage == GL_STREAM_DRAW);
    printf("errors %x\n", glGetError());
    glDeleteBuffers(1, &uniforms);
    glDeleteBuffers(1, &vertices);
    glDeleteVertexArrays(1, &array);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
