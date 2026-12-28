// Names of display lists after others went away, more pairs of programs than fit at first, uniforms by name, and buffers replaced while in use.
#include "gl_offscreen.h"

static int color_at(int x, int y)
{
    GLubyte p[4];
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return p[0] << 16 | p[1] << 8 | p[2];
}

static void names(void)
{
    GLuint a = glGenLists(3), b = glGenLists(1), c = glGenLists(4);
    printf("lists %d %d %d", a > 0, b == a + 3, c == a + 4);
    glDeleteLists(a + 1, 1);
    GLuint d = glGenLists(1), e = glGenLists(2), f = glGenLists(1);
    printf(", apart %d %d %d", d != a && d != a + 2 && d != b, e != d && e + 1 != d, f != d && f != e && f != e + 1);
    printf(", known %d %d %d %d", glIsList(a), glIsList(d), glIsList(e + 1), glIsList(f));
    GLuint own = 5000;
    glNewList(own, GL_COMPILE);
    glEndList();
    int clash = 0;
    for (int k = 0; k < 6000; ++k) clash += glGenLists(1) == own;
    GLuint block = glGenLists(100);
    int taken = 0;
    for (GLuint k = 0; k < 100; ++k) taken += block + k == own || !glIsList(block + k);
    printf(", clashes %d %d", clash, taken);
    glDeleteLists(1, 20000);
    printf(", left %d %d", glIsList(own), glIsList(block));
    printf(", none %u", glGenLists(0));
    printf(", error %x", glGetError());
    glNewList(0xfffffff0u, GL_COMPILE);
    glEndList();
    GLuint g = glGenLists(64);
    printf(", past the end %d %x\n", g > 0 && glIsList(g) && glIsList(g + 63), glGetError());
    glDeleteLists(g, 64);
    glDeleteLists(0xfffffff0u, 1);
}

static void pairs(void)
{
    enum { SIDE = 12 };
    GLuint programs[2][SIDE];
    for (int s = 0; s < 2; ++s) glGenProgramsARB(SIDE, programs[s]);
    for (int k = 0; k < SIDE; ++k) {
        char text[256];
        sprintf(text, "!!ARBvp1.0\nPARAM p = program.local[0];\nMOV result.position, vertex.position;\nMAD result.color, p, {1, 1, 1, 1}, {%g, 0, 0, 0};\nEND", k * 20 / 255.0);
        glBindProgramARB(GL_VERTEX_PROGRAM_ARB, programs[0][k]);
        glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
        glProgramLocalParameter4fARB(GL_VERTEX_PROGRAM_ARB, 0, 0, 0, (GLfloat)(k * 10 / 255.0), 1);
        sprintf(text, "!!ARBfp1.0\nADD result.color, fragment.color, {0, %g, 0, 0};\nEND", k * 20 / 255.0);
        glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[1][k]);
        glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
    }
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    int wrong = 0;
    for (int pass = 0; pass < 3; ++pass) {
        for (int k = 0; k < SIDE * SIDE; ++k) {
            int v = k % SIDE, f = k / SIDE;
            glBindProgramARB(GL_VERTEX_PROGRAM_ARB, programs[0][v]);
            glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[1][f]);
            glRectf(-1, -1, 1, 1);
            int is = color_at(4, 4), want = (v * 20) << 16 | (pass == 2 && f == 3 ? 255 : f * 20) << 8 | v * 10;
            for (int c = 0; c < 24; c += 8) wrong += abs((is >> c & 255) - (want >> c & 255)) > 1;
        }
        if (pass == 1) {
            const char *text = "!!ARBfp1.0\nADD result.color, fragment.color, {0, 1, 0, 0};\nEND";
            glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[1][3]);
            glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
            glDeleteProgramsARB(1, &programs[1][5]);
            glGenProgramsARB(1, &programs[1][5]);
            glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, programs[1][5]);
            text = "!!ARBfp1.0\nADD result.color, fragment.color, {0, 0.392157, 0, 0};\nEND";
            glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
        }
    }
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
    for (int s = 0; s < 2; ++s) glDeleteProgramsARB(SIDE, programs[s]);
    glRectf(-1, -1, 1, 1);
    printf("pairs of programs: %d wrong, without them %06x, error %x\n", wrong, color_at(4, 4), glGetError());
}

