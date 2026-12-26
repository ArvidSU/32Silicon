// sdk: 10.6
// Points through vertex programs and shaders, with the size from glPointSize or from the program.
#include "gl_offscreen.h"

static void points(const char *label)
{
    static unsigned char p[32 * 32 * 4];
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_POINTS);
    for (int k = 0; k < 4; ++k) {
        glVertexAttrib4f(3, k / 3.0f, 1, 0, 1);
        glVertex2f(-0.72f + k * 0.5f, -0.72f + k * 0.5f);
    }
    glEnd();
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, p);
    int lit = 0, reds = 0;
    for (int k = 0; k < 32 * 32; ++k) lit += p[4 * k + 1] != 0, reds += p[4 * k];
    printf("%s: %d lit, red %d error %x\n", label, lit, reds, glGetError());
}

static GLuint program(const char *text)
{
    GLuint s = glCreateShader(GL_VERTEX_SHADER), p = glCreateProgram();
    glShaderSource(s, 1, &text, NULL);
    glCompileShader(s);
    glAttachShader(p, s);
    glBindAttribLocation(p, 3, "tint");
    glLinkProgram(p);
    return p;
}

int main(void)
{
    static const char plain[] = "!!ARBvp1.0\nMOV result.position, vertex.attrib[0];\nMOV result.color, vertex.attrib[3];\nEND\n";
    GLuint arb;
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    glGenProgramsARB(1, &arb);
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, arb);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, sizeof(plain) - 1, plain);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    points("program, one");
    glPointSize(4);
    points("program, four");
    glPointSize(2);
    points("program, two");
    glDisable(GL_VERTEX_PROGRAM_ARB);

    GLuint unsized = program("attribute vec4 tint; void main() { gl_Position = gl_Vertex; gl_FrontColor = tint; }");
    GLuint sized = program("attribute vec4 tint; void main() { gl_Position = gl_Vertex; gl_FrontColor = tint; gl_PointSize = 6.0; }");
    glUseProgram(unsized);
    points("shader, two");
    glUseProgram(sized);
    points("shader with a size that is off");
    glEnable(GL_VERTEX_PROGRAM_POINT_SIZE);
    points("shader with a size");
    glBegin(GL_TRIANGLES);
    glVertex2f(-1, -1);
    glVertex2f(1, -1);
    glVertex2f(-1, 1);
    glEnd();
    glDisable(GL_VERTEX_PROGRAM_POINT_SIZE);
    points("off again");

    static const GLfloat at[4] = {-0.5, -0.5, 0.5, 0.5};
    unsigned char middle[4];
    glClear(GL_COLOR_BUFFER_BIT);
    glVertexPointer(2, GL_FLOAT, 0, at);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexAttrib4f(3, 1, 1, 1, 1);
    glPointSize(8);
    glDrawArrays(GL_POINTS, 0, 2);
    glReadPixels(27, 27, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, middle);
    printf("arrays: %d", middle[0]);
    glReadPixels(29, 29, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, middle);
    printf(" %d error %x\n", middle[0], glGetError());
    glPointSize(0);
    printf("size zero error %x\n", glGetError());
    offscreen_close();
    return 0;
}
