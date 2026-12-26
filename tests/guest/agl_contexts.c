// sdk: 10.6
// framework: AGL
// framework: Carbon
// framework: OpenGL
// Contexts of AGL: their windows, switches, screens and copies of their state.
#include <AGL/agl.h>
#include <Carbon/Carbon.h>
#include <OpenGL/OpenGL.h>
#include <stdio.h>

int main(void)
{
    GLint attributes[] = {AGL_RGBA, AGL_DOUBLEBUFFER, AGL_DEPTH_SIZE, 16, AGL_NONE}, value = -1;
    printf("aglConfigure %d", aglConfigure(AGL_FORMAT_CACHE_SIZE, 5)), printf(" error %d\n", aglGetError());
    AGLPixelFormat format = aglChoosePixelFormat(NULL, 0, attributes);
    void *cgl = NULL;
    printf("aglGetCGLPixelFormat %d", aglGetCGLPixelFormat(format, &cgl)), printf(" %d", cgl != NULL);
    printf(" %d", cgl ? CGLDescribePixelFormat(cgl, 0, kCGLPFADoubleBuffer, &value) : -1), printf(" %d\n", value);
    int more = 0;
    for (AGLPixelFormat f = format; f && more < 100; f = aglNextPixelFormat(f)) ++more;
    printf("aglNextPixelFormat %d error %d\n", more >= 1 && more < 100, aglGetError());
    AGLContext a = aglCreateContext(format, NULL), b = aglCreateContext(format, a);
    WindowRef window = NULL;
    Rect bounds = {100, 100, 180, 220};
    CreateNewWindow(kDocumentWindowClass, kWindowStandardDocumentAttributes, &bounds, &window);
    printf("no window yet %d\n", aglGetWindowRef(a) == NULL);
    printf("aglSetWindowRef %d", aglSetWindowRef(a, window)), printf(" %d\n", aglGetWindowRef(a) == window);
    aglSetCurrentContext(a);
    GLint view[4];
    glGetIntegerv(GL_VIEWPORT, view), printf("the viewport is the window's %d %d\n", view[2], view[3]);
    printf("aglEnable %d", aglEnable(a, AGL_SWAP_LIMIT)), printf(" %d", aglIsEnabled(a, AGL_SWAP_LIMIT));
    printf(" aglDisable %d", aglDisable(a, AGL_SWAP_LIMIT)), printf(" %d error %d\n", aglIsEnabled(a, AGL_SWAP_LIMIT), aglGetError());
    printf("aglGetVirtualScreen %d", (int)aglGetVirtualScreen(a)), printf(" aglSetVirtualScreen %d\n", aglSetVirtualScreen(a, 0));
    GLfloat width = 0, color[4] = {0};
    glLineWidth(4), glColor4f(.5f, .25f, 0, 1), glEnable(GL_CULL_FACE);
    printf("aglCopyContext %d\n", aglCopyContext(a, b, GL_LINE_BIT | GL_ENABLE_BIT));
    aglSetCurrentContext(b);
    glGetFloatv(GL_LINE_WIDTH, &width), glGetFloatv(GL_CURRENT_COLOR, color);
    printf("copied %g %d, not copied %g\n", width, glIsEnabled(GL_CULL_FACE), color[0]);
    aglSetCurrentContext(NULL);
    printf("aglSetWindowRef without one %d", aglSetWindowRef(a, NULL)), printf(" %d\n", aglGetWindowRef(a) == NULL);
    aglDestroyContext(a), aglDestroyContext(b), aglDestroyPixelFormat(format);
    DisposeWindow(window);
    aglResetLibrary();
    printf("after aglResetLibrary error %d\n", aglGetError());
    return 0;
}
