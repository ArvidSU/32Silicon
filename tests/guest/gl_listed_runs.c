// sdk: 10.6
// Long glBegin...glEnd runs in display lists look the same on every use of the list, and leave the same state behind.
#include "gl_offscreen.h"

enum { SIZE = 64, CELLS = 8 };

static GLubyte first[SIZE * SIZE * 4], again[SIZE * SIZE * 4];

static void begin(void)
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glColor4f(0.25f, 0.5f, 0.75f, 1);
    glNormal3f(0, 0, 1);
    glMultiTexCoord2f(GL_TEXTURE0, 0, 0);
}

static unsigned sum(const GLubyte *p)
{
    unsigned s = 0;
    for (int k = 0; k < SIZE * SIZE * 4; ++k) s += p[k] > 100 ? (unsigned)(k % 251 + 1) : 0;
    return s;
}

static void state(char *text)
{
    GLfloat c[4], n[3], t[4];
    glGetFloatv(GL_CURRENT_COLOR, c);
    glGetFloatv(GL_CURRENT_NORMAL, n);
    glGetFloatv(GL_CURRENT_TEXTURE_COORDS, t);
    sprintf(text, "color %.2f %.2f %.2f %.2f normal %.2f %.2f %.2f texture %.2f %.2f", c[0], c[1], c[2], c[3], n[0], n[1], n[2], t[0], t[1]);
}

static void uses(const char *name, GLuint list)
{
    char before[200], after[200];
    printf("%s:", name);
    for (int use = 0; use < 5; ++use) {
        begin();
        glCallList(list);
        state(use ? after : before);
        glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, use ? again : first);
        if (!use) printf(" lit %d", sum(first) != 0);
        else printf(" %s%s", memcmp(first, again, sizeof(first)) ? "differs" : "same", strcmp(before, after) ? " (state differs)" : "");
    }
    GLenum error = glGetError();
    printf("\n  %s%s\n", before, error ? " error" : "");
}

static void cell(int x, int y, int color)
{
    float a = x * 2.0f / CELLS - 1, b = y * 2.0f / CELLS - 1, s = 1.6f / CELLS;
    if (color) glColor3f((x & 1) ? 1.0f : 0.2f, (y & 1) ? 1.0f : 0.3f, (x + y) / (2.0f * CELLS));
    glVertex2f(a, b);
    if (color == 2) glColor3f(1, 0, 1);
    glVertex2f(a + s, b);
    glVertex2f(a + s, b + s);
    glVertex2f(a, b + s);
}

static void quads(int color)
{
    glBegin(GL_QUADS);
    for (int y = 0; y < CELLS; ++y)
        for (int x = 0; x < CELLS; ++x) cell(x, y, color);
    glEnd();
}

static void strips(GLenum mode)
{
    for (int y = 0; y < CELLS; ++y) {
        glColor3f(y & 1, 1, y / (float)CELLS);
        glBegin(mode);
        for (int x = 0; x <= 2 * CELLS; ++x) {
            glVertex2f(x * 0.9f / CELLS - 0.9f, y * 2.0f / CELLS - 1);
            glVertex2f(x * 0.9f / CELLS - 0.9f, y * 2.0f / CELLS - 0.8f);
        }
        glEnd();
    }
}

