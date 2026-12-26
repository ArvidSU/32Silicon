// sdk: 10.6
// Logic ops, smooth points, point sprites from below and colours for back faces.
#include "gl_offscreen.h"

enum { SIZE = 32 };

static void pixel(int x, int y, const char *end)
{
    GLubyte p[4];
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf(" %02x%02x%02x%02x%s", p[0], p[1], p[2], p[3], end);
}

static void failed(void)
{
    GLenum error = glGetError();
    if (error) printf("error %x\n", error);
}

static void ops(void)
{
    static const char *const names[16] = {"CLEAR", "AND", "AND_REVERSE", "COPY", "AND_INVERTED", "NOOP", "XOR", "OR",
                                          "NOR", "EQUIV", "INVERT", "OR_REVERSE", "COPY_INVERTED", "OR_INVERTED", "NAND", "SET"};
    for (int k = 0; k < 16; ++k) {
        glDisable(GL_COLOR_LOGIC_OP);
        glColor4ub(0x33, 0x55, 0xf0, 0xff);
        glRectf(-1, -1, 1, 1);
        glEnable(GL_COLOR_LOGIC_OP);
        glLogicOp(GL_CLEAR + k);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glColor4ub(0x0f, 0xff, 0x3c, 0xaa);
        glRectf(-1, -1, 0, 1);
        glDisable(GL_BLEND);
        printf("GL_%s", names[k]);
        pixel(4, 16, "");
        pixel(28, 16, "\n");
    }
    glLogicOp(GL_XOR);
    glColor3f(1, 1, 1);
    glLineWidth(1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_LINE_LOOP);
    glVertex2f(-.5f, -.5f), glVertex2f(.5f, -.5f), glVertex2f(.5f, .5f), glVertex2f(-.5f, .5f);
    glEnd();
    printf("a rubber band");
    pixel(16, 8, "");
    pixel(16, 16, "");
    glBegin(GL_LINE_LOOP);
    glVertex2f(-.5f, -.5f), glVertex2f(.5f, -.5f), glVertex2f(.5f, .5f), glVertex2f(-.5f, .5f);
    glEnd();
    int left = 0;
    GLubyte all[SIZE * SIZE * 4];
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, all);
    for (int k = 0; k < SIZE * SIZE; ++k) left += all[4 * k] != 0;
    printf(" and gone again %d\n", left);
    glColorMask(1, 0, 1, 1);
    glLogicOp(GL_INVERT);
    glRectf(-1, -1, 1, 1);
    glColorMask(1, 1, 1, 1);
    printf("under a mask");
    pixel(16, 16, "\n");
    glLogicOp(GL_XOR);
    GLfloat raster[4 * 4];
    for (int k = 0; k < 16; ++k) raster[k] = 1;
    glRasterPos2f(-1, -1);
    glDrawPixels(2, 2, GL_RGBA, GL_FLOAT, raster);
    printf("glDrawPixels");
    pixel(1, 1, "");
    pixel(3, 3, "\n");
    glPushAttrib(GL_COLOR_BUFFER_BIT);
    glDisable(GL_COLOR_LOGIC_OP);
    glPopAttrib();
    glColor3f(1, 1, 1);
    glRectf(-1, -1, 1, 1);
    printf("after glPopAttrib");
    pixel(16, 16, "\n");
    glDisable(GL_COLOR_LOGIC_OP);
    glLogicOp(GL_COPY);
    glRectf(-1, -1, 1, 1);
    printf("off");
    pixel(16, 16, "\n");
    glLogicOp(5);
    printf("glLogicOp(5) %x\n", glGetError());
}

static int texture(void)
{
    static const GLubyte image[16] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    return t;
}

static GLuint program(const char *vertex, const char *fragment)
{
    GLuint p = glCreateProgram(), v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vertex, NULL);
    if (fragment) glShaderSource(f, 1, &fragment, NULL);
    glCompileShader(v);
    if (fragment) glCompileShader(f);
    glAttachShader(p, v);
    if (fragment) glAttachShader(p, f);
    glLinkProgram(p);
    GLint linked;
    glGetProgramiv(p, GL_LINK_STATUS, &linked);
    if (!linked) printf("a program does not link\n");
    return p;
}

static void point(void)
{
    glBegin(GL_POINTS);
    glVertex2f(0, 0);
    glEnd();
}

