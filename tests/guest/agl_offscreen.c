#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef void *AGLPixelFormat;
typedef void *AGLContext;
typedef void *AGLRendererInfo;

extern AGLPixelFormat aglChoosePixelFormat(const void *devices, GLint count, const GLint *attributes);
extern void aglDestroyPixelFormat(AGLPixelFormat format);
extern GLboolean aglDescribePixelFormat(AGLPixelFormat format, GLint attribute, GLint *value);
extern AGLContext aglCreateContext(AGLPixelFormat format, AGLContext share);
extern GLboolean aglDestroyContext(AGLContext context);
extern GLboolean aglSetCurrentContext(AGLContext context);
extern AGLContext aglGetCurrentContext(void);
extern GLboolean aglSetOffScreen(AGLContext context, GLsizei w, GLsizei h, GLsizei rowbytes, GLvoid *base);
extern GLboolean aglSetDrawable(AGLContext context, void *port);
extern void aglSwapBuffers(AGLContext context);
extern GLboolean aglUpdateContext(AGLContext context);
extern GLboolean aglSetInteger(AGLContext context, GLenum pname, const GLint *params);
extern GLboolean aglGetInteger(AGLContext context, GLenum pname, GLint *params);
extern GLboolean aglEnable(AGLContext context, GLenum pname);
extern GLboolean aglIsEnabled(AGLContext context, GLenum pname);
extern GLenum aglGetError(void);
extern const GLubyte *aglErrorString(GLenum code);
extern void aglGetVersion(GLint *major, GLint *minor);
extern GLboolean aglGetCGLContext(AGLContext context, void **cgl);
extern AGLRendererInfo aglQueryRendererInfo(const void *devices, GLint count);
extern AGLRendererInfo aglNextRendererInfo(AGLRendererInfo info);
extern GLboolean aglDescribeRenderer(AGLRendererInfo info, GLint property, GLint *value);
extern void aglDestroyRendererInfo(AGLRendererInfo info);

enum {
    AGL_RGBA = 4, AGL_DOUBLEBUFFER = 5, AGL_RED_SIZE = 8, AGL_GREEN_SIZE = 9, AGL_BLUE_SIZE = 10,
    AGL_ALPHA_SIZE = 11, AGL_DEPTH_SIZE = 12, AGL_ACCELERATED = 73, AGL_NO_RECOVERY = 72, AGL_RENDERER_ID = 70,
    AGL_OFFSCREEN = 53, AGL_FULLSCREEN = 54, AGL_SWAP_INTERVAL = 222, AGL_BUFFER_RECT = 202,
    AGL_BAD_ATTRIBUTE = 10000, AGL_BAD_CONTEXT = 10004, AGL_VIDEO_MEMORY = 120,
};

enum { W = 32, H = 16 };
static uint32_t pixels[W * H];

static void cyan_through_dispatch(CGLContextObj cgl_ctx);

