#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>

static const char *vertex_source = "//TDepthOnlyVertexShader<0>_13\n\n#version 150 core\n"
                                   "#extension GL_ARB_shader_bit_encoding : require\n\n#define o0 gl_Position\n"
                                   "in vec2 pos;\nvoid main() { o0 = vec4(pos, 0.0, 1.0); gl_Position.z = gl_Position.z * 2.0 - gl_Position.w; }\n";
static const char *legacy_source = "#version 110\nattribute vec2 pos;\nvoid main() { gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fragment_source = "#version 150\nout vec4 color;\nvoid main() { color = vec4(0.0, 0.0, 1.0, 1.0); }\n";

static GLuint shader(GLenum kind, const char *source)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    printf("%s shader compiles %d\n", kind == GL_VERTEX_SHADER ? "vertex" : "fragment", ok);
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
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("drawn %02x%02x%02x%02x\n", p[0], p[1], p[2], p[3]);

    GLuint legacy = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(legacy, 1, &legacy_source, NULL);
    GLint length = 0;
    glGetShaderiv(legacy, GL_SHADER_SOURCE_LENGTH, &length);
    printf("old glsl left alone %d\n", length == (GLint)sizeof("#version 110\nattribute vec2 pos;\nvoid main() { gl_Position = vec4(pos, 0.0, 1.0); }\n"));
    printf("errors %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