static void lists(void)
{
    glNewList(1, GL_COMPILE);
    quads(1);
    glEndList();
    uses("quads with colors", 1);

    glNewList(2, GL_COMPILE);
    quads(0);
    glEndList();
    uses("the color of the caller", 2);

    glNewList(3, GL_COMPILE);
    glBegin(GL_QUADS);
    for (int k = 0; k < 40; ++k) cell(k % CELLS, k / CELLS, k >= 20);
    glEnd();
    glEndList();
    uses("a color from the middle on", 3);

    glNewList(4, GL_COMPILE);
    strips(GL_QUAD_STRIP);
    strips(GL_LINE_STRIP);
    strips(GL_POINTS);
    glColor3f(1, 1, 0);
    glEndList();
    uses("strips, lines and points", 4);

    glNewList(5, GL_COMPILE);
    glTranslatef(0.1f, 0, 0);
    quads(2);
    glRotatef(45, 0, 0, 1);
    quads(1);
    glCallList(1);
    glLoadIdentity();
    glTexCoord2f(0.5f, 0.25f);
    glNormal3f(0, 1, 0);
    glEndList();
    uses("moved, turned and nested", 5);

    glNewList(6, GL_COMPILE);
    glBegin(GL_QUADS);
    for (int k = 0; k < 200; ++k) cell(k % CELLS, (k / CELLS) % CELLS, 1);
    glEndList();
    printf("a list without its glEnd:");
    for (int use = 0; use < 3; ++use) {
        begin();
        glCallList(6);
        cell(0, 0, 1);
        glEnd();
        glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, use ? again : first);
        printf(" %s", use ? memcmp(first, again, sizeof(first)) ? "differs" : "same" : sum(first) ? "lit" : "dark");
    }
    printf(" error %x\n", glGetError());

    glNewList(7, GL_COMPILE);
    for (int k = 0; k < 200; ++k) cell(k % CELLS, (k / CELLS) % CELLS, 2);
    glEndList();
    printf("a list for inside glBegin:");
    for (int use = 0; use < 3; ++use) {
        begin();
        glBegin(GL_QUADS);
        glCallList(7);
        glEnd();
        glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, use ? again : first);
        printf(" %s", use ? memcmp(first, again, sizeof(first)) ? "differs" : "same" : sum(first) ? "lit" : "dark");
    }
    printf(" error %x\n", glGetError());
}

static void modes(void)
{
    GLfloat light[4] = {0.3f, 0.4f, 1, 0};
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glLightfv(GL_LIGHT0, GL_POSITION, light);
    glNewList(8, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    for (int k = 0; k < 64; ++k) {
        float x = k % 8 / 4.0f - 1, y = k / 8 / 4.0f - 1;
        glNormal3f(x, y, 0.5f);
        glVertex2f(x, y);
        glVertex2f(x + 0.2f, y);
        glVertex2f(x, y + 0.2f);
    }
    glEnd();
    glEndList();
    uses("lit", 8);
    glEnable(GL_COLOR_MATERIAL);
    uses("lit with the color as material", 1);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_LIGHTING);

    glShadeModel(GL_FLAT);
    uses("flat", 5);
    begin();
    glCallList(5);
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, first);
    glShadeModel(GL_SMOOTH);
    begin();
    glCallList(5);
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, again);
    printf("flat and smooth %s\n", memcmp(first, again, sizeof(first)) ? "differ" : "are the same");

    glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    uses("outlines", 1);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    GLuint names[64];
    GLint hits[3];
    for (int use = 0; use < 3; ++use) {
        glSelectBuffer(64, names);
        glRenderMode(GL_SELECT);
        glInitNames();
        glPushName(9);
        glCallList(1);
        hits[use] = glRenderMode(GL_RENDER);
    }
    printf("selected %d %d %d\n", hits[0], hits[1], hits[2]);
    uses("after selecting", 1);
}

static void remade(void)
{
    int changed = 0;
    for (int k = 0; k < 40; ++k) {
        glNewList(1, GL_COMPILE);
        glTranslatef(k / 40.0f, 0, 0);
        quads(1);
        glLoadIdentity();
        glEndList();
        for (int use = 0; use < 3; ++use) {
            begin();
            glCallList(1);
        }
        memcpy(again, first, sizeof(first));
        glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, first);
        changed += memcmp(first, again, sizeof(first)) != 0;
    }
    printf("remade 40 times, most moved: %d\n", changed > 30);
    glDeleteLists(1, 8);
    begin();
    glCallList(1);
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, first);
    printf("deleted: %s error %x\n", sum(first) ? "lit" : "dark", glGetError());
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    lists();
    modes();
    remade();
    offscreen_close();
    return 0;
}
