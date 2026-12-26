// sdk: 10.6
// GL_APPLE_vertex_program_evaluators: maps of generic attributes, which programs see in place of the usual ones.
// After a map is off Apple's keeps its last value where OpenGL has the current one; that is not compared.
#include "gl_offscreen.h"

static unsigned char pixels[16 * 16 * 4];
static int colors = 1;

static void show(const char *label)
{
    glReadPixels(0, 0, 16, 16, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    printf("%s:", label);
    for (int k = 0; k < 256; ++k)
        if (!(pixels[4 * k] | pixels[4 * k + 1] | pixels[4 * k + 2])) continue;
        else if (!colors) printf(" (%d,%d)", k % 16, k / 16);
        else printf(" (%d,%d %d %d %d)", k % 16, k / 16, pixels[4 * k], pixels[4 * k + 1], pixels[4 * k + 2]);
    printf(" error %x\n", glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
}

static void curve(const char *label)
{
    glBegin(GL_POINTS);
    for (int k = 0; k < 5; ++k) glEvalCoord1f(k / 4.0f);
    glEnd();
    show(label);
}

static void describe(GLuint index)
{
    GLint size[2], order[3];
    GLfloat domain[6], first[4] = {-9, -9, -9, -9}, all[64];
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_MAP1_SIZE_APPLE, &size[0]);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_MAP2_SIZE_APPLE, &size[1]);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_MAP1_ORDER_APPLE, &order[0]);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_MAP2_ORDER_APPLE, &order[1]);
    glGetVertexAttribfv(index, GL_VERTEX_ATTRIB_MAP1_DOMAIN_APPLE, &domain[0]);
    glGetVertexAttribfv(index, GL_VERTEX_ATTRIB_MAP2_DOMAIN_APPLE, &domain[2]);
    glGetVertexAttribfv(index, GL_VERTEX_ATTRIB_MAP1_COEFF_APPLE, all);
    memcpy(first, all, sizeof(GLfloat) * 3);
    printf("attribute %u: size %d %d order %d %d %d domain %g %g, %g %g %g %g first %g %g %g on %d %d error %x\n", index, size[0], size[1], order[0],
           order[1], order[2], domain[0], domain[1], domain[2], domain[3], domain[4], domain[5], first[0], first[1], first[2],
           glIsVertexAttribEnabledAPPLE(index, GL_VERTEX_ATTRIB_MAP1_APPLE), glIsVertexAttribEnabledAPPLE(index, GL_VERTEX_ATTRIB_MAP2_APPLE), glGetError());
}

