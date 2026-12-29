// sdk: 10.6
// Clip planes with every kind of vertex stage, and which coordinates they are held against.
#include "gl_offscreen.h"

enum { SIZE = 16 };

static GLuint program(const char *vertex)
{
    static const char *const fragment = "void main() { gl_FragColor = vec4(1.0); }";
    const char *text[2] = {vertex, fragment};
    GLuint p = glCreateProgram();
    for (int k = 0; k < 2; ++k) {
        if (!text[k]) continue;
        GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &text[k], NULL);
        glCompileShader(s);
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    GLint linked;
    glGetProgramiv(p, GL_LINK_STATUS, &linked);
    if (!linked) printf("a program does not link\n");
    return p;
}

static void show(const char *name)
{
    GLubyte p[SIZE][SIZE][4];
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%-34s ", name);
    for (int x = 0; x < SIZE; ++x) putchar(p[5][x][0] ? '#' : '.');
    putchar(' ');
    for (int y = 0; y < SIZE; ++y) putchar(p[y][13][0] ? '#' : '.');
    GLenum error = glGetError();
    if (error) printf(" error %x", error);
    printf("\n");
}

/* x and y go over the window, z from -1 to 1 with x */
static void vertices(GLenum mode)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(mode);
    if (mode == GL_POINTS) {
        for (int y = 0; y < SIZE; ++y)
            for (int x = 0; x < SIZE; ++x) glVertex3f((x + .5f) / 4 - 2 - .25f, (y + .5f) / 8 - 1, -((x + .5f) / 8 - 1));
    } else if (mode == GL_LINES) {
        for (int y = 0; y < SIZE; y += 4) {
            glVertex3f(-2.25f, (y + 2) / 8.f - 1, 1);
            glVertex3f(1.75f, (y + 2) / 8.f - 1, -1);
        }
    } else {
        for (int k = 0; k < 4; ++k) {
            float x = k == 1 || k == 2 ? 1 : -1, y = k > 1 ? 1 : -1;
            glVertex3f(2 * x - .25f, y, -x);
        }
    }
    glEnd();
}

static void plane(int n, double a, double b, double c, double d)
{
    const GLdouble equation[4] = {a, b, c, d};
    glClipPlane(GL_CLIP_PLANE0 + n, equation);
}

static void planes(const char *name, GLenum mode)
{
    char text[64];
    static const struct {
        const char *name;
        double e[4];
    } tries[] = {{"x > .5", {1, 0, 0, -.5}}, {"y < .25", {0, -1, 0, .25}}, {"z > 0", {0, 0, 1, 0}}, {"z < -.5", {0, 0, -1, -.5}}, {"nowhere", {0, 0, 0, -1}}};
    for (int k = 0; k < 5; ++k) {
        plane(0, tries[k].e[0], tries[k].e[1], tries[k].e[2], tries[k].e[3]);
        glEnable(GL_CLIP_PLANE0);
        vertices(mode);
        snprintf(text, sizeof(text), "%s, %s", name, tries[k].name);
        show(text);
        glDisable(GL_CLIP_PLANE0);
    }
    vertices(mode);
    snprintf(text, sizeof(text), "%s, off", name);
    show(text);
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glScalef(.5f, 1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    static const char *const sources[][2] = {
        {"clip vertex in eye space", "void main() { gl_ClipVertex = gl_ModelViewMatrix * (gl_Vertex + vec4(.25, 0, 0, 0)); gl_Position = ftransform() + vec4(.125, 0, 0, 0); }"},
        {"clip vertex as position", "void main() { gl_Position = gl_ProjectionMatrix * (gl_Vertex + vec4(.25, 0, 0, 0)); gl_ClipVertex = gl_Position; }"},
        {"no clip vertex", "void main() { gl_Position = gl_ProjectionMatrix * (gl_Vertex + vec4(.25, 0, 0, 0)); }"},
        {"no clip vertex, w of 2", "void main() { gl_Position = 2.0 * (gl_ProjectionMatrix * (gl_Vertex + vec4(.25, 0, 0, 0))); }"},
        {"ftransform", "void main() { gl_Position = ftransform(); }"},
    };
    planes("fixed", GL_QUADS);
    planes("fixed points", GL_POINTS);
    glLineWidth(3);
    planes("fixed wide lines", GL_LINES);
    glLineWidth(1);
    glUseProgram(program(NULL));
    planes("fragment shader only", GL_QUADS);
    GLuint names[5];
    for (int k = 0; k < 5; ++k) {
        names[k] = program(sources[k][1]);
        glUseProgram(names[k]);
        planes(sources[k][0], GL_QUADS);
    }

    glUseProgram(names[2]);
    plane(0, 1, 0, 0, .5);
    plane(1, -1, 0, 0, .5);
    plane(5, 0, 1, 0, .5);
    glEnable(GL_CLIP_PLANE0);
    glEnable(GL_CLIP_PLANE1);
    vertices(GL_QUADS);
    show("two planes");
    glEnable(GL_CLIP_PLANE5);
    vertices(GL_QUADS);
    show("and the sixth");
    glDisable(GL_CLIP_PLANE0);
    vertices(GL_QUADS);
    show("without the first");
    glDisable(GL_CLIP_PLANE1);
    glDisable(GL_CLIP_PLANE5);

    glPushMatrix();
    glTranslatef(.5f, 0, 0);
    plane(0, 1, 0, 0, 0);
    glPopMatrix();
    glEnable(GL_CLIP_PLANE0);
    vertices(GL_QUADS);
    show("under a matrix");
    glDisable(GL_CLIP_PLANE0);

    planes("points", GL_POINTS);
    glLineWidth(3);
    planes("wide lines", GL_LINES);
    glLineWidth(1);
    glUseProgram(names[1]);
    planes("points, clip vertex", GL_POINTS);
    glLineWidth(3);
    planes("wide lines, clip vertex", GL_LINES);
    glLineWidth(1);
    glUseProgram(0);

    static const char *const programs[][2] = {
        {"arb", "!!ARBvp1.0\nPARAM half = {.5, 1, 1, 1};\nPARAM move = {.25, 0, 0, 0};\nTEMP p;\nADD p, vertex.position, move;\nMUL result.position, p, half;\nMOV result.color, 1;\nEND\n"},
        {"arb invariant", "!!ARBvp1.0\nOPTION ARB_position_invariant;\nMOV result.color, 1;\nEND\n"},
    };
    glColor4f(1, 1, 1, 1);
    for (int k = 0; k < 2; ++k) {
        glBindProgramARB(GL_VERTEX_PROGRAM_ARB, 10 + k);
        glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(programs[k][1]), programs[k][1]);
        glEnable(GL_VERTEX_PROGRAM_ARB);
        planes(programs[k][0], GL_QUADS);
    }
    glDisable(GL_VERTEX_PROGRAM_ARB);
    offscreen_close();
    return 0;
}
