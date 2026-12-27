#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static const char branch_program[] =
    "!!ARBvp1.0\n"
    "OPTION NV_vertex_program3;\n"
    "PARAM c = {0, 0.1, 1, 0.5};\n"
    "TEMP r, n, RC;\n"
    "BB0:\n"
    "MOV result.position, vertex.attrib[0];\n"
    "MOV r, c.xxxz;\n"
    "MOVC RC.x, program.env[0].x;\n"
    "BRA BB2 (EQ.x);\n"
    "BB1:\n"
    "MOV r.x, 0.8;\n"
    "BRA BB3;\n"
    "BB2:\n"
    "MOV r.y, 0.4;\n"
    "BB3:\n"
    "MOV n.x, program.env[0].y;\n"
    "BB4:\n"
    "ADD r.z, r.z, c.y;\n"
    "ADDC n.x, n.x, -c.z;\n"
    "BRA BB4 (GT.x);\n"
    "MOV result.color, r;\n"
    "END\n";

static const char call_program[] =
    "!!ARBvp1.0\n"
    "OPTION NV_vertex_program3;\n"
    "PARAM c = {0.2, 0.3, 1, 0};\n"
    "TEMP r;\n"
    "MOV result.position, vertex.attrib[0];\n"
    "MOV r, c.wwwz;\n"
    "CAL more;\n"
    "CAL more;\n"
    "MOV result.color, r;\n"
    "BRA done;\n"
    "more:\n"
    "ADD r.x, r.x, c.x;\n"
    "CAL deeper;\n"
    "RET;\n"
    "deeper:\n"
    "ADD r.y, r.y, c.y;\n"
    "RET;\n"
    "done:\n"
    "MOV r, c;\n"
    "END\n";

static const char color_program[] =
    "!!ARBfp1.0\n"
    "MOV result.color, fragment.color;\n"
    "END\n";

static const char mask_program[] =
    "!!ARBfp1.0\n"
    "OPTION NV_fragment_program2;\n"
    "PARAM c = {1, 0, -1, 0.6};\n"
    "TEMP r, RC;\n"
    "MOVR r, {0.2, 0.2, 0.2, 1};\n"
    "MOVRC RC, c;\n"
    "MOVR r.xyz(GT), c.w;\n"
    "MOVR r.y(EQ.y), 0.4;\n"
    "MOVR r.z(NE.y), 1;\n"
    "MOVRC RC.x(LT.x), c.z;\n"
    "MOVR r.w(GT.x), 0.8;\n"
    "MOVR result.color, r;\n"
    "END\n";

static void load(GLenum target, GLuint name, const char *source)
{
    glBindProgramARB(target, name);
    glProgramStringARB(target, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(source), source);
    GLint position = 0;
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &position);
    printf("program %u error position %d\n", name, position);
}

static void draw(const char *label)
{
    unsigned char p[4] = {0, 0, 0, 0};
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glReadPixels(3, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s %02x%02x%02x%02x\n", label, p[0], p[1], p[2], p[3]);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format;
    GLint screens;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj ctx;
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);
    const char *extensions = (const char *)glGetString(GL_EXTENSIONS);
    printf("branches %d masks %d\n", strstr(extensions, "GL_NV_vertex_program3") != NULL,
           strstr(extensions, "GL_NV_fragment_program2") != NULL);
    GLuint fbo, color, programs[4];
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 8, 8);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glViewport(0, 0, 8, 8);
    static const float corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glEnableVertexAttribArrayARB(0);
    glVertexAttribPointerARB(0, 2, GL_FLOAT, GL_FALSE, 0, corners);
    glGenProgramsARB(4, programs);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    load(GL_FRAGMENT_PROGRAM_ARB, programs[0], color_program);
    load(GL_VERTEX_PROGRAM_ARB, programs[1], branch_program);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 0, 0, 1, 0, 0);
    draw("branch taken, one pass");
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 0, 1, 4, 0, 0);
    draw("branch not taken, four passes");
    load(GL_VERTEX_PROGRAM_ARB, programs[2], call_program);
    draw("calls");
    load(GL_FRAGMENT_PROGRAM_ARB, programs[3], mask_program);
    draw("conditional masks");
    printf("error %x\n", glGetError());
    return 0;
}
