// sdk: 10.6
// Display lists that draw from arrays, load textures, use programs, call other lists and are shared by two contexts.
#include "gl_offscreen.h"
#include <OpenGL/glu.h>

enum { SIZE = 32 };

static void picture(const char *name)
{
    GLubyte p[4];
    printf("%s", name);
    for (int y = SIZE - 4; y > 0; y -= 8) {
        printf(" ");
        for (int x = 4; x < SIZE; x += 8) {
            glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
            int v = (p[0] > 127) | (p[1] > 127) << 1 | (p[2] > 127) << 2;
            printf("%c", v ? "0123456789"[v] : '.');
        }
    }
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
    glClear(GL_COLOR_BUFFER_BIT);
}

static GLfloat corners[8] = {-1, -1, 0, -1, 0, 0, -1, 0};
static GLubyte paint[16] = {255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255};
static GLdouble doubles[12] = {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0};
static GLushort order[6] = {0, 1, 2, 0, 2, 3};

static void arrays(void)
{
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, paint);
    glNewList(1, GL_COMPILE);
    glDrawArrays(GL_QUADS, 0, 4);
    glEndList();
    picture("compiling glDrawArrays");
    GLfloat kept[8];
    memcpy(kept, corners, sizeof(kept));
    memset(corners, 0, sizeof(corners));
    paint[0] = paint[4] = paint[8] = paint[12] = 0;
    glCallList(1);
    picture("the arrays it had then");
    memcpy(corners, kept, sizeof(kept));
    for (int k = 0; k < 4; ++k) paint[4 * k + 1] = 255;
    glNewList(1, GL_COMPILE);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, order);
    glEndList();
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glPushMatrix();
    glTranslatef(1, 1, 0);
    glCallList(1);
    glPopMatrix();
    picture("glDrawElements, moved");
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_DOUBLE, 0, doubles);
    glColor3f(0, 0, 1);
    glNewList(1, GL_COMPILE_AND_EXECUTE);
    glDrawRangeElements(GL_TRIANGLES, 0, 3, 6, GL_UNSIGNED_SHORT, order);
    glEndList();
    picture("compiled and executed, of doubles");
    glColor3f(1, 1, 0);
    glCallList(1);
    picture("in the colour of the call");
    GLint first[2] = {0, 1};
    GLsizei count[2] = {3, 3};
    glNewList(1, GL_COMPILE);
    glMultiDrawArrays(GL_TRIANGLES, first, count, 2);
    glEndList();
    glCallList(1);
    picture("glMultiDrawArrays");
    glNewList(1, GL_COMPILE);
    glBegin(GL_QUADS);
    for (int k = 0; k < 4; ++k) glArrayElement(k);
    glEnd();
    glEndList();
    glDisableClientState(GL_VERTEX_ARRAY);
    glCallList(1);
    picture("glArrayElement");
    GLuint buffer;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, 0);
    glNewList(1, GL_COMPILE);
    glDrawArrays(GL_QUADS, 0, 4);
    glEndList();
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDeleteBuffers(1, &buffer);
    glCallList(1);
    picture("from a buffer that is gone");
}

static void whole(void)
{
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0), glVertex2f(-1, -1);
    glTexCoord2f(1, 0), glVertex2f(1, -1);
    glTexCoord2f(1, 1), glVertex2f(1, 1);
    glTexCoord2f(0, 1), glVertex2f(-1, 1);
    glEnd();
}