int main(void)
{
    GLint attributes[] = {AGL_RGBA, AGL_DOUBLEBUFFER, AGL_RED_SIZE, 8, AGL_GREEN_SIZE, 8, AGL_BLUE_SIZE, 8,
                          AGL_ALPHA_SIZE, 8, AGL_DEPTH_SIZE, 16, AGL_ACCELERATED, AGL_NO_RECOVERY, AGL_FULLSCREEN, 0};
    AGLPixelFormat format = aglChoosePixelFormat(NULL, 0, attributes);
    printf("format %d error %d\n", format != NULL, aglGetError());
    GLint value = -1;
    aglDescribePixelFormat(format, AGL_DOUBLEBUFFER, &value);
    printf("double %d", value);
    aglDescribePixelFormat(format, AGL_RED_SIZE, &value);
    printf(" red %d", value);
    aglDescribePixelFormat(format, AGL_FULLSCREEN, &value);
    printf(" fullscreen %d", value);
    aglDescribePixelFormat(format, AGL_DEPTH_SIZE, &value);
    printf(" depth>=16 %d\n", value >= 16);
    GLint bad[] = {AGL_RGBA, 9999, 0};
    printf("bad attribute %d", aglChoosePixelFormat(NULL, 0, bad) == NULL);
    printf(" error %d \"%s\"\n", aglGetError() == AGL_BAD_ATTRIBUTE, aglErrorString(AGL_BAD_ATTRIBUTE));

    AGLContext context = aglCreateContext(format, NULL);
    printf("context %d current before %d\n", context != NULL, aglGetCurrentContext() == NULL);
    memset(pixels, 0xee, sizeof(pixels));
    printf("offscreen %d\n", aglSetOffScreen(context, W, H, W * 4, pixels));
    printf("make current %d is current %d\n", aglSetCurrentContext(context), aglGetCurrentContext() == context);
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    GLint draw = 0;
    glGetIntegerv(GL_DRAW_BUFFER, &draw);
    printf("viewport %d %d %d %d draw back %d\n", viewport[0], viewport[1], viewport[2], viewport[3], draw == GL_BACK);
    glClearColor(0, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(0, 0, W / 2, H);
    glEnable(GL_SCISSOR_TEST);
    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    aglSwapBuffers(context);
    printf("swapped %08x %08x\n", pixels[2], pixels[W - 2]);

    void *cgl = NULL;
    printf("cgl context %d", aglGetCGLContext(context, &cgl));
    printf(" matches current %d\n", cgl == CGLGetCurrentContext());
    cyan_through_dispatch(cgl);
    aglSwapBuffers(context);
    printf("dispatch %08x\n", pixels[W * H - 1]);

    GLint interval = 1;
    printf("swap interval set %d", aglSetInteger(context, AGL_SWAP_INTERVAL, &interval));
    interval = -1;
    aglGetInteger(context, AGL_SWAP_INTERVAL, &interval);
    printf(" get %d\n", interval);
    GLint rect[4] = {0, 0, 20, 10}, read[4] = {0};
    aglSetInteger(context, AGL_BUFFER_RECT, rect);
    aglEnable(context, AGL_BUFFER_RECT);
    aglGetInteger(context, AGL_BUFFER_RECT, read);
    printf("buffer rect %d %d %d %d enabled %d\n", read[0], read[1], read[2], read[3],
           aglIsEnabled(context, AGL_BUFFER_RECT));
    printf("update %d error %d\n", aglUpdateContext(context), glGetError());

    printf("bad context %d", aglSetCurrentContext((AGLContext)(uintptr_t)0x1234) == GL_FALSE);
    printf(" error %d\n", aglGetError() == AGL_BAD_CONTEXT);

    AGLRendererInfo info = aglQueryRendererInfo(NULL, 0);
    int renderers = 0, accelerated = 0;
    for (AGLRendererInfo r = info; r; r = aglNextRendererInfo(r)) {
        GLint a = 0;
        aglDescribeRenderer(r, AGL_ACCELERATED, &a);
        accelerated |= a != 0;
        ++renderers;
    }
    GLint memory = 0;
    aglDescribeRenderer(info, AGL_VIDEO_MEMORY, &memory);
    printf("renderers>0 %d accelerated %d memory %d\n", renderers > 0, accelerated, memory);
    aglDestroyRendererInfo(info);
    GLint major = 0, minor = -1;
    aglGetVersion(&major, &minor);
    printf("version %d.%d\n", major, minor);

    printf("detach %d", aglSetDrawable(context, NULL));
    printf(" clear current %d destroy %d\n", aglSetCurrentContext(NULL), aglDestroyContext(context));
    aglDestroyPixelFormat(format);
    printf("done error %d\n", aglGetError());
    return 0;
}

#include <OpenGL/CGLMacro.h>

static void cyan_through_dispatch(CGLContextObj cgl_ctx)
{
    glClearColor(0, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}
