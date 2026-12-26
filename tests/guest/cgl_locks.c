// sdk: 10.6
// Context locks, options, share groups and full screen calls that need no screen.
#include <AGL/agl.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/CGLDevice.h>
#include <OpenGL/gl.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"


static CGLContextObj shared;
static volatile int inside;

static void *second(void *unused)
{
    printf("second thread waits");
    CGLError error = CGLLockContext(shared);
    printf(", gets the lock %d after the first let go %d\n", error, !inside);
    printf("second thread lets go %d\n", CGLUnlockContext(shared));
    return NULL;
}

static void flag(CGLContextObj ctx, const char *name, CGLContextEnable which)
{
    GLint before = 9, on = 9, off = 9;
    CGLError first = CGLIsEnabled(ctx, which, &before);
    CGLError enable = CGLEnable(ctx, which);
    CGLIsEnabled(ctx, which, &on);
    CGLError disable = CGLDisable(ctx, which);
    CGLIsEnabled(ctx, which, &off);
    printf("%s: %d is %d, enable %d is %d, disable %d is %d\n", name, first, before, enable, on, disable, off);
}

static void option(const char *name, CGLGlobalOption which)
{
    GLint before = 99, after = 99, other = 1;
    CGLError get = CGLGetOption(which, &before);
    CGLError set = CGLSetOption(which, 1);
    CGLGetOption(which, &after);
    CGLSetOption(which, before);
    CGLGetOption(which, &other);
    printf("%s: get %d is %d, set %d is %d, back to %d\n", name, get, before, set, after, other);
}

int main(void)
{
    GLint value = 5;
    printf("format cache size %d", CGLGetOption(kCGLGOFormatCacheSize, &value));
    printf(" is %d\n", value);
    option("retain renderers", kCGLGORetainRenderers);
    option("use build cache", kCGLGOUseBuildCache);
    printf("unknown option: get %d set %d\n", CGLGetOption((CGLGlobalOption)9999, &value), CGLSetOption((CGLGlobalOption)9999, 1));


    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFADepthSize, 16, kCGLPFAPBuffer, 0};
    CGLPixelFormatObj format = NULL;
    GLint n = 0;
    CGLChoosePixelFormat(attributes, &format, &n);
    CGLContextObj one = NULL, two = NULL, three = NULL;
    CGLCreateContext(format, NULL, &one);
    CGLCreateContext(format, one, &two);
    CGLCreateContext(format, NULL, &three);
    printf("contexts %d %d %d\n", one != NULL, two != NULL, three != NULL);
    printf("share group %d, same when shared %d, same when not %d, of no context %d\n", CGLGetShareGroup(one) != NULL,
           CGLGetShareGroup(one) == CGLGetShareGroup(two), CGLGetShareGroup(one) == CGLGetShareGroup(three),
           CGLGetShareGroup(NULL) != NULL);

    shared = one;
    printf("lock %d again %d", CGLLockContext(one), CGLLockContext(one));
    printf(" unlock %d again %d\n", CGLUnlockContext(one), CGLUnlockContext(one));
    fflush(stdout);
    CGLLockContext(one);
    inside = 1;
    pthread_t thread;
    pthread_create(&thread, NULL, second, NULL);
    usleep(100000);
    inside = 0;
    CGLUnlockContext(one);
    pthread_join(thread, NULL);
    printf("lock no context %d unlock %d\n", CGLLockContext(NULL), CGLUnlockContext(NULL));

    flag(one, "swap rectangle", kCGLCESwapRectangle);
    flag(one, "swap limit", kCGLCESwapLimit);
    flag(one, "rasterization", kCGLCERasterization);
    flag(one, "state validation", kCGLCEStateValidation);
    flag(one, "surface backing size", kCGLCESurfaceBackingSize);
    flag(one, "display list optimization", kCGLCEDisplayListOptimization);
    flag(one, "threaded engine", kCGLCEMPEngine);
    flag(one, "unknown", (CGLContextEnable)9999);
    printf("no context: enable %d disable %d ask %d\n", CGLEnable(NULL, kCGLCESwapLimit), CGLDisable(NULL, kCGLCESwapLimit),
           CGLIsEnabled(NULL, kCGLCESwapLimit, &value));

    printf("full screen without a context %d %d\n", CGLSetFullScreenOnDisplay(NULL, 1), CGLSetFullScreen(NULL));

    static const GLint plain[] = {AGL_RGBA, AGL_PBUFFER, AGL_NONE};
    AGLPixelFormat agl = aglCreatePixelFormat(plain);
    AGLContext window = aglCreateContext(agl, NULL), other = aglCreateContext(agl, NULL);
    printf("agl contexts %d %d\n", window != NULL, other != NULL);
    printf("agl full screen: no context %d", aglSetFullScreen(NULL, 0, 0, 0, 0));
    printf(" error %d\n", aglGetError());
    printf("a windowed format %d", aglSetFullScreen(window, 0, 0, 0, 0));
    printf(" error %d\n", aglGetError());
    aglSetCurrentContext(window);
    aglSurfaceTexture(window, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, other);
    printf("the texture of a context without a surface: error %d gl %x\n", aglGetError(), glGetError());
    aglSurfaceTexture(window, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, NULL);
    printf("of no context: error %d\n", aglGetError());
    aglSetCurrentContext(NULL);
    aglDestroyContext(window);
    aglDestroyContext(other);
    aglDestroyPixelFormat(agl);
    printf("full screen with a windowed format %d\n", CGLSetFullScreen(one));
    printf("on a display %d\n", CGLSetFullScreenOnDisplay(one, 1));
    CGLDestroyContext(three);
    CGLDestroyContext(two);
    CGLDestroyContext(one);
    CGLDestroyPixelFormat(format);
    return 0;
}