static void textures(void)
{
    GLubyte image[48];
    for (int k = 0; k < 16; ++k) image[3 * k] = k & 1 ? 255 : 0, image[3 * k + 1] = k & 4 ? 255 : 0, image[3 * k + 2] = 0;
    glBindTexture(GL_TEXTURE_2D, 3);
    glNewList(1, GL_COMPILE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 4, 4, 0, GL_RGB, GL_UNSIGNED_BYTE, image);
    glEnable(GL_TEXTURE_2D);
    glEndList();
    memset(image, 255, sizeof(image));
    GLint width = -1;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    printf("compiling glTexImage2D: width %d\n", width);
    glCallList(1);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    printf("calling it: width %d\n", width);
    glColor3f(1, 1, 1);
    whole();
    picture("the image it had then");
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 4);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 1);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
    for (int k = 0; k < 16; ++k) image[3 * k] = image[3 * k + 1] = 0, image[3 * k + 2] = k == 5 || k == 10 ? 255 : 0;
    glNewList(1, GL_COMPILE);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 1, 1, 2, 2, GL_RGB, GL_UNSIGNED_BYTE, image);
    glEndList();
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glCallList(1);
    whole();
    picture("glTexSubImage2D with skipped pixels");
    glNewList(1, GL_COMPILE);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, 4, 4);
    glEndList();
    glClearColor(0, 1, 1, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glCallList(1);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    whole();
    picture("glCopyTexSubImage2D");
    GLubyte block[8] = {0x00, 0xf8, 0x1f, 0x00, 0, 0, 0x55, 0x55};
    glNewList(1, GL_COMPILE);
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 4, 4, 0, 8, block);
    glEndList();
    memset(block, 0, sizeof(block));
    glCallList(1);
    whole();
    picture("glCompressedTexImage2D");
    glNewList(1, GL_COMPILE);
    GLubyte line[12] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255};
    glDisable(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGB, 4, 0, GL_RGB, GL_UNSIGNED_BYTE, line);
    glEnable(GL_TEXTURE_1D);
    glEndList();
    memset(line, 0, sizeof(line));
    glCallList(1);
    whole();
    picture("glTexImage1D");
    glDisable(GL_TEXTURE_1D);
    glNewList(1, GL_COMPILE);
    glTexImage2D(GL_PROXY_TEXTURE_2D, 0, GL_RGBA, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glEndList();
    glGetTexLevelParameteriv(GL_PROXY_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    printf("a proxy is asked at once: %d\n", width);
}

static void lists(void)
{
    static const GLfloat rows[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 1}};
    GLuint base = glGenLists(300);
    for (int k = 0; k < 4; ++k) {
        glNewList(base + (k == 3 ? 258 : k), GL_COMPILE);
        glColor3fv(rows[k]);
        glRectf(-1 + k * .5f, -1, -.5f + k * .5f, 1);
        glEndList();
    }
    glListBase(base);
    glCallLists(3, GL_UNSIGNED_BYTE, "\0\1\2");
    picture("glCallLists of GL_UNSIGNED_BYTE");
    glCallLists(1, GL_BYTE, "\1");
    glCallLists(1, GL_SHORT, (GLshort[]){0});
    glCallLists(1, GL_UNSIGNED_SHORT, (GLushort[]){258});
    picture("GL_BYTE, GL_SHORT and GL_UNSIGNED_SHORT");
    glCallLists(1, GL_INT, (GLint[]){1});
    glCallLists(1, GL_UNSIGNED_INT, (GLuint[]){0});
    glCallLists(1, GL_FLOAT, (GLfloat[]){2});
    picture("GL_INT, GL_UNSIGNED_INT and GL_FLOAT");
    glCallLists(2, GL_2_BYTES, (GLubyte[]){1, 2, 0, 0});
    picture("GL_2_BYTES");
    glCallLists(2, GL_3_BYTES, (GLubyte[]){0, 1, 2, 0, 0, 1});
    picture("GL_3_BYTES");
    glCallLists(2, GL_4_BYTES, (GLubyte[]){0, 0, 1, 2, 0, 0, 0, 2});
    picture("GL_4_BYTES");
    glCallLists(1, GL_DOUBLE, (GLdouble[]){1});
    picture("GL_DOUBLE");
    glListBase(0);
    glNewList(base + 10, GL_COMPILE);
    glCallLists(1, GL_UNSIGNED_BYTE, "\1");
    glEndList();
    glListBase(base);
    glCallList(base + 10);
    picture("the base at the time of the call");
    glListBase(0);
    glNewList(base + 11, GL_COMPILE);
    glCallList(base + 12);
    glEndList();
    glNewList(base + 12, GL_COMPILE);
    glColor3f(1, 0, 1);
    glRectf(-1, -1, 1, 0);
    glEndList();
    glCallList(base + 11);
    picture("a list made after the one that calls it");
    glNewList(base + 13, GL_COMPILE_AND_EXECUTE);
    glPushAttrib(GL_CURRENT_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, SIZE / 2, SIZE / 2);
    glCallList(base + 12);
    glPopAttrib();
    glRectf(0, 0, 1, 1);
    glEndList();
    picture("compiled and executed once");
    glColor3f(0, 1, 0);
    glCallList(base + 13);
    picture("and called");
    GLint value;
    glNewList(base + 14, GL_COMPILE);
    glGetIntegerv(GL_LIST_INDEX, &value);
    printf("GL_LIST_INDEX %d", value - (int)base);
    glGetIntegerv(GL_LIST_MODE, &value);
    printf(" GL_LIST_MODE %x", value);
    printf(" glIsList %d", glIsList(base + 14));
    glNewList(base + 15, GL_COMPILE);
    printf(" error %x", glGetError());
    glEndList();
    printf(" glIsList %d\n", glIsList(base + 14));
    glEndList();
    printf("glEndList without glNewList %x\n", glGetError());
    glDeleteLists(base, 300);
    printf("deleted: %d %d\n", glIsList(base), glIsList(base + 258));
}

static void program(void)
{
    const char *vertex = "void main() { gl_Position = gl_Vertex; }", *fragment = "uniform vec3 c; uniform mat2 m; void main() { gl_FragColor = vec4(c, 1.0) + vec4(m[1], 0.0, 0.0); }";
    GLuint p = glCreateProgram(), v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vertex, NULL);
    glShaderSource(f, 1, &fragment, NULL);
    glCompileShader(v);
    glCompileShader(f);
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLfloat m[4] = {0, 0, 1, 0};
    glNewList(1, GL_COMPILE);
    glUseProgram(p);
    glUniform3f(glGetUniformLocation(p, "c"), 0, 0, 1);
    glUniformMatrix2fv(glGetUniformLocation(p, "m"), 1, GL_FALSE, m);
    glRectf(-1, 0, 1, 1);
    glUseProgram(0);
    glEndList();
    m[2] = 0;
    GLint now;
    glGetIntegerv(GL_CURRENT_PROGRAM, &now);
    printf("compiling glUseProgram: %d\n", now);
    glCallList(1);
    picture("a program and its uniforms");
}

static void shared(void)
{
    CGLContextObj other = NULL;
    printf("shared context %d\n", CGLCreateContext(offscreen_format, offscreen_context, &other));
    glNewList(40, GL_COMPILE);
    glColor3f(1, 0, 0);
    glRectf(-1, -1, 1, 1);
    glEndList();
    glFlush();
    CGLSetCurrentContext(other);
    CGLSetPBuffer(other, offscreen_buffer, 0, 0, 0);
    glViewport(0, 0, SIZE, SIZE);
    glDrawBuffer(GL_FRONT);
    glReadBuffer(GL_FRONT);
    printf("the other context: glIsList %d\n", glIsList(40));
    glClear(GL_COLOR_BUFFER_BIT);
    glCallList(40);
    picture("drawn there");
    CGLSetCurrentContext(offscreen_context);
    CGLDestroyContext(other);
    glCallList(40);
    picture("and here");
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    arrays();
    textures();
    lists();
    program();
    shared();
    offscreen_close();
    return 0;
}
