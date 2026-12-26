#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>

static const char *vertex_source = "#version 150\nin vec2 pos;\nuniform float z;\nuniform vec4 box;\n"
                                   "void main() { gl_Position = vec4(mix(box.xy, box.zw, pos * 0.5 + 0.5), z, 1.0); }\n";
static const char *fragment_source = "#version 150\nuniform vec4 tint;\nout vec4 color;\nvoid main() { color = tint; }\n";

static GLuint prog;

static GLuint shader(GLenum kind, const char *source)
{
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &source, NULL);
    glCompileShader(s);
    return s;
}

static void quad(float z, float r, float g, float b, float x0, float y0, float x1, float y1)
{
    glUniform1f(glGetUniformLocation(prog, "z"), z);
    glUniform4f(glGetUniformLocation(prog, "tint"), r, g, b, 1);
    glUniform4f(glGetUniformLocation(prog, "box"), x0, y0, x1, y1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void full(float z, float r, float g, float b) { quad(z, r, g, b, -1, -1, 1, 1); }

static void show(const char *what, int x, int y)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s: %u %u %u\n", what, p[0], p[1], p[2]);
}

static void depth_at(const char *what, int x, int y)
{
    float d = -1;
    glReadPixels(x, y, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &d);
    printf("%s depth %.2f\n", what, d);
}

static void depth_test(GLenum func, GLboolean write)
{
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(func);
    glDepthMask(write);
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

    GLuint color[2], ds, fb[2], tiny[3], tiny_fb[3];
    glGenTextures(2, color);
    for (int k = 0; k < 2; ++k) {
        glBindTexture(GL_TEXTURE_2D, color[k]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    }
    glGenRenderbuffers(1, &ds);
    glBindRenderbuffer(GL_RENDERBUFFER, ds);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, 16, 16);
    glGenFramebuffers(2, fb);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color[0], 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ds);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, ds);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color[1], 0);
    glGenTextures(3, tiny);
    glGenFramebuffers(3, tiny_fb);
    for (int k = 0; k < 3; ++k) {
        glBindTexture(GL_TEXTURE_2D, tiny[k]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, tiny_fb[k]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tiny[k], 0);
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    const float strip[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    GLuint array, vertices;
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glGenBuffers(1, &vertices);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, sizeof(strip), strip, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    prog = glCreateProgram();
    glAttachShader(prog, shader(GL_VERTEX_SHADER, vertex_source));
    glAttachShader(prog, shader(GL_FRAGMENT_SHADER, fragment_source));
    glBindAttribLocation(prog, 0, "pos");
    glBindFragDataLocation(prog, 0, "color");
    glLinkProgram(prog);
    glUseProgram(prog);

    glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
    glViewport(0, 0, 16, 16);
    glClearColor(0, 0, 0, 1);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    depth_test(GL_LESS, GL_TRUE);
    full(0.0f, 1, 0, 0);
    glClear(GL_DEPTH_BUFFER_BIT);
    full(0.4f, 0, 1, 0);
    show("mid-pass clear then nearer test", 8, 8);

    glClear(GL_DEPTH_BUFFER_BIT);
    full(-0.4f, 0, 0, 1);
    glClear(GL_DEPTH_BUFFER_BIT);
    full(0.6f, 1, 1, 0);
    show("clear after depth writes is kept", 8, 8);

    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    full(0.0f, 0, 1, 1);
    glClear(GL_DEPTH_BUFFER_BIT);
    depth_test(GL_LESS, GL_TRUE);
    full(0.8f, 1, 0, 1);
    show("repeated clear with untouched depth", 8, 8);

    quad(0.9f, 0, 0, 0, -1, -1, -0.9f, -0.9f);
    glClearDepth(0.25);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
    glClear(GL_COLOR_BUFFER_BIT);
    full(0.0f, 1, 1, 1);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
    depth_test(GL_LESS, GL_TRUE);
    full(0.0f, 1, 0, 0);
    quad(-0.9f, 0, 0, 1, -1, -1, 0, 0);
    show("clear carried to the next pass (behind)", 12, 12);
    show("clear carried to the next pass (in front)", 4, 4);
    depth_at("carried", 12, 12);
    depth_at("drawn over carried", 4, 4);

    glClearDepth(1.0);
    glClearStencil(0);
    glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    quad(0.0f, 0, 0, 0, -1, -1, 0, 1);
    glClear(GL_STENCIL_BUFFER_BIT);
    glStencilFunc(GL_EQUAL, 0, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    full(0.0f, 0, 1, 0);
    show("stencil cleared mid-pass", 4, 8);
    glDisable(GL_STENCIL_TEST);
    quad(0.0f, 0, 0, 0, -1, -1, -0.9f, -0.9f);
    glClearStencil(1);
    glClear(GL_STENCIL_BUFFER_BIT);
    glDisable(GL_STENCIL_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
    full(0.0f, 0, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_EQUAL, 1, 0xff);
    full(0.0f, 1, 0, 1);
    glDisable(GL_STENCIL_TEST);
    show("stencil clear carried to the next pass", 12, 8);

    glClearDepth(1.0);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    depth_test(GL_LESS, GL_TRUE);
    full(-0.5f, 0, 0, 1);
    glDepthMask(GL_FALSE);
    glClearStencil(1);
    glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
    full(0.0f, 0, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[0]);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_EQUAL, 1, 0xff);
    full(0.0f, 1, 0, 0);
    quad(-0.9f, 0, 1, 0, -1, -1, 0, 0);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    show("masked depth survives a carried clear", 12, 12);
    show("stencil from that clear", 4, 4);

    for (int frame = 0; frame < 6; ++frame) {
        glBindFramebuffer(GL_FRAMEBUFFER, tiny_fb[frame % 3]);
        glViewport(0, 0, 1, 1);
        full(0.0f, (float)(frame * 40) / 255.0f, 0, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, tiny_fb[(frame + 1) % 3]);
        unsigned char p[4] = {0, 0, 0, 0};
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        glBindFramebuffer(GL_FRAMEBUFFER, tiny_fb[frame % 3]);
        unsigned char q[4] = {0, 0, 0, 0};
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, q);
        printf("frame %d: older %u, just drawn %u\n", frame, p[0], q[0]);
        glBindFramebuffer(GL_FRAMEBUFFER, fb[1]);
        glViewport(0, 0, 16, 16);
        full(0.0f, 0, 0, 0);
        glFlush();
    }

    printf("errors %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
    return 0;
}
