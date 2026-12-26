// sdk: 10.6
// AGL pixel formats, renderer lists and pbuffers rendered into and bound as textures.
#define GL_SILENCE_DEPRECATION
#include <ApplicationServices/ApplicationServices.h>
#include <AGL/agl.h>
#include <Carbon/Carbon.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    GLint attrs[] = {AGL_RGBA, AGL_RED_SIZE, 8, AGL_GREEN_SIZE, 8, AGL_BLUE_SIZE, 8, AGL_NONE};
    AGLPixelFormat apf = aglCreatePixelFormat(attrs);
    if (!apf) {
        printf("no agl format, error %d\n", aglGetError());
        return 1;
    }
    GLint ndev = 0;
    CGDirectDisplayID *displays = aglDisplaysOfPixelFormat(apf, &ndev);
    printf("agl format %d displays %d main %d\n", apf != NULL, ndev, displays && displays[0] == CGMainDisplayID());
    GDHandle *devices = aglDevicesOfPixelFormat(apf, &ndev);
    printf("agl devices %d main %d\n", ndev, devices && devices[0] == GetMainDevice());
    CGDirectDisplayID main = CGMainDisplayID();
    AGLRendererInfo info = aglQueryRendererInfoForCGDirectDisplayIDs(&main, 1);
    printf("agl renderers %d\n", info != NULL);
    if (info) aglDestroyRendererInfo(info);
    AGLContext actx = aglCreateContext(apf, NULL);
    AGLPbuffer apb = NULL;
    GLboolean ok = aglCreatePBuffer(32, 32, GL_TEXTURE_RECTANGLE_EXT, GL_RGB, 0, &apb);
    GLint aw = 0, ah = 0, alv = -1;
    GLenum at = 0, af = 0;
    aglDescribePBuffer(apb, &aw, &ah, &at, &af, &alv);
    printf("agl pbuffer %d %dx%d %x %x %d\n", ok, aw, ah, at, af, alv);
    ok = aglSetPBuffer(actx, apb, 0, 0, 0);
    AGLPbuffer agot = NULL;
    GLint aface = 1, alevel = 1, ascreen = 1;
    aglGetPBuffer(actx, &agot, &aface, &alevel, &ascreen);
    printf("agl set %d got %d\n", ok, agot == apb);
    aglSetCurrentContext(actx);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    aglSetCurrentContext(NULL);
    AGLContext tctx = aglCreateContext(apf, NULL);
    aglSetCurrentContext(tctx);
    GLuint tex2 = 0;
    glGenTextures(1, &tex2);
    glBindTexture(GL_TEXTURE_RECTANGLE_EXT, tex2);
    ok = aglTexImagePBuffer(tctx, apb, GL_FRONT);
    unsigned char rect[32 * 32 * 4];
    memset(rect, 0, sizeof(rect));
    glGetTexImage(GL_TEXTURE_RECTANGLE_EXT, 0, GL_RGBA, GL_UNSIGNED_BYTE, rect);
    printf("agl teximage %d texel %d %d %d %d\n", ok, rect[0], rect[1], rect[2], rect[3]);

    printf("agl hiview %d %d\n", aglSetHIViewRef(actx, NULL), aglGetHIViewRef(actx) == NULL);
    aglSetCurrentContext(NULL);
    aglDestroyContext(tctx);
    aglDestroyContext(actx);
    printf("agl destroy %d\n", aglDestroyPBuffer(apb));
    aglDestroyPixelFormat(apf);
    return 0;
}