int main(void)
{
    static const char text[] = "!!ARBvp1.0\nMOV result.position, vertex.attrib[0];\nMOV result.color, vertex.attrib[3];\nEND\n";
    static const GLfloat line[8] = {-0.9, -0.9, 0, 1, 0.9, 0.9, 0, 1}, tints[6] = {1, 0, 0.2, 0, 1, 0.2};
    static const GLdouble corners[16] = {-0.9, -0.9, 0, 1, -0.9, 0.9, 0, 1, 0.9, -0.9, 0, 1, 0.9, 0.9, 0, 1};
    GLuint arb;
    GLfloat current[4];
    printf("context %d\n", offscreen_open(16, 16, 0, 0));
    glGenProgramsARB(1, &arb);
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, arb);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, sizeof(text) - 1, text);
    describe(0);
    describe(15);
    glMapVertexAttrib1fAPPLE(0, 4, 0, 1, 4, 2, line);
    glMapVertexAttrib1fAPPLE(3, 3, 0, 1, 3, 2, tints);
    glEnableVertexAttribAPPLE(0, GL_VERTEX_ATTRIB_MAP1_APPLE);
    glEnableVertexAttribAPPLE(3, GL_VERTEX_ATTRIB_MAP1_APPLE);
    describe(0);
    describe(3);
    glVertexAttrib4f(3, 1, 1, 1, 1);
    curve("no program");
    glEnable(GL_VERTEX_PROGRAM_ARB);
    curve("program");
    glGetVertexAttribfv(3, GL_CURRENT_VERTEX_ATTRIB, current);
    printf("current %g %g %g %g\n", current[0], current[1], current[2], current[3]);
    glMap1f(GL_MAP1_VERTEX_3, 0, 1, 4, 2, line);
    glEnable(GL_MAP1_VERTEX_3);
    curve("both maps");
    glMapGrid1f(4, 0, 1);
    glEvalMesh1(GL_POINT, 1, 3);
    show("mesh");
    glDisableVertexAttribAPPLE(0, GL_VERTEX_ATTRIB_MAP1_APPLE);
    glDisableVertexAttribAPPLE(3, GL_VERTEX_ATTRIB_MAP1_APPLE);
    colors = 0;
    curve("usual map alone");
    colors = 1;
    glDisable(GL_MAP1_VERTEX_3);
    curve("no map");
    glMapVertexAttrib2dAPPLE(0, 4, 0, 2, 8, 2, 0, 1, 4, 2, corners);
    glEnableVertexAttribAPPLE(0, GL_VERTEX_ATTRIB_MAP2_APPLE);
    describe(0);
    glBegin(GL_POINTS);
    glEvalCoord2f(0.5, 0.5);
    glEvalCoord2f(2, 1);
    glEvalCoord2f(1, 0.4);
    glEnd();
    show("surface");
    glMapGrid2f(2, 0, 2, 2, 0, 1);
    glEvalMesh2(GL_FILL, 0, 2, 0, 2);
    glReadPixels(0, 0, 16, 16, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    int filled = 0;
    for (int k = 0; k < 256; ++k) filled += pixels[4 * k] != 0;
    printf("filled %d error %x\n", filled, glGetError());
    glDisable(GL_VERTEX_PROGRAM_ARB);
    glClear(GL_COLOR_BUFFER_BIT);

    static const char *source = "attribute vec4 tint; void main() { gl_Position = gl_Vertex; gl_FrontColor = tint; }";
    GLuint shader = glCreateShader(GL_VERTEX_SHADER), program = glCreateProgram();
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    glAttachShader(program, shader);
    glBindAttribLocation(program, 3, "tint");
    glLinkProgram(program);
    glUseProgram(program);
    glEnableVertexAttribAPPLE(0, GL_VERTEX_ATTRIB_MAP1_APPLE);
    glEnableVertexAttribAPPLE(3, GL_VERTEX_ATTRIB_MAP1_APPLE);
    curve("shader");
    glUseProgram(0);

    static const struct {
        GLuint index, size;
        GLfloat to;
        GLint stride, order;
    } wrong[] = {{16, 4, 1, 4, 2}, {1, 5, 1, 5, 2}, {1, 0, 1, 4, 2}, {1, 4, 1, 3, 2}, {1, 4, 0, 4, 2}, {1, 4, 1, 4, 0}, {1, 4, 1, 4, 99}};
    for (int k = 0; k < 7; ++k) {
        glMapVertexAttrib1fAPPLE(wrong[k].index, wrong[k].size, 0, wrong[k].to, wrong[k].stride, wrong[k].order, line);
        printf("wrong %d: error %x\n", k, glGetError());
    }
    glEnableVertexAttribAPPLE(16, GL_VERTEX_ATTRIB_MAP1_APPLE);
    printf("wrong attribute: error %x\n", glGetError());
    glEnableVertexAttribAPPLE(1, 0x99);
    printf("wrong map: error %x\n", glGetError());
    glPushAttrib(GL_EVAL_BIT);
    glDisableVertexAttribAPPLE(0, GL_VERTEX_ATTRIB_MAP1_APPLE);
    glPopAttrib();
    printf("popped %d", glIsVertexAttribEnabledAPPLE(0, GL_VERTEX_ATTRIB_MAP1_APPLE));
    glPushAttrib(GL_ENABLE_BIT);
    glDisableVertexAttribAPPLE(0, GL_VERTEX_ATTRIB_MAP1_APPLE);
    glPopAttrib();
    printf(" %d error %x\n", glIsVertexAttribEnabledAPPLE(0, GL_VERTEX_ATTRIB_MAP1_APPLE), glGetError());
    offscreen_close();
    return 0;
}
