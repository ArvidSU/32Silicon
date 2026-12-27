#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static const char vertex_program[] =
    "!!ARBvp1.0\n"
    "OPTION NV_vertex_program3;\n"
    "TEMP p;\n"
    "MOV p, vertex.attrib[0];\n"
    "DP4 result.clip[0].x, p, state.clip[0].plane;\n"
    "DP4 result.clip[1].x, p, state.clip[1].plane;\n"
    "MOV result.position, p;\n"
    "MOV result.color, {1, 1, 1, 1};\n"
    "END\n";

static const char light_program[] =
    "!!ARBvp1.0\n"
    "PARAM light = state.light[1].diffuse;\n"
    "TEMP c;\n"
    "MOV c, light;\n"
    "ADD c.z, c.z, state.light[1].attenuation.x;\n"
    "MOV result.position, vertex.attrib[0];\n"
    "MOV result.color, c;\n"
    "END\n";

static const char texenv_program[] =
    "!!ARBfp1.0\n"
    "PARAM env = state.texenv[1].color;\n"
    "PARAM first = state.texenv.color;\n"
    "TEMP c;\n"
    "MOV c, fragment.color;\n"
    "ADD c.x, c.x, env.x;\n"
    "ADD c.y, c.y, first.y;\n"
    "MOV result.color, c;\n"
    "END\n";

static const char color_program[] =
    "!!ARBfp1.0\n"
    "MOV result.color, fragment.color;\n"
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
    static unsigned char p[8][8][4];
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glReadPixels(0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("%s: bottom left %d, bottom right %d, top left %d, top right %d\n", label, p[1][1][0], p[1][6][0], p[6][1][0],
           p[6][6][0]);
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
    load(GL_VERTEX_PROGRAM_ARB, programs[1], vertex_program);
    static const GLdouble right[] = {1, 0, 0, 0}, top[] = {0, 1, 0, 0};
    glClipPlane(GL_CLIP_PLANE0, right);
    glClipPlane(GL_CLIP_PLANE1, top);
    draw("no planes");
    glEnable(GL_CLIP_PLANE0);
    draw("plane 0");
    glEnable(GL_CLIP_PLANE1);
    draw("both planes");
    glDisable(GL_CLIP_PLANE0);
    draw("plane 1");
    glDisable(GL_CLIP_PLANE1);
    static const float diffuse[] = {0.2f, 0.2f, 0.2f, 1}, env1[] = {0.4f, 0, 0, 0}, env0[] = {0, 0.6f, 0, 0};
    glLightfv(GL_LIGHT1, GL_DIFFUSE, diffuse);
    glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 0.8f);
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, env0);
    glActiveTexture(GL_TEXTURE1);
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, env1);
    glActiveTexture(GL_TEXTURE0);
    load(GL_VERTEX_PROGRAM_ARB, programs[2], light_program);
    load(GL_FRAGMENT_PROGRAM_ARB, programs[3], texenv_program);
    unsigned char p[4];
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glReadPixels(3, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    printf("light and texture environment %02x%02x%02x%02x\n", p[0], p[1], p[2], p[3]);
    printf("error %x\n", glGetError());
    return 0;
}
