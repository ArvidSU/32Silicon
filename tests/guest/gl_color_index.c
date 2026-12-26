// sdk: 10.6
// Color index state, which is kept although no buffer holds indices. The index of the raster position follows the
// current one in OpenGL, not in Apple's, and is not compared here.
#include "gl_offscreen.h"

static void state(const char *label)
{
    static const GLenum names[] = {GL_CURRENT_INDEX, GL_INDEX_CLEAR_VALUE, GL_INDEX_MODE, GL_INDEX_BITS};
    GLint v;
    printf("%s:", label);
    for (int k = 0; k < 4; ++k) {
        GLfloat f = -9;
        glGetFloatv(names[k], &f);
        printf(" %g", f);
    }
    glGetIntegerv(GL_INDEX_WRITEMASK, &v);
    printf(" mask %x error %x\n", v, glGetError());
}

int main(void)
{
    GLint i = 11;
    GLshort s = 12;
    GLdouble d = 13.5;
    GLfloat f = 14.5;
    GLubyte u = 15;
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    state("first");
    glIndexi(5);
    glClearIndex(3.75);
    glIndexMask(0x1f);
    state("set");
    glIndexd(2.5);
    state("double");
    glIndexf(7.25);
    state("float");
    glIndexs(-3);
    state("short");
    glIndexub(200);
    state("byte");
    glIndexiv(&i);
    state("int at");
    glIndexsv(&s);
    state("short at");
    glIndexdv(&d);
    state("double at");
    glIndexfv(&f);
    state("float at");
    glIndexubv(&u);
    state("byte at");
    glPushAttrib(GL_CURRENT_BIT);
    glIndexi(99);
    glPopAttrib();
    state("popped");
    glBegin(GL_POINTS);
    glIndexi(43);
    glEnd();
    state("between begin and end");
    glBegin(GL_POINTS);
    glClearIndex(1);
    glEnd();
    state("clear index there");
    glBegin(GL_POINTS);
    glIndexMask(1);
    glEnd();
    state("mask there");
    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glIndexi(77);
    glClearIndex(6);
    glIndexMask(0xff);
    glEndList();
    state("compiled");
    glCallList(list);
    state("called");

    static const GLubyte indices[4] = {1, 2, 3, 4};
    GLint type, stride;
    GLvoid *at;
    glIndexPointer(GL_UNSIGNED_BYTE, 0, indices);
    glGetIntegerv(GL_INDEX_ARRAY_TYPE, &type);
    glGetIntegerv(GL_INDEX_ARRAY_STRIDE, &stride);
    glGetPointerv(GL_INDEX_ARRAY_POINTER, &at);
    printf("array %x %d %d enabled %d error %x\n", type, stride, at == indices, glIsEnabled(GL_INDEX_ARRAY), glGetError());
    glEnableClientState(GL_INDEX_ARRAY);
    printf("enabled %d error %x\n", glIsEnabled(GL_INDEX_ARRAY), glGetError());
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glDisableClientState(GL_INDEX_ARRAY);
    glIndexPointer(GL_FLOAT, 8, NULL);
    glPopClientAttrib();
    glGetIntegerv(GL_INDEX_ARRAY_TYPE, &type);
    printf("popped %x enabled %d error %x\n", type, glIsEnabled(GL_INDEX_ARRAY), glGetError());
    glIndexPointer(GL_UNSIGNED_SHORT, 0, indices);
    printf("wrong type %x\n", glGetError());
    glIndexPointer(GL_FLOAT, -1, indices);
    printf("wrong stride %x\n", glGetError());
    offscreen_close();
    return 0;
}
