// sdk: 10.6
// The matrices that ARB programs can have for themselves, and the other model view matrices in programs.
#include "gl_offscreen.h"

static void run(const char *label, const char *matrix)
{
    static unsigned char p[32 * 32 * 4];
    char text[600];
    GLint at;
    snprintf(text, sizeof(text), "!!ARBvp1.0\nPARAM m[4] = { state.matrix.%s };\nDP4 result.position.x, m[0], vertex.position;\n"
             "DP4 result.position.y, m[1], vertex.position;\nMOV result.position.zw, vertex.position;\nMOV result.color, {1, 1, 1, 1};\nEND\n", matrix);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &at);
    printf("%s: %s error %x", label, at < 0 ? "loaded" : "refused", glGetError());
    if (at < 0) {
        glClear(GL_COLOR_BUFFER_BIT);
        glBegin(GL_POINTS);
        glVertex2f(0.28, 0.03);
        glEnd();
        glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, p);
        for (int k = 0; k < 1024; ++k)
            if (p[4 * k]) printf(" (%d,%d)", k % 32, k / 32);
    }
    printf(" error %x\n", glGetError());
}

int main(void)
{
    GLint most, mode, depth;
    GLfloat m[16];
    GLuint program;
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    glGetIntegerv(GL_MAX_PROGRAM_MATRICES_ARB, &most);
    printf("matrices %d error %x\n", most, glGetError());
    glMatrixMode(GL_MATRIX0_ARB + 8);
    printf("ninth error %x\n", glGetError());
    glMatrixMode(GL_MATRIX3_ARB);
    glLoadIdentity();
    glTranslatef(0.5, 0, 0);
    glPushMatrix();
    glScalef(2, 2, 2);
    glGetIntegerv(GL_MATRIX_MODE, &mode);
    glGetIntegerv(GL_CURRENT_MATRIX_STACK_DEPTH_ARB, &depth);
    glGetFloatv(GL_CURRENT_MATRIX_ARB, m);
    printf("mode %x depth %d matrix %g %g", mode, depth, m[0], m[12]);
    glGetFloatv(GL_TRANSPOSE_CURRENT_MATRIX_ARB, m);
    printf(" %g %g error %x\n", m[0], m[3], glGetError());
    glPushMatrix();
    printf("third error %x\n", glGetError());
    glPopMatrix();
    glPopMatrix();
    printf("too many error %x\n", glGetError());
    glMatrixMode(GL_MATRIX5_ARB);
    glLoadIdentity();
    glScalef(0.5, 2, 1);
    glRotatef(90, 0, 0, 1);
    glMatrixMode(GL_MODELVIEW1_ARB);
    glLoadIdentity();
    glTranslatef(0, 0.5, 0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0, -0.5, 0);
    glGenProgramsARB(1, &program);
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, program);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    run("third", "program[3]");
    run("fifth", "program[5]");
    run("transposed", "program[5].transpose");
    run("inverse", "program[5].inverse");
    run("inverse transposed", "program[5].invtrans");
    run("untouched", "program[7]");
    run("modelview", "modelview");
    run("modelview 0", "modelview[0]");
    run("modelview 1", "modelview[1]");
    run("inverse modelview 1", "modelview[1].inverse");
    run("ninth", "program[8]");
    run("palette", "palette[0]");
    offscreen_close();
    return 0;
}