static void uniforms(void)
{
    const char *v = "uniform vec4 place, list[7];\nvoid main() { gl_Position = gl_Vertex + place + list[3] + list[6]; }",
               *f = "uniform vec4 color[3];\nuniform struct { vec4 a; float b[4]; } both;\nuniform sampler2D picture;\n"
                    "void main() { gl_FragColor = color[0] + color[2] + both.a * both.b[2] + texture2D(picture, vec2(0.5)); }";
    GLuint p = glCreateProgram(), s[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    glShaderSource(s[0], 1, &v, NULL);
    glShaderSource(s[1], 1, &f, NULL);
    for (int k = 0; k < 2; ++k) {
        glCompileShader(s[k]);
        glAttachShader(p, s[k]);
    }
    glLinkProgram(p);
    glUseProgram(p);
    GLint list = glGetUniformLocation(p, "list"), color = glGetUniformLocation(p, "color"), b = glGetUniformLocation(p, "both.b");
    printf("uniforms: %d %d %d", glGetUniformLocation(p, "list[0]") == list, glGetUniformLocation(p, "list[6]") == list + 6, glGetUniformLocation(p, "color[2]") == color + 2);
    printf(" %d %d", b >= 0, glGetUniformLocation(p, "both.b[2]") == b + 2);
    printf(" %d %d %d %d", glGetUniformLocation(p, "list[7]"), glGetUniformLocation(p, "lis"), glGetUniformLocation(p, "listing"), glGetUniformLocation(p, "both"));
    glUniform4f(glGetUniformLocation(p, "color[2]"), 1, 0, 0, 1);
    glUniform4f(glGetUniformLocation(p, "both.a"), 0, 1, 0, 0);
    glUniform1f(glGetUniformLocation(p, "both.b[2]"), 1);
    GLubyte blue[4] = {0, 0, 255, 0};
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, blue);
    glRectf(-1, -1, 1, 1);
    printf(", drawn %06x, error %x\n", color_at(4, 4), glGetError());
    glUseProgram(0);
    glDeleteProgram(p);
}

static void replaced(void)
{
    GLuint buffer;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glEnableClientState(GL_VERTEX_ARRAY);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glColor3ub(1, 0, 0);
    static GLfloat corners[3000][2];
    for (int k = 0; k < 255; ++k) {
        int first = k * 11 % 2990;
        memset(corners, 0, sizeof(corners));
        const GLfloat quad[8] = {-1, -1, 1, -1, 1, 1, -1, 1};
        memcpy(corners[first], quad, sizeof(quad));
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(corners) - k % 5 * 4096, NULL, GL_STREAM_DRAW);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(corners), corners, GL_STREAM_DRAW);
        glVertexPointer(2, GL_FLOAT, 0, 0);
        glDrawArrays(GL_QUADS, first, 4);
        if (k % 60 == 59) glFlush();
    }
    printf("replaced buffers: %06x, error %x\n", color_at(4, 4), glGetError());
    glDisable(GL_BLEND);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static void matrices(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    GLfloat square[8] = {-0.25f, -0.25f, 0.25f, -0.25f, 0.25f, 0.25f, -0.25f, 0.25f};
    glVertexPointer(2, GL_FLOAT, 0, square);
    glColor3f(1, 1, 1);
    for (int k = 0; k < 4; ++k) {
        glPushMatrix();
        glTranslatef(k * 0.5f - 0.75f, 0, 0);
        glDrawArrays(GL_QUADS, 0, 4);
        glPopMatrix();
        if (k == 1) glTranslatef(0, 0.5f, 0);
    }
    printf("moved:");
    for (int y = 1; y < 8; y += 2)
        for (int x = 0; x < 4; ++x) printf("%s%d", x ? "" : " ", color_at(x * 2 + 1, y) != 0);
    glLoadIdentity();
    printf(", error %x\n", glGetError());
}

int main(void)
{
    if (!offscreen_open(8, 8, 0, 0)) return 1;
    names();
    pairs();
    uniforms();
    replaced();
    matrices();
    offscreen_close();
    return 0;
}
