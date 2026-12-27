#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static const char program[] =
    "!!ARBvp1.0\n"
    "PARAM t[16] = { program.local[2..6], { 0.9, 0.8, 0.7, 0.6 }, program.local[8..9], program.env[1..3],\n"
    "                program.local[20], { 0.1, 0.2, 0.3, 0.4 }, { 0.5, 0.6, 0.7, 0.8 }, program.local[21..22] };\n"
    "PARAM one[1] = { program.local[30] };\n"
    "ADDRESS A0;\n"
    "MOV result.position, vertex.position;\n"
    "ARL A0.x, vertex.attrib[1].x;\n"
    "MOV result.color, t[A0.x + 3];\n"
    "MOV result.color.w, one[A0.x + 0].w;\n"
    "END\n";

int main(void)
{
    CGLPixelFormatAttribute attributes[] = { kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0 };
    CGLPixelFormatObj format;
    GLint count;
    CGLContextObj context;
    CGLChoosePixelFormat(attributes, &format, &count);
    CGLCreateContext(format, NULL, &context);
    CGLSetCurrentContext(context);

    GLuint fbo, rb;
    glGenFramebuffersEXT(1, &fbo);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glGenRenderbuffersEXT(1, &rb);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, rb);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 16, 1);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, rb);
    glViewport(0, 0, 16, 1);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);

    GLuint name;
    glGenProgramsARB(1, &name);
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB, name);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(program), program);
    GLint position;
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &position);
    printf("loaded, error position %d\n", (int)position);
    for (int k = 0; k < 32; ++k) {
        glProgramLocalParameter4fARB(GL_VERTEX_PROGRAM_ARB, k, k * 8 / 255.f, k * 4 / 255.f, 200 / 255.f, 1);
        glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, k, k * 8 / 255.f, k * 4 / 255.f, 100 / 255.f, 1);
    }
    glEnable(GL_VERTEX_PROGRAM_ARB);

    for (int k = 0; k < 16; ++k) {
        float x = -1 + k / 8.f;
        glBegin(GL_QUADS);
        glVertexAttrib4fARB(1, k - 3, 0, 0, 0);
        glVertex2f(x, -1);
        glVertex2f(x + 1 / 8.f, -1);
        glVertex2f(x + 1 / 8.f, 1);
        glVertex2f(x, 1);
        glEnd();
    }
    unsigned char pixels[16][4];
    glReadPixels(0, 0, 16, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int k = 0; k < 16; ++k) printf("%2d: %3d %3d %3d\n", k, pixels[k][0], pixels[k][1], pixels[k][2]);
    printf("error %x\n", (unsigned)glGetError());
    return 0;
}
