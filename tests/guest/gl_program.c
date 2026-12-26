#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static const char math_program[] =
    "!!ARBfp1.0\n"
    "OPTION ARB_precision_hint_fastest;\n"
    "TEMP t;\n"
    "RCP t.x, program.local[0].x;\n"
    "RSQ t.y, program.local[0].y;\n"
    "RCP t.z, program.local[0].z;\n"
    "MUL result.color.xyz, t, program.local[1];\n"
    "MOV result.color.w, 1.0;\n"
    "END\n";

static const char shadow_program[] =
    "!!ARBfp1.0\n"
    "OPTION ARB_fragment_program_shadow;\n"
    "TXP result.color, fragment.texcoord[0], texture[0], SHADOW2D;\n"
    "END\n";

static void draw(void)
{
    glBegin(GL_QUADS);
    glTexCoord4f(0, 0, 0.5f, 1);
    glVertex2f(-1, -1);
    glTexCoord4f(1, 0, 0.5f, 1);
    glVertex2f(1, -1);
    glTexCoord4f(1, 1, 0.5f, 1);
    glVertex2f(1, 1);
    glTexCoord4f(0, 1, 0.5f, 1);
    glVertex2f(-1, 1);
    glEnd();
}

static void load(GLuint program, const char *source)
{
    glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, program);
    glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(source), source);
    GLint position = 0;
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &position);
    GLint native = 0;
    glGetProgramivARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_UNDER_NATIVE_LIMITS_ARB, &native);
    printf("program %u loaded %d native %d\n", program, position == -1, native);
}

static void sample(const char *label)
{
    glClear(GL_COLOR_BUFFER_BIT);
    draw();
    unsigned char rgba[4];
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    printf("%s %02x%02x%02x%02x\n", label, rgba[0], rgba[1], rgba[2], rgba[3]);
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
    GLuint fbo, color;
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 8, 8);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glViewport(0, 0, 8, 8);
    glClearColor(0, 0, 0, 0);

    GLuint programs[2];
    glGenProgramsARB(2, programs);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    load(programs[0], math_program);
    GLfloat inputs[4] = {4.0f, 16.0f, -8.0f, 0};
    GLfloat scale[4] = {2.0f, 1.0f, -4.0f, 0};
    glProgramLocalParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 0, inputs);
    glProgramLocalParameter4fvARB(GL_FRAGMENT_PROGRAM_ARB, 1, scale);
    sample("rcp/rsq");

    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    unsigned char texel[4] = {0x20, 0xc0, 0x60, 0xff};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    load(programs[1], shadow_program);
    sample("shadow target, compare off");
    glDisable(GL_FRAGMENT_PROGRAM_ARB);
    printf("error %x\n", glGetError());
    return 0;
}
