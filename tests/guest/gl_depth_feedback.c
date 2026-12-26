#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>

static const char *vertex_source = "#version 150\nin vec2 pos;\nuniform float z;\nout vec2 uv;\n"
                                   "void main() { uv = pos * 0.5 + 0.5; gl_Position = vec4(pos, z, 1.0); }\n";
static const char *flat_source = "#version 150\nout vec4 color;\nvoid main() { color = vec4(0.0, 1.0, 0.0, 1.0); }\n";
static const char *sample_source = "#version 150\nin vec2 uv;\nuniform sampler2D depth;\nout vec4 color;\n"
                                   "void main() { color = vec4(texture(depth, uv).r, 0.0, 0.0, 1.0); }\n";

static GLuint shader(GLenum kind, const char *source)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    return s;
}

static GLuint program(const char *fragment)
{
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, vertex_source));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fragment));
    glBindAttribLocation(p, 0, "pos");
    glBindFragDataLocation(p, 0, "color");
    glLinkProgram(p);
    return p;
}

static unsigned red(void)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return p[0];
}

static GLuint flat, sampler;

static void write_depth(float z)
{
    glUseProgram(flat);
    glUniform1f(glGetUniformLocation(flat, "z"), z);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void sample_depth(void)
{
    glUseProgram(sampler);
    glUniform1f(glGetUniformLocation(sampler, "z"), 0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_FALSE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void attach_depth(GLuint depth)
{
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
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

    GLuint color[2], depth, scene, other;
    glGenTextures(2, color);
    for (int k = 0; k < 2; ++k) {
        glBindTexture(GL_TEXTURE_2D, color[k]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    }
    glGenTextures(1, &depth);
    glBindTexture(GL_TEXTURE_2D, depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, 16, 16, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &scene);
    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color[0], 0);
    attach_depth(depth);
    glGenFramebuffers(1, &other);
    glBindFramebuffer(GL_FRAMEBUFFER, other);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color[1], 0);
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
    flat = program(flat_source);
    sampler = program(sample_source);
    glUseProgram(sampler);
    glUniform1i(glGetUniformLocation(sampler, "depth"), 0);
    glActiveTexture(GL_TEXTURE0);

    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    write_depth(0.5f);
    glBindTexture(GL_TEXTURE_2D, depth);
    sample_depth();
    printf("bound while attached %u\n", red());

    glBindTexture(GL_TEXTURE_2D, 0);
    write_depth(0.0f);
    glBindFramebuffer(GL_FRAMEBUFFER, other);
    glBindTexture(GL_TEXTURE_2D, depth);
    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    sample_depth();
    printf("attached while bound %u\n", red());

    glBindFramebuffer(GL_FRAMEBUFFER, other);
    sample_depth();
    printf("sampled from another framebuffer %u\n", red());

    glBindFramebuffer(GL_FRAMEBUFFER, scene);
    attach_depth(0);
    sample_depth();
    printf("sampled after detaching %u\n", red());
    glBindTexture(GL_TEXTURE_2D, 0);
    attach_depth(depth);
    write_depth(-0.5f);
    glBindTexture(GL_TEXTURE_2D, depth);
    sample_depth();
    printf("bound again after new depth %u\n", red());

    printf("errors %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
