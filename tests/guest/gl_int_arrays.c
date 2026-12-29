// Vertex arrays of 32-bit integers, which programs brought over from fixed point numbers use for positions, normals and
// texture coordinates: from memory and from buffers, by index, in display lists and for a shader's attributes.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

enum { SIZE = 32, ONE = 65536 };

struct vertex {
    GLint at[3], normal[3], texture[2], color[4];
    GLuint plain[4];
};

static struct vertex corners[4];
static GLuint buffers[2];

static void pixel(const char *label)
{
    unsigned char p[2][4];
    glReadPixels(8, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p[0]);
    glReadPixels(24, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p[1]);
    printf("%s: %02x%02x%02x %02x%02x%02x error %x\n", label, p[0][0], p[0][1], p[0][2], p[1][0], p[1][1], p[1][2], glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
}

static void arrays(const struct vertex *v)
{
    glVertexPointer(3, GL_INT, sizeof(*v), v->at);
    glNormalPointer(GL_INT, sizeof(*v), v->normal);
    glTexCoordPointer(2, GL_INT, sizeof(*v), v->texture);
    glColorPointer(4, GL_INT, sizeof(*v), v->color);
}

static void draw(const char *label)
{
    static const GLubyte order[] = {0, 1, 2, 3};
    char text[64];
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    snprintf(text, sizeof(text), "%s", label);
    pixel(text);
    glDrawElements(GL_TRIANGLE_STRIP, 4, GL_UNSIGNED_BYTE, order);
    snprintf(text, sizeof(text), "%s by index", label);
    pixel(text);
}

static void sweep(const char *from)
{
    char text[64];
    glEnableClientState(GL_VERTEX_ARRAY);
    glColor3f(1, 0.5f, 0.25f);
    snprintf(text, sizeof(text), "%s positions", from);
    draw(text);
    glEnableClientState(GL_COLOR_ARRAY);
    snprintf(text, sizeof(text), "%s colors", from);
    draw(text);
    glDisableClientState(GL_COLOR_ARRAY);
    glColor3f(1, 1, 1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_TEXTURE_2D);
    snprintf(text, sizeof(text), "%s texture", from);
    draw(text);
    glDisable(GL_TEXTURE_2D);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    snprintf(text, sizeof(text), "%s normals", from);
    draw(text);
    glDisable(GL_LIGHTING);
    glDisableClientState(GL_NORMAL_ARRAY);
    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glEndList();
    glCallList(list);
    snprintf(text, sizeof(text), "%s in a list", from);
    pixel(text);
    glDeleteLists(list, 1);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static GLuint shader(void)
{
    static const char *vertex = "attribute vec4 at; attribute vec4 plain; attribute vec4 part; varying vec4 c;\n"
                                "void main() { c = vec4(plain.x / 100.0, part.y, plain.z / 1000.0, 1.0); gl_Position = vec4(at.xyz / 65536.0, 1.0); }\n";
    static const char *fragment = "varying vec4 c; void main() { gl_FragColor = c; }\n";
    GLuint p = glCreateProgram(), s[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    glShaderSource(s[0], 1, &vertex, NULL);
    glShaderSource(s[1], 1, &fragment, NULL);
    for (int k = 0; k < 2; ++k) {
        glCompileShader(s[k]);
        glAttachShader(p, s[k]);
    }
    glBindAttribLocation(p, 0, "at");
    glBindAttribLocation(p, 1, "plain");
    glBindAttribLocation(p, 2, "part");
    glLinkProgram(p);
    return p;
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
    GLuint framebuffer, renderbuffer, texture;
    glGenFramebuffersEXT(1, &framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glGenRenderbuffersEXT(1, &renderbuffer);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, renderbuffer);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, SIZE, SIZE);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, renderbuffer);
    glViewport(0, 0, SIZE, SIZE);
    static const GLubyte image[2][4] = {{255, 0, 0, 255}, {0, 255, 255, 255}};
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    for (int k = 0; k < 4; ++k) {
        int right = k & 1, top = k >> 1;
        struct vertex v = {{right ? ONE : -ONE, top ? ONE : -ONE, 0}, {0, 0, 0x7fffffff}, {right ? ONE : 0, top ? ONE : 0},
                           {0x7fffffff, 0, 0x40000000, 0x7fffffff}, {50, 0, 250, 1}};
        corners[k] = v;
    }
    glMatrixMode(GL_MODELVIEW);
    glScalef(1.0f / ONE, 1.0f / ONE, 1.0f / ONE);
    glEnable(GL_NORMALIZE);
    glMatrixMode(GL_TEXTURE);
    glScalef(1.0f / ONE, 1.0f / ONE, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    arrays(corners);
    sweep("memory");
    glGenBuffers(2, buffers);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    arrays(NULL);
    sweep("buffer");
    glUseProgram(shader());
    for (int k = 0; k < 3; ++k) glEnableVertexAttribArray(k);
    glVertexAttribPointer(0, 3, GL_INT, GL_FALSE, sizeof(struct vertex), NULL);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_INT, GL_FALSE, sizeof(struct vertex), ((struct vertex *)NULL)->plain);
    glVertexAttribPointer(2, 4, GL_INT, GL_TRUE, sizeof(struct vertex), ((struct vertex *)NULL)->normal);
    draw("shader");
    enum { TIMES = 12 };
    GLuint each[TIMES][4];
    memset(each, 0, sizeof(each));
    for (int k = 0; k < TIMES; ++k) each[k][0] = k * 9;
    glBindBuffer(GL_ARRAY_BUFFER, buffers[1]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(each), each, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_INT, GL_FALSE, 0, NULL);
    glVertexAttribDivisorARB(1, 1);
    glDrawArraysInstancedARB(GL_TRIANGLE_STRIP, 0, 4, TIMES);
    pixel("the last of 12 instances");
    glDrawArraysInstancedARB(GL_TRIANGLE_STRIP, 1, 3, 3);
    pixel("the last of 3 from the second corner on");
    return 0;
}
