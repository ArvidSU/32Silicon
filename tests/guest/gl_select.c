// sdk: 10.6
// Selection: the name stack, hit records and what counts as a hit.
#include "gl_offscreen.h"

static GLuint hits[256];

static void begin(void)
{
    memset(hits, 0xee, sizeof(hits));
    glSelectBuffer(256, hits);
    glRenderMode(GL_SELECT);
    glInitNames();
    glPushName(0);
}

static void finish(const char *label)
{
    GLint n = glRenderMode(GL_RENDER);
    printf("%s: %d", label, n);
    const GLuint *p = hits;
    for (int k = 0; k < n; ++k) {
        GLuint names = p[0];
        printf(" [%.3f %.3f", p[1] / 4294967295.0, p[2] / 4294967295.0);
        p += 3;
        for (GLuint i = 0; i < names && p < hits + 256; ++i) printf(" %u", *p++);
        printf("]");
    }
    printf(" error %x\n", glGetError());
}

static void square(float x, float y, float size, float z)
{
    glBegin(GL_QUADS);
    glVertex3f(x, y, z);
    glVertex3f(x + size, y, z);
    glVertex3f(x + size, y + size, z);
    glVertex3f(x, y + size, z);
    glEnd();
}

static int pixels(void)
{
    static unsigned char out[32 * 32 * 4];
    int count = 0;
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, out);
    for (int k = 0; k < 32 * 32; ++k) count += out[k * 4] != 0;
    return count;
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    GLint v = -1, w = -1;
    glGetIntegerv(GL_RENDER_MODE, &v);
    glGetIntegerv(GL_MAX_NAME_STACK_DEPTH, &w);
    printf("mode %x depth at least 64 %d\n", v, w >= 64);

    printf("leaving render mode returns %d\n", glRenderMode(GL_RENDER));
    glRenderMode(GL_SELECT);
    printf("without a buffer error %x\n", glGetError());
    glGetIntegerv(GL_RENDER_MODE, &v);
    printf("mode %x\n", v);
    glPushName(3);
    glLoadName(4);
    glPopName();
    glInitNames();
    glGetIntegerv(GL_NAME_STACK_DEPTH, &v);
    printf("names while rendering error %x depth %d\n", glGetError(), v);
    glSelectBuffer(256, hits);
    GLvoid *pointer = NULL;
    glGetPointerv(GL_SELECTION_BUFFER_POINTER, &pointer);
    glGetIntegerv(GL_SELECTION_BUFFER_SIZE, &v);
    printf("buffer %d size %d error %x\n", pointer == hits, v, glGetError());
    glSelectBuffer(-1, hits);
    printf("negative size error %x\n", glGetError());
    glRenderMode(0x1234);
    printf("bad mode error %x\n", glGetError());

    glRenderMode(GL_SELECT);
    glGetIntegerv(GL_RENDER_MODE, &v);
    printf("mode %x\n", v);
    glSelectBuffer(16, hits);
    printf("buffer while selecting error %x\n", glGetError());
    glLoadName(1);
    printf("load on an empty stack error %x\n", glGetError());
    glPopName();
    printf("pop from an empty stack error %x\n", glGetError());
    for (int k = 0; k < w; ++k) glPushName(k);
    printf("full error %x", glGetError());
    glPushName(99);
    printf(" then %x", glGetError());
    glGetIntegerv(GL_NAME_STACK_DEPTH, &v);
    printf(" depth %d\n", v == w);
    printf("no hits %d\n", glRenderMode(GL_RENDER));

    glMatrixMode(GL_PROJECTION);
    glOrtho(0, 32, 0, 32, 0, 10);
    glMatrixMode(GL_MODELVIEW);

    begin();
    glLoadName(1);
    square(2, 2, 8, -1);
    glLoadName(2);
    square(40, 2, 8, -1);
    glLoadName(3);
    square(28, 28, 20, -5);
    glLoadName(4);
    square(-10, -10, 100, -9);
    finish("squares");

    begin();
    glLoadName(7);
    square(2, 2, 8, -1);
    square(12, 2, 8, -4);
    square(12, 12, 8, -2);
    glPushName(8);
    glPushName(9);
    square(2, 2, 2, -6);
    glPopName();
    square(2, 2, 2, -7);
    glPopName();
    finish("merged and nested");

    glRenderMode(GL_SELECT);
    square(2, 2, 8, -1);
    printf("no names: %d", glRenderMode(GL_RENDER));
    printf(" count %u error %x\n", hits[0], glGetError());

    begin();
    glLoadName(1);
    glBegin(GL_LINES);
    glVertex3f(-5, 16, -1);
    glVertex3f(40, 16, -6);
    glEnd();
    glLoadName(2);
    glBegin(GL_POINTS);
    glVertex3f(16, 16, -3);
    glVertex3f(16, 16, -30);
    glEnd();
    glLoadName(3);
    glBegin(GL_POINTS);
    glVertex3f(33, 16, -3);
    glEnd();
    glLoadName(4);
    glBegin(GL_LINE_LOOP);
    glVertex3f(-1, -40, -1);
    glVertex3f(-1, 60, -1);
    glVertex3f(40, 60, -1);
    glEnd();
    glLoadName(5);
    glBegin(GL_TRIANGLES);
    glVertex3f(16, 16, 5);
    glVertex3f(20, 16, -5);
    glVertex3f(16, 20, -5);
    glEnd();
    finish("lines, points and clipping");

    begin();
    glLoadName(1);
    glBegin(GL_LINES);
    glVertex3f(5, 5, -5);
    glEnd();
    glBegin(GL_TRIANGLES);
    glVertex3f(5, 5, -5);
    glVertex3f(6, 5, -5);
    glEnd();
    glBegin(GL_QUADS);
    glEnd();
    glLoadName(2);
    glBegin(GL_TRIANGLES);
    glVertex3f(5, 5, -5);
    glVertex3f(6, 5, -5);
    glVertex3f(7, 5, -5);
    glEnd();
    finish("incomplete and flat");

    glEnable(GL_CULL_FACE);
    begin();
    glLoadName(1);
    square(2, 2, 8, -1);
    glLoadName(2);
    glFrontFace(GL_CW);
    square(2, 2, 8, -2);
    glLoadName(3);
    glCullFace(GL_FRONT);
    square(2, 2, 8, -3);
    glLoadName(4);
    glCullFace(GL_FRONT_AND_BACK);
    square(2, 2, 8, -4);
    glLoadName(5);
    glBegin(GL_LINES);
    glVertex3f(5, 5, -5);
    glVertex3f(6, 5, -5);
    glEnd();
    finish("culling");
    glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    static const GLdouble plane[4] = {1, 0, 0, -16};
    glClipPlane(GL_CLIP_PLANE0, plane);
    glEnable(GL_CLIP_PLANE0);
    begin();
    glLoadName(1);
    square(2, 2, 8, -1);
    glLoadName(2);
    square(20, 2, 8, -2);
    glLoadName(3);
    glBegin(GL_LINES);
    glVertex3f(0, 5, 0);
    glVertex3f(32, 5, -10);
    glEnd();
    finish("clip plane");
    glDisable(GL_CLIP_PLANE0);

    glDepthRange(0.25, 0.75);
    begin();
    glLoadName(1);
    square(2, 2, 8, 0);
    square(2, 2, 8, -10);
    finish("depth range");
    glDepthRange(0, 1);

    static const GLfloat corners[] = {2, 2, -1, 10, 2, -1, 2, 10, -1, 10, 10, -1, 50, 50, -3, 60, 50, -3, 50, 60, -3, 60, 60, -3};
    static const GLushort in[] = {0, 1, 2, 3}, out[] = {4, 5, 6, 7};
    static const GLint first[] = {4, 0};
    static const GLsizei count[] = {4, 4};
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, corners);
    begin();
    glLoadName(1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glLoadName(2);
    glDrawArrays(GL_TRIANGLE_STRIP, 4, 4);
    glLoadName(3);
    glDrawElements(GL_TRIANGLE_STRIP, 4, GL_UNSIGNED_SHORT, in);
    glLoadName(4);
    glDrawRangeElements(GL_TRIANGLE_STRIP, 4, 7, 4, GL_UNSIGNED_SHORT, out);
    glLoadName(5);
    glMultiDrawArrays(GL_TRIANGLE_STRIP, first, count, 2);
    glLoadName(6);
    glBegin(GL_POINTS);
    glArrayElement(3);
    glEnd();
    finish("arrays");
    GLuint buffer = 0;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glVertexPointer(3, GL_FLOAT, 0, NULL);
    begin();
    glLoadName(1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glLoadName(2);
    glDrawArrays(GL_TRIANGLE_STRIP, 4, 4);
    finish("buffer object");
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableClientState(GL_VERTEX_ARRAY);

    GLuint list = glGenLists(2);
    glNewList(list, GL_COMPILE);
    glLoadName(11);
    square(2, 2, 8, -1);
    glPushName(12);
    square(2, 2, 8, -2);
    glPopName();
    glEndList();
    glNewList(list + 1, GL_COMPILE);
    glInitNames();
    glPushName(13);
    glCallList(list);
    glEndList();
    printf("compiling error %x\n", glGetError());
    begin();
    glCallList(list);
    finish("a list");
    begin();
    glCallList(list + 1);
    finish("a list with a list");

    static const unsigned char bits[8] = {255, 255, 255, 255, 255, 255, 255, 255}, texels[4 * 4 * 4];
    begin();
    glLoadName(1);
    glRasterPos3f(5, 5, -5);
    glLoadName(2);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glLoadName(3);
    glBitmap(8, 8, 0, 0, 0, 0, bits);
    glLoadName(4);
    glCopyPixels(0, 0, 4, 4, GL_COLOR);
    glLoadName(5);
    glRasterPos3f(50, 5, -5);
    glLoadName(6);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glLoadName(8);
    glRectf(1, 1, 2, 2);
    finish("raster");
    /* Apple's record has the depth of the last glRasterPos here, not the 0.25 the specification asks for. */
    begin();
    glWindowPos3f(3, 3, 0.25f);
    printf("window position %d\n", glRenderMode(GL_RENDER));

    glRasterPos3f(5, 5, -5);
    glColor3f(1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    square(0, 0, 8, -1);
    begin();
    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    square(0, 0, 16, -1);
    glBitmap(8, 8, 0, 0, 0, 0, bits);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    finish("nothing is drawn");
    printf("lit pixels %d\n", pixels());
    glClearColor(0, 0, 0, 0);

    glSelectBuffer(10, hits);
    memset(hits, 0xee, sizeof(hits));
    glRenderMode(GL_SELECT);
    glInitNames();
    glPushName(1);
    square(2, 2, 8, -1);
    glLoadName(2);
    square(2, 2, 8, -1);
    glLoadName(3);
    square(2, 2, 8, -1);
    v = glRenderMode(GL_RENDER);
    printf("overflow %d: %u %u, %u %u, %x %x untouched %d error %x\n", v, hits[0], hits[3], hits[4], hits[7], hits[8] == 1,
           hits[9] == hits[1], hits[10] == 0xeeeeeeee, glGetError());
    glSelectBuffer(4, hits);
    begin();
    glSelectBuffer(4, hits);
    glLoadName(6);
    square(2, 2, 8, -1);
    printf("back to select %d\n", glRenderMode(GL_SELECT));
    glPushName(5);
    square(2, 2, 8, -1);
    printf("again %d", glRenderMode(GL_SELECT));
    printf(" names %u last %u\n", hits[0], hits[3]);
    printf("render %d error %x\n", glRenderMode(GL_RENDER), glGetError());

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-1, 1, -1, 1, 1, 10);
    glMatrixMode(GL_MODELVIEW);
    glTranslatef(0, 0, -4);
    glRotatef(30, 1, 0, 0);
    glSelectBuffer(256, hits);
    begin();
    for (int k = 0; k < 5; ++k) {
        glLoadName(k);
        glPushMatrix();
        glTranslatef(k - 2, 0, 0);
        square(-0.25f, -0.25f, 0.5f, 0);
        glPopMatrix();
    }
    glLoadName(9);
    glBegin(GL_TRIANGLES);
    glVertex3f(0, 0, 0);
    glVertex3f(1, 0, 0);
    glVertex3f(0, 0, 20);
    glEnd();
    finish("perspective");

    glBegin(GL_POINTS);
    v = glRenderMode(GL_SELECT);
    glEnd();
    printf("inside begin %d error %x\n", v, glGetError());
    glRenderMode(GL_SELECT);
    glBegin(GL_POINTS);
    glPushName(1);
    glEnd();
    printf("name inside begin error %x\n", glGetError());
    glRenderMode(GL_RENDER);
    offscreen_close();
    return 0;
}
