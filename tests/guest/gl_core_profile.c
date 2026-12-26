#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>
#include <string.h>

static const char *vertex_source = "#version 150\nin vec2 pos;\nvoid main() { gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fragment_source = "#version 150\nuniform vec4 tint;\nout vec4 color;\nvoid main() { color = tint; }\n";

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
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    printf("shader %d\n", ok);
    return s;
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                                            kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    printf("choose %d\n", CGLChoosePixelFormat(attributes, &format, &screens));
    GLint profile = 0;
    CGLDescribePixelFormat(format, 0, kCGLPFAOpenGLProfile, &profile);
    printf("core profile %d\n", profile != kCGLOGLPVersion_Legacy);
    CGLContextObj context = NULL;
    printf("create %d\n", CGLCreateContext(format, NULL, &context));
    CGLSetCurrentContext(context);
    const char *version = (const char *)glGetString(GL_VERSION);
    printf("version 3 or later %d\n", version && version[0] >= '3');
    GLint extensions = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &extensions);
    printf("extensions listed %d\n", extensions > 0 && glGetStringi(GL_EXTENSIONS, 0) != NULL);

    GLuint texture, framebuffer;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    printf("framebuffer complete %d\n", glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    glViewport(0, 0, 16, 16);
    const GLfloat red[4] = {1, 0, 0, 1};
    glClearBufferfv(GL_COLOR, 0, red);
    printf("cleared %08x\n", pixel());

    const float triangle[6] = {-1, -1, 3, -1, -1, 3};
    GLuint array, buffer;
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(triangle), NULL, GL_STREAM_DRAW);
    float *mapped = glMapBufferRange(GL_ARRAY_BUFFER, 0, sizeof(triangle), GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
    memcpy(mapped, triangle, sizeof(triangle));
    printf("unmap %d\n", glUnmapBuffer(GL_ARRAY_BUFFER));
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
    glUniform4f(glGetUniformLocation(program, "tint"), 0, 1, 0, 1);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    printf("drawn %08x\n", pixel());

    const float *read = glMapBufferRange(GL_ARRAY_BUFFER, 8, 8, GL_MAP_READ_BIT);
    printf("read range %g %g\n", read[0], read[1]);
    glUnmapBuffer(GL_ARRAY_BUFFER);
    float *partial = glMapBufferRange(GL_ARRAY_BUFFER, 4, 20, GL_MAP_WRITE_BIT | GL_MAP_FLUSH_EXPLICIT_BIT);
    partial[0] = 5;
    glFlushMappedBufferRange(GL_ARRAY_BUFFER, 0, 4);
    glUnmapBuffer(GL_ARRAY_BUFFER);
    read = glMapBufferRange(GL_ARRAY_BUFFER, 0, 8, GL_MAP_READ_BIT);
    printf("flushed %g %g\n", read[0], read[1]);
    glUnmapBuffer(GL_ARRAY_BUFFER);

    GLuint sampler;
    glGenSamplers(1, &sampler);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glBindSampler(0, sampler);
    GLint filter = 0;
    glGetSamplerParameteriv(sampler, GL_TEXTURE_MIN_FILTER, &filter);
    printf("sampler nearest %d\n", filter == GL_NEAREST);
    glEnablei(GL_BLEND, 0);
    printf("blend 0 %d\n", glIsEnabledi(GL_BLEND, 0));
    glDisablei(GL_BLEND, 0);
    glColorMaski(0, GL_TRUE, GL_FALSE, GL_TRUE, GL_TRUE);
    glClearBufferfv(GL_COLOR, 0, red);
    printf("masked clear %08x\n", pixel());
    printf("errors %x\n", glGetError());
    glDeleteSamplers(1, &sampler);
    glDeleteVertexArrays(1, &array);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
