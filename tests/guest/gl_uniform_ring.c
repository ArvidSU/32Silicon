#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdio.h>
#include <string.h>

static const char *vertex_source = "#version 150\nin vec2 pos;\nvoid main() { gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fragment_a =
    "#version 150\nlayout(std140) uniform A { vec4 a; };\nout vec4 color;\nvoid main() { color = a; }\n";
static const char *fragment_b =
    "#version 150\nlayout(std140) uniform B { vec4 b; };\nout vec4 color;\nvoid main() { color = b; }\n";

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

static GLuint program(const char *fragment, const char *block, GLuint point)
{
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, vertex_source));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fragment));
    glBindAttribLocation(p, 0, "pos");
    glBindFragDataLocation(p, 0, "color");
    glLinkProgram(p);
    glUniformBlockBinding(p, glGetUniformBlockIndex(p, block), point);
    return p;
}

static void column(int x)
{
    glScissor(x, 0, 1, 16);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void color(float *v, int k)
{
    v[0] = (float)(k & 3) / 3;
    v[1] = (float)(k >> 2 & 3) / 3;
    v[2] = (float)(k >> 4 & 3) / 3;
    v[3] = 1;
}

static void setup(GLuint *array)
{
    GLuint texture, framebuffer, vertices;
    const float triangle[6] = {-1, -1, 3, -1, -1, 3};
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, 16, 16);
    glGenVertexArrays(1, array);
    glBindVertexArray(*array);
    glGenBuffers(1, &vertices);
    glBindBuffer(GL_ARRAY_BUFFER, vertices);
    glBufferData(GL_ARRAY_BUFFER, sizeof(triangle), triangle, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glEnable(GL_SCISSOR_TEST);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                                            kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj context = NULL, other = NULL;
    printf("create %d\n", CGLCreateContext(format, NULL, &context));
    CGLSetCurrentContext(context);
    GLuint array;
    setup(&array);
    GLuint pa = program(fragment_a, "A", 0), pb = program(fragment_b, "B", 1);

    float v[128];
    GLuint moving, still, pair, spare;
    glGenBuffers(1, &moving);
    glGenBuffers(1, &still);
    glGenBuffers(1, &pair);
    glGenBuffers(1, &spare);
    glBindBuffer(GL_UNIFORM_BUFFER, still);
    color(v, 12);
    glBufferData(GL_UNIFORM_BUFFER, 16, v, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, still);
    color(v, 3);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 16, v);

    glBindBuffer(GL_UNIFORM_BUFFER, moving);
    glBufferData(GL_UNIFORM_BUFFER, 256, NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, moving);
    glUseProgram(pa);
    for (int x = 0; x < 16; ++x) {
        memset(v, 0, sizeof(v));
        color(v, x * 3 + 1);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, 256, v);
        column(x);
    }
    printf("each draw sees its own update:");
    for (int x = 0; x < 16; ++x) printf(" %08x", pixel(x));
    printf("\n");
    GLint bound = 0;
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &bound);
    printf("generic binding kept %d\n", (GLuint)bound == moving);
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &bound);
    printf("point 0 shows the buffer %d\n", (GLuint)bound == moving);

    for (int k = 0; k < 600000; ++k) {
        v[0] = (float)(k & 255) / 255;
        glBufferSubData(GL_UNIFORM_BUFFER, 0, 256, v);
        if (k % 5000 == 0) column(k / 5000 % 16);
    }
    glUseProgram(pb);
    column(5);
    printf("a buffer updated once survives the ring wrapping %08x\n", pixel(5));
    glUseProgram(pa);
    color(v, 40);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 256, v);
    column(6);
    printf("and the busy one keeps working %08x\n", pixel(6));

    glBindBuffer(GL_UNIFORM_BUFFER, pair);
    glBufferData(GL_UNIFORM_BUFFER, 512, NULL, GL_DYNAMIC_DRAW);
    memset(v, 0, sizeof(v));
    color(v, 21);
    color(v + 64, 42);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 512, v);
    glBindBufferRange(GL_UNIFORM_BUFFER, 0, pair, 256, 16);
    column(7);
    color(v + 64, 7);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 512, v);
    column(8);
    GLint64 start = -1, size = -1;
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &bound);
    glGetInteger64i_v(GL_UNIFORM_BUFFER_START, 0, &start);
    glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE, 0, &size);
    printf("a range binding %08x then %08x, reports %d %lld %lld\n", pixel(7), pixel(8), (GLuint)bound == pair,
           (long long)start, (long long)size);
    color(v + 64, 9);
    glBufferSubData(GL_UNIFORM_BUFFER, 256, 16, v + 64);
    column(9);
    printf("a partial update %08x\n", pixel(9));

    float back[4] = {0};
    glBindBuffer(GL_COPY_READ_BUFFER, pair);
    glGetBufferSubData(GL_COPY_READ_BUFFER, 256, 16, back);
    printf("read back through another target %g %g %g %g\n", back[0], back[1], back[2], back[3]);
    glBindBuffer(GL_UNIFORM_BUFFER, pair);
    column(10);
    printf("still drawn from the buffer %08x\n", pixel(10));

    glBindBuffer(GL_UNIFORM_BUFFER, spare);
    color(v, 50);
    glBufferData(GL_UNIFORM_BUFFER, 16, v, GL_DYNAMIC_DRAW);
    color(v, 33);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 16, v);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, spare);
    column(11);
    printf("a second buffer %08x\n", pixel(11));

    printf("share %d\n", CGLCreateContext(format, context, &other));
    CGLSetCurrentContext(other);
    GLuint other_array;
    setup(&other_array);
    GLuint qa = program(fragment_a, "A", 0);
    glUseProgram(qa);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, spare);
    column(3);
    printf("another context sees the latest contents %08x\n", pixel(3));
    color(v, 60);
    glBindBuffer(GL_UNIFORM_BUFFER, spare);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 16, v);
    column(4);
    printf("and its own update %08x\n", pixel(4));
    glFinish();
    CGLSetCurrentContext(context);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, spare);
    column(12);
    printf("the first context sees it after binding again %08x\n", pixel(12));

    glDeleteBuffers(1, &spare);
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &bound);
    printf("deleting unbinds point 0: %d\n", bound);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, moving);
    glBindBuffer(GL_UNIFORM_BUFFER, moving);
    color(v, 63);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 256, v);
    column(13);
    printf("back to the first buffer %08x\n", pixel(13));

    GLuint respecified;
    glGenBuffers(1, &respecified);
    glBindBuffer(GL_UNIFORM_BUFFER, respecified);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, respecified);
    for (int x = 0; x < 16; ++x) {
        memset(v, 0, sizeof(v));
        color(v, x * 5 + 2);
        glBufferData(GL_UNIFORM_BUFFER, 64, v, GL_DYNAMIC_DRAW);
        column(x);
    }
    printf("each draw sees its own glBufferData:");
    for (int x = 0; x < 16; ++x) printf(" %08x", pixel(x));
    printf("\n");
    color(v, 22);
    glBufferData(GL_UNIFORM_BUFFER, 128, v, GL_DYNAMIC_DRAW);
    column(14);
    color(v, 37);
    glBufferData(GL_UNIFORM_BUFFER, 128, v, GL_STREAM_DRAW);
    column(15);
    glBindBuffer(GL_COPY_READ_BUFFER, respecified);
    glGetBufferSubData(GL_COPY_READ_BUFFER, 0, 16, back);
    printf("a new size %08x, a new usage %08x, read back %g %g %g\n", pixel(14), pixel(15), back[0], back[1], back[2]);
    printf("errors %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(other);
    CGLDestroyContext(context);
    return 0;
}
