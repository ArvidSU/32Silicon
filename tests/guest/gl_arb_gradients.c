#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

// TXD: the gradients the program gives choose the level, not those of the coordinate. Every level has its own colour.
// The expected colours follow from the specification: Apple's OpenGL on Apple silicon returns the coordinate instead.
static const char *const programs[] = {
    "TXD t, {0.5, 0.5, 0, 0}, {0.0625, 0, 0, 0}, {0, 0.0625, 0, 0}, texture[0], 2D;\n",
    "TXD t, {0.5, 0.5, 0, 0}, {0.125, 0, 0, 0}, {0, 0.125, 0, 0}, texture[0], 2D;\n",
    "MUL s, fragment.position, 0.25;\nTXD t, s, {0.25, 0, 0, 0}, {0, 0.25, 0, 0}, texture[0], 2D;\n",
    "MUL s, fragment.position, 0.25;\nTXD t, s, {0, 0, 0, 0}, {0, 0, 0, 0}, texture[0], 2D;\n",
    "MOV s, {0.5, 0.5, 0.0625, 0.25};\nTXD_SAT t.xyz, s, s.wyyy, s.yzyy, texture[0], 2D;\nMOV t.w, 1;\n",
    "TXD t, {1, 0.1, 0.1, 0}, {0, 0.25, 0, 0}, {0, 0, 0.25, 0}, texture[1], CUBE;\n",
    "TXD t, {2, 2, 0, 0}, {4, 0, 0, 0}, {0, 4, 0, 0}, texture[2], RECT;\n",
};

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format;
    GLint screens;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj ctx;
    CGLCreateContext(format, NULL, &ctx);
    CGLSetCurrentContext(ctx);
    GLuint fbo, color, textures[3], program;
    glGenFramebuffersEXT(1, &fbo);
    glGenRenderbuffersEXT(1, &color);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, color);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, 8, 8);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, color);
    glViewport(0, 0, 8, 8);

    static unsigned char texels[16 * 16 * 4];
    glGenTextures(3, textures);
    glBindTexture(GL_TEXTURE_2D, textures[0]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_CUBE_MAP, textures[1]);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    for (int level = 0, size = 16; size; ++level, size /= 2) {
        for (int k = 0; k < size * size; ++k) {
            texels[4 * k] = (unsigned char)(0x10 + 0x20 * level);
            texels[4 * k + 1] = 0x33;
            texels[4 * k + 2] = (unsigned char)(0xf0 - 0x20 * level);
            texels[4 * k + 3] = 0xff;
        }
        glActiveTexture(GL_TEXTURE0);
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
        glActiveTexture(GL_TEXTURE1);
        for (unsigned face = 0; face < 6; ++face)
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, level, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    }
    memset(texels, 0x5a, sizeof(texels));
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, textures[2]);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);

    glGenProgramsARB(1, &program);
    glEnable(GL_FRAGMENT_PROGRAM_ARB);
    glBindProgramARB(GL_FRAGMENT_PROGRAM_ARB, program);
    for (unsigned k = 0; k < sizeof(programs) / sizeof(*programs); ++k) {
        char text[1024];
        snprintf(text, sizeof(text), "!!ARBfp1.0\nOPTION NV_fragment_program2;\nTEMP t, s;\n%sMOV result.color, t;\nEND\n", programs[k]);
        glProgramStringARB(GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB, (GLsizei)strlen(text), text);
        GLint position = 0;
        glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB, &position);
        glClearColor(1, 1, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glRectf(-1, -1, 1, 1);
        unsigned char p[4] = {0};
        glReadPixels(3, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        printf("%u loaded %d pixel %02x%02x%02x%02x error %x\n", k, position == -1, p[0], p[1], p[2], p[3], glGetError());
        if (position != -1) printf("%s\n", (const char *)glGetString(GL_PROGRAM_ERROR_STRING_ARB));
    }
    return 0;
}
