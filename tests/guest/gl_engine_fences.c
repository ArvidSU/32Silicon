#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>

/* Fences in a context with OpenGL's multithreaded engine: asked without waiting, deleted and used again before they are reached,
   very many of them, and waited for from a second context. The picture is read back to see that a reached fence means that the
   drawing before it is done. */

enum { SIZE = 64 };

static CGLContextObj make(CGLPixelFormatObj format, CGLContextObj share)
{
    CGLContextObj context = NULL;
    CGLCreateContext(format, share, &context);
    CGLSetCurrentContext(context);
    printf("engine %d\n", CGLEnable(context, kCGLCEMPEngine));
    return context;
}

static void target(GLuint texture)
{
    GLuint framebuffer;
    glGenFramebuffersEXT(1, &framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, texture, 0);
}

static void paint(int value)
{
    glClearColor((float)value / 255, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

static int painted(void)
{
    unsigned char p[4] = {0};
    glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    return p[0];
}

/* 1 once the fence is reached, without ever giving the wait any time */
static int reached(GLsync s)
{
    for (int k = 0; k < 100000000; ++k) {
        GLenum r = glClientWaitSync(s, GL_SYNC_FLUSH_COMMANDS_BIT, 0);
        if (r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED) return 1;
        if (r != GL_TIMEOUT_EXPIRED) return -1;
    }
    return 0;
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, 0};
    CGLPixelFormatObj format = NULL;
    GLint screens = 0;
    CGLChoosePixelFormat(attributes, &format, &screens);
    CGLContextObj first = make(format, NULL);
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);
    target(texture);

    int good = 0;
    for (int k = 0; k < 50; ++k) {
        paint(k + 1);
        GLsync s = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        good += reached(s) == 1 && glIsSync(s) && painted() == k + 1;
        glDeleteSync(s);
        good += !glIsSync(s);
    }
    printf("asked: %d of 100\n", good);

    good = 0;
    for (int frame = 0; frame < 40; ++frame) {
        for (int k = 0; k < 200; ++k) glDeleteSync(glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0));
        paint(frame + 100);
        GLsync s = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        good += reached(s) == 1;
        good += glClientWaitSync(s, 0, 0) == GL_ALREADY_SIGNALED;
        glDeleteSync(s);
    }
    printf("used again: %d of 80\n", good);

    static GLsync many[1000];
    for (int k = 0; k < 1000; ++k) many[k] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    good = 0;
    for (int k = 999; k >= 0; --k) good += reached(many[k]) == 1;
    for (int k = 0; k < 1000; ++k) glDeleteSync(many[k]);
    printf("many: %d of 1000\n", good);

    paint(77);
    GLsync s = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    GLenum r = glClientWaitSync(s, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ull);
    GLint status = 0;
    GLsizei length = 0;
    glGetSynciv(s, GL_SYNC_STATUS, 1, &length, &status);
    printf("waited: %d, status %d, length %d, shows %d\n", r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED,
           status == GL_SIGNALED, (int)length, painted());
    glDeleteSync(s);

    GLuint fences[3];
    glGenFencesAPPLE(3, fences);
    good = 0;
    for (int k = 0; k < 60; ++k) {
        GLuint f = fences[k % 3];
        paint(k + 20);
        glSetFenceAPPLE(f);
        if (k % 2) glFinishFenceAPPLE(f);
        while (!glTestFenceAPPLE(f)) {}
        good += glIsFenceAPPLE(f) && painted() == k + 20;
    }
    glDeleteFencesAPPLE(3, fences);
    printf("apple fences: %d of 60, error %#x\n", good, (unsigned)glGetError());

    CGLContextObj second = make(format, first);
    target(texture);
    good = 0;
    for (int k = 0; k < 20; ++k) {
        CGLSetCurrentContext(first);
        for (int j = 0; j < k; ++j) {
            paint(1);
            glFlush();
        }
        paint(k + 150);
        s = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        glFlush();
        CGLSetCurrentContext(second);
        r = glClientWaitSync(s, 0, 1000000000ull);
        good += (r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED) && painted() == k + 150;
        glDeleteSync(s);
    }
    printf("from a second context: %d of 20, error %#x\n", good, (unsigned)glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(second);
    CGLDestroyContext(first);
    CGLDestroyPixelFormat(format);
    return 0;
}
