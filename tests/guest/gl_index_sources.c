// sdk: 10.6
// Element buffers whose contents the GPU still has to write when a draw asks for them, and draws whose indices lie outside of them.
#include "gl_offscreen.h"
#include <dlfcn.h>

#ifndef GL_COPY_READ_BUFFER
#define GL_COPY_READ_BUFFER 0x8F36
#define GL_COPY_WRITE_BUFFER 0x8F37
#endif

enum { SIZE = 32, FAR = 1 << 20 };

static const GLfloat corners[8][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}, {0, -1}, {0, 0}, {-1, 0}};
static const GLushort whole[] = {0, 1, 2, 0, 2, 3, 0, 1, 2, 3}, small[] = {4, 5, 6, 4, 6, 7, 4, 5, 6, 7};
static const GLsizei triangles[] = {3, 3}, quads[] = {4};
static const GLvoid *const from_triangles[] = {(void *)0, (void *)6}, *const from_quads[] = {(void *)12};

static void draw(int how)
{
    switch (how) {
    case 0: glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, 0); break;
    case 1: glMultiDrawElements(GL_TRIANGLES, triangles, GL_UNSIGNED_SHORT, (const GLvoid **)from_triangles, 2); break;
    case 2: glDrawElements(GL_QUADS, 4, GL_UNSIGNED_SHORT, (void *)12); break;
    case 3: glMultiDrawElements(GL_QUADS, quads, GL_UNSIGNED_SHORT, (const GLvoid **)from_quads, 1); break;
    }
}

static int covered(void)
{
    static GLubyte p[SIZE * SIZE * 4];
    int n = 0;
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, p);
    for (int k = 0; k < SIZE * SIZE; ++k) n += p[4 * k] > 0;
    return n;
}

int main(void)
{
    static const char *const names[] = {"glDrawElements triangles", "glMultiDrawElements triangles", "glDrawElements quads", "glMultiDrawElements quads"};
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    void (*copy)(GLenum, GLenum, GLintptr, GLintptr, GLsizeiptr) = (void (*)(GLenum, GLenum, GLintptr, GLintptr, GLsizeiptr))dlsym(RTLD_DEFAULT, "glCopyBufferSubData");
    GLuint b[3];
    glGenBuffers(3, b);
    glBindBuffer(GL_ARRAY_BUFFER, b[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glVertexPointer(2, GL_FLOAT, 0, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glBindBuffer(GL_COPY_READ_BUFFER, b[2]);
    glBufferData(GL_COPY_READ_BUFFER, sizeof(whole), whole, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(small) + 4, NULL, GL_STATIC_DRAW);

    for (int how = 0; how < 4; ++how) {
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, sizeof(small), small);
        glClear(GL_COLOR_BUFFER_BIT);
        if (copy) copy(GL_COPY_READ_BUFFER, GL_ELEMENT_ARRAY_BUFFER, 0, 0, sizeof(whole));
        else glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, sizeof(whole), whole);
        draw(how);
        printf("%s after a copy: %d\n", names[how], covered());
    }

    for (int how = 0; how < 4; ++how) {
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, sizeof(small), small);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, sizeof(whole), whole);
        draw(how);
        printf("%s after a part was replaced: %d\n", names[how], covered());
    }

    static const GLsizei twice[] = {6, 6}, four[] = {4, 4};
    static const uintptr_t outside[] = {FAR, 0x40000000, 0xfffffff0u};
    for (int k = 0; k < 3; ++k) {
        const GLvoid *at[] = {(void *)0, (void *)outside[k]}, *corner[] = {(void *)12, (void *)outside[k]};
        glClear(GL_COLOR_BUFFER_BIT);
        glMultiDrawElements(GL_TRIANGLES, twice, GL_UNSIGNED_SHORT, at, 2);
        printf("outside %d: %d", k, covered());
        glClear(GL_COLOR_BUFFER_BIT);
        glMultiDrawElements(GL_QUADS, four, GL_UNSIGNED_SHORT, corner, 2);
        printf(" %d", covered());
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawElements(GL_QUADS, 4, GL_UNSIGNED_SHORT, (void *)outside[k]);
        glShadeModel(GL_FLAT);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, (void *)outside[k]);
        glShadeModel(GL_SMOOTH);
        printf(" %d\n", covered());
    }
    printf("error %x\n", glGetError());
    glDeleteBuffers(3, b);
    offscreen_close();
    return 0;
}
