#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

/* Every vertex program with every fragment program: each pair keeps drawing its own colour while others are added,
   deleted, made again under the same name and given another text. */

enum { N = 10 };
static int red[N], green[N], blue[N];
static GLuint vertex[N], fragment[N];

static void load(GLenum target, GLuint name, const char *source)
{
    glBindProgramARB(target, name);
    glProgramStringARB(target, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(source), source);
}

static void load_vertex(int k, int value)
{
    char text[256];
    snprintf(text, sizeof(text), "!!ARBvp1.0\nMOV result.position, vertex.attrib[0];\nMOV result.color, {%.8f, 0, 0, 1};\nEND\n", value / 255.0);
    load(GL_VERTEX_PROGRAM_ARB, vertex[k], text);
    red[k] = value;
}

static void load_fragment(int k, int g, int b)
{
    char text[256];
    snprintf(text, sizeof(text), "!!ARBfp1.0\nTEMP c;\nMOV c, fragment.color;\nMOV c.y, %.8f;\nMOV c.z, %.8f;\nMOV result.color, c;\nEND\n", g / 255.0, b / 255.0);
    load(GL_FRAGMENT_PROGRAM_ARB, fragment[k], text);
    green[k] = g;
    blue[k] = b;
}

static int near(int a, int b) { return a - b <= 1 && b - a <= 1; }

static void draw_all(const char *label)
{
    int right = 0;
    for (int k = 0; k < N * N; ++k) {
        int at = k * 37 % (N * N), v = at / N, f = at % N;
        unsigned char p[4] = {0};
        glBindProgramARB(GL_VERTEX_PROGRAM_ARB, vertex[v]);
        glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, fragment[f]);
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        if (near(p[0], red[v]) && near(p[1], green[f]) && near(p[2], blue[f])) ++right;
        else printf("%s, pair %d %d: %d %d %d, not %d %d %d\n", label, v, f, p[0], p[1], p[2], red[v], green[f], blue[f]);
    }
    printf("%s: %d of %d right\n", label, right, N * N);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format;
    GLint screens;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj ctx;
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);
    GLuint texture, fbo;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffersEXT(1, &fbo);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
    glViewport(0, 0, 8, 8);
    static const float square[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    GLuint buffer;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(square), square, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, NULL);
    glEnableVertexAttribArray(0);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);

    glGenProgramsARB(N, vertex);
    glGenProgramsARB(N, fragment);
    for (int k = 0; k < N; ++k) {
        load_vertex(k, 10 + 20 * k);
        load_fragment(k, 15 + 20 * k, 250 - 20 * k);
    }
    draw_all("first");
    draw_all("again");

    glDeleteProgramsARB(3, vertex + 2);
    glDeleteProgramsARB(2, fragment + 5);
    for (int k = 2; k < 5; ++k) load_vertex(k, 13 + 21 * k);
    for (int k = 5; k < 7; ++k) load_fragment(k, 200 - 9 * k, 7 * k);
    draw_all("made again");

    load_vertex(0, 222);
    load_fragment(9, 99, 111);
    draw_all("another text");

    printf("error %x\n", glGetError());
    return 0;
}