static void points(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glPointSize(16);
    glColor4f(1, 1, 1, 1);
    glEnable(GL_POINT_SMOOTH);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    point();
    printf("smooth:");
    GLubyte row[SIZE * 4];
    for (int y = 16; y < 26; ++y) {
        glReadPixels(0, y, SIZE, 1, GL_RGBA, GL_UNSIGNED_BYTE, row);
        int wide = 0;
        for (int x = 0; x < SIZE; ++x) wide += row[4 * x] > 127;
        printf(" %d", wide);
    }
    printf("\n");
    glDisable(GL_BLEND);
    glDisable(GL_POINT_SMOOTH);
    glClear(GL_COLOR_BUFFER_BIT);
    point();
    printf("square: corner");
    pixel(9, 9, "\n");
    glEnable(GL_POINT_SPRITE);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_POINT_SPRITE, GL_COORD_REPLACE, 1);
    texture();
    for (int k = 0; k < 2; ++k) {
        glPointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, k ? GL_LOWER_LEFT : GL_UPPER_LEFT);
        point();
        printf("a sprite from %s", k ? "below" : "above");
        pixel(12, 12, "");
        pixel(20, 12, "");
        pixel(12, 20, "");
        pixel(20, 20, "\n");
    }
    glPointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, GL_UPPER_LEFT);
    glUseProgram(program("void main() { gl_Position = gl_Vertex; }", "#version 120\nvoid main() { gl_FragColor = vec4(gl_PointCoord, 0.0, 1.0); }"));
    for (int k = 0; k < 2; ++k) {
        glPointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, k ? GL_LOWER_LEFT : GL_UPPER_LEFT);
        point();
        GLubyte p[4];
        glReadPixels(12, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        printf("gl_PointCoord from %s: low left %d %d\n", k ? "below" : "above", p[0] > 127, p[1] > 127);
    }
    glUseProgram(program("void main() { gl_Position = gl_Vertex; gl_TexCoord[0] = vec4(0.0); }", "void main() { gl_FragColor = vec4(gl_TexCoord[0].st, 0.0, 1.0); }"));
    for (int k = 0; k < 2; ++k) {
        glPointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, k ? GL_LOWER_LEFT : GL_UPPER_LEFT);
        point();
        GLubyte p[4];
        glReadPixels(12, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        printf("gl_TexCoord[0] from %s: low left %d %d", k ? "below" : "above", p[0] > 127, p[1] > 127);
        glReadPixels(20, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        printf(" low right %d %d\n", p[0] > 127, p[1] > 127);
    }
    glPointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, GL_UPPER_LEFT);
    glUseProgram(0);
    static const char text[] = "!!ARBfp1.0\nMOV result.color, fragment.texcoord[0];\nEND\n";
    glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, 1);
    glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, strlen(text), text);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    glClear(GL_COLOR_BUFFER_BIT);
    point();
    printf("ARB fragment program");
    pixel(12, 12, "");
    pixel(16, 16, "");
    GLubyte q[4];
    glReadPixels(20, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, q);
    printf(": low right %d %d %d %d\n", q[0] > 127, q[1] > 127, q[2], q[3]);
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_POINT_SPRITE);
}

static void quads(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_QUADS);
    glVertex2f(-1, -1), glVertex2f(0, -1), glVertex2f(0, 1), glVertex2f(-1, 1);
    glVertex2f(0, -1), glVertex2f(0, 1), glVertex2f(1, 1), glVertex2f(1, -1);
    glEnd();
}

static void sides(void)
{
    const char *vertex = "void main() { gl_Position = gl_Vertex; gl_FrontColor = vec4(1.0, 0.0, 0.0, 1.0); gl_BackColor = vec4(0.0, 1.0, 0.0, 1.0);"
                         " gl_FrontSecondaryColor = vec4(0.0); gl_BackSecondaryColor = vec4(0.0, 0.0, 1.0, 0.0); }";
    GLuint one = program(vertex, "void main() { gl_FragColor = gl_Color; }"), two = program(vertex, "void main() { gl_FragColor = gl_Color + gl_SecondaryColor; }");
    for (int k = 0; k < 4; ++k) {
        glUseProgram(k & 1 ? two : one);
        if (k & 2) glEnable(GL_VERTEX_PROGRAM_TWO_SIDE);
        quads();
        printf("two sides %s, %d colours: front", k & 2 ? "on" : "off", (k & 1) + 1);
        pixel(8, 16, " back");
        pixel(24, 16, "\n");
    }
    glFrontFace(GL_CW);
    quads();
    printf("the other way round: back");
    pixel(8, 16, " front");
    pixel(24, 16, "\n");
    glFrontFace(GL_CCW);
    glUseProgram(program(vertex, NULL));
    quads();
    printf("no fragment shader: front");
    pixel(8, 16, " back");
    pixel(24, 16, "\n");
    glUseProgram(0);
    static const char text[] = "!!ARBvp1.0\nMOV result.position, vertex.position;\nMOV result.color, {1, 1, 0, 1};\nMOV result.color.back, {0, 1, 1, 1};\nEND\n";
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, 2);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, strlen(text), text);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    quads();
    printf("ARB vertex program: front");
    pixel(8, 16, " back");
    pixel(24, 16, "\n");
    glDisable(GL_VERTEX_PROGRAM_TWO_SIDE);
    quads();
    printf("and off: front");
    pixel(8, 16, " back");
    pixel(24, 16, "\n");
    glDisable(GL_VERTEX_PROGRAM_ARB);
}

int main(void)
{
    if (!offscreen_open(SIZE, SIZE, 0, 0)) return 1;
    glDisable(GL_DITHER);
    ops();
    failed();
    points();
    failed();
    sides();
    failed();
    offscreen_close();
    return 0;
}
