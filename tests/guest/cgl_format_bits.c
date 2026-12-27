// A context without a drawable already knows the buffers of its pixel format.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdio.h>

static void ask(const char *name, int depth, int stencil)
{
    CGLPixelFormatAttribute wanted[] = {kCGLPFAAccelerated, kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFADepthSize, depth,
                                        kCGLPFAStencilSize, stencil, 0};
    CGLPixelFormatObj format = NULL;
    CGLContextObj context = NULL;
    GLint count = 0, bits[6] = {0};
    CGLChoosePixelFormat(wanted, &format, &count);
    CGLCreateContext(format, NULL, &context);
    CGLDestroyPixelFormat(format);
    CGLSetCurrentContext(context);
    static const GLenum names[] = {GL_RED_BITS, GL_GREEN_BITS, GL_BLUE_BITS, GL_ALPHA_BITS, GL_DEPTH_BITS, GL_STENCIL_BITS};
    for (int k = 0; k < 6; ++k) glGetIntegerv(names[k], &bits[k]);
    printf("%s: colour %d %d %d %d depth %s stencil %d error %x\n", name, bits[0], bits[1], bits[2], bits[3], bits[4] >= 24 ? "yes" : "no", bits[5],
           glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(context);
}

int main(void)
{
    ask("depth and stencil", 24, 8);
    ask("depth", 24, 0);
    ask("neither", 0, 0);
    return 0;
}
