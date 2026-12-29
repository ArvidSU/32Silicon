// Vertex arrays in a buffer whose elements lie at any address and any distance, as in files with packed vertices.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIZE = 16 };

static const struct type {
    const char *name;
    GLenum type;
    int size;
    double one;
} types[] = {{"byte", GL_BYTE, 1, 127}, {"unsigned byte", GL_UNSIGNED_BYTE, 1, 255}, {"short", GL_SHORT, 2, 32767}, {"unsigned short", GL_UNSIGNED_SHORT, 2, 65535},
             {"int", GL_INT, 4, 2147483647.0}, {"unsigned int", GL_UNSIGNED_INT, 4, 4294967295.0}, {"float", GL_FLOAT, 4, 1}, {"double", GL_DOUBLE, 8, 1}};

static void put(unsigned char *to, const struct type *t, double v)
{
    if (t->type == GL_FLOAT) {
        float f = (float)v;
        memcpy(to, &f, 4);
    } else if (t->type == GL_DOUBLE) {
        memcpy(to, &v, 8);
    } else {
        long long n = (long long)(v * t->one);
        memcpy(to, &n, (size_t)t->size);
    }
}

static int near(int a, int b) { return abs(a - b) <= 2; }

static int right(const int *want)
{
    static unsigned char p[SIZE * SIZE][4];
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, p);
    for (int k = 0; k < SIZE * SIZE; ++k)
        if (!near(p[k][0], want[0]) || !near(p[k][1], want[1]) || !near(p[k][2], want[2])) return 0;
    return 1;
}

static void sweep(const char *what, const struct type *t, int components, int position)
{
    static const float corners[4][4] = {{-1, -1, 0, 1}, {1, -1, 0, 1}, {-1, 1, 0, 1}, {1, 1, 0, 1}};
    static const double color[4] = {1, 0.5, 0.25, 1};
    static const int want[3] = {255, 127, 64};
    static unsigned char data[4096];
    static const GLubyte order[] = {0, 1, 2, 3};
    int bytes = components * t->size, wrong = 0, tried = 0;
    char list[4096] = "";
    for (int offset = 0; offset < 8; ++offset)
        for (int more = 0; more < 8; ++more)
            for (int indexed = 0; indexed < 2; ++indexed) {
                int stride = bytes + more;
                memset(data, 0x55, sizeof(data));
                for (int v = 0; v < 4; ++v)
                    for (int c = 0; c < components; ++c) put(data + offset + v * stride + c * t->size, t, position ? corners[v][c] : color[c]);
                glBufferData(GL_ARRAY_BUFFER, offset + 4 * stride, data, GL_STATIC_DRAW);
                glClear(GL_COLOR_BUFFER_BIT);
                if (position) {
                    glColor3f(1, 0.5f, 0.25f);
                    glVertexPointer(components, t->type, stride, (char *)NULL + offset);
                } else {
                    glColorPointer(components, t->type, stride, (char *)NULL + offset);
                }
                if (indexed) glDrawElements(GL_TRIANGLE_STRIP, 4, GL_UNSIGNED_BYTE, order);
                else glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                ++tried;
                if (right(want)) continue;
                ++wrong;
                if (!indexed && getenv("LIST")) snprintf(list + strlen(list), sizeof(list) - strlen(list), " %d+%d", offset, stride);
            }
    printf("%s of %d %s: %d of %d wrong%s\n", what, components, t->name, wrong, tried, list);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format;
    CGLContextObj context;
    GLint count;
    CGLChoosePixelFormat(attributes, &format, &count);
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);
    GLuint framebuffer, renderbuffer, buffers[2];
    glGenFramebuffersEXT(1, &framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glGenRenderbuffersEXT(1, &renderbuffer);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, renderbuffer);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, SIZE, SIZE);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, renderbuffer);
    glViewport(0, 0, SIZE, SIZE);
    glGenBuffers(2, buffers);
    glEnableClientState(GL_VERTEX_ARRAY);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    static const float plain[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glBufferData(GL_ARRAY_BUFFER, sizeof(plain), plain, GL_STATIC_DRAW);
    glVertexPointer(2, GL_FLOAT, 0, NULL);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[1]);
    glEnableClientState(GL_COLOR_ARRAY);
    for (int k = 0; k < 8; ++k)
        for (int n = 3; n <= 4; ++n) sweep("colors", &types[k], n, 0);
    glDisableClientState(GL_COLOR_ARRAY);
    struct type whole = types[2];
    whole.one = 1;
    for (int n = 2; n <= 4; ++n) sweep("positions", &whole, n, 1);
    whole = types[4];
    whole.one = 1;
    for (int n = 2; n <= 4; ++n) sweep("positions", &whole, n, 1);
    for (int k = 6; k < 8; ++k)
        for (int n = 2; n <= 4; ++n) sweep("positions", &types[k], n, 1);
    printf("error %x\n", glGetError());
    return 0;
}
