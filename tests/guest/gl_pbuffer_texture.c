// sdk: 10.6
// What was drawn into a pbuffer or an IOSurface is the texture another context draws with.
#include <AGL/agl.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <OpenGL/CGLIOSurface.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static unsigned char out[32 * 32 * 4];

static void square(GLenum target, float size)
{
    glViewport(0, 0, 32, 32);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 32, 0, 32, -1, 1);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(target);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex2f(0, 0);
    glTexCoord2f(size, 0);
    glVertex2f(32, 0);
    glTexCoord2f(size, size);
    glVertex2f(32, 32);
    glTexCoord2f(0, size);
    glVertex2f(0, 32);
    glEnd();
    glDisable(target);
}

static void corners(const char *label)
{
    memset(out, 0x77, sizeof(out));
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, out);
    const unsigned char *a = out + (2 * 32 + 2) * 4, *b = out + (2 * 32 + 29) * 4, *c = out + (29 * 32 + 2) * 4;
    printf("%s: %02x%02x%02x right %02x%02x%02x up %02x%02x%02x error %x\n", label, a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2], glGetError());
}

static void fill(int size)
{
    static const float colors[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}};
    glViewport(0, 0, size, size);
    glEnable(GL_SCISSOR_TEST);
    for (int k = 0; k < 4; ++k) {
        glScissor(k & 1 ? size / 2 : 0, k & 2 ? size / 2 : 0, size / 2, size / 2);
        glClearColor(colors[k][0], colors[k][1], colors[k][2], 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glDisable(GL_SCISSOR_TEST);
    glFlush();
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFAPBuffer, 0};
    CGLPixelFormatObj format = NULL;
    GLint n = 0;
    CGLChoosePixelFormat(attributes, &format, &n);
    CGLContextObj painter = NULL, screen = NULL;
    CGLCreateContext(format, NULL, &screen);
    CGLCreateContext(format, screen, &painter);
    CGLPBufferObj small = NULL, large = NULL;
    CGLCreatePBuffer(16, 16, GL_TEXTURE_2D, GL_RGBA, 0, &small);
    CGLCreatePBuffer(32, 32, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, 0, &large);
    CGLSetPBuffer(painter, small, 0, 0, 0);
    CGLSetPBuffer(screen, large, 0, 0, 0);
    CGLSetCurrentContext(painter);
    fill(16);
    CGLSetCurrentContext(screen);
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    printf("cgl pbuffer %d\n", CGLTexImagePBuffer(screen, small, GL_FRONT));
    square(GL_TEXTURE_2D, 1);
    corners("cgl");

    int size = 16, bytes = 4, stride = 64, kind = 'BGRA';
    CFMutableDictionaryRef properties = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const CFStringRef keys[] = {kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement, kIOSurfaceBytesPerRow, kIOSurfacePixelFormat};
    const int *values[] = {&size, &size, &bytes, &stride, &kind};
    for (int k = 0; k < 5; ++k) {
        CFNumberRef number = CFNumberCreate(NULL, kCFNumberIntType, values[k]);
        CFDictionarySetValue(properties, keys[k], number);
        CFRelease(number);
    }
    IOSurfaceRef surface = IOSurfaceCreate(properties);
    IOSurfaceLock(surface, 0, NULL);
    unsigned char *base = IOSurfaceGetBaseAddress(surface);
    for (int k = 0; k < 256; ++k) {
        base[k * 4] = k % 16 < 8 ? 0x20 : 0xe0;
        base[k * 4 + 1] = k / 16 < 8 ? 0x10 : 0xf0;
        base[k * 4 + 2] = 0x80;
        base[k * 4 + 3] = 0xff;
    }
    IOSurfaceUnlock(surface, 0, NULL);
    GLuint other = 0;
    glGenTextures(1, &other);
    glBindTexture(GL_TEXTURE_RECTANGLE_EXT, other);
    printf("surface %d\n", CGLTexImageIOSurface2D(screen, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, 16, 16, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, surface, 0));
    square(GL_TEXTURE_RECTANGLE_EXT, 16);
    corners("surface");
    IOSurfaceLock(surface, 0, NULL);
    for (int k = 0; k < 256; ++k) base[k * 4 + 2] = 0x30;
    IOSurfaceUnlock(surface, 0, NULL);
    glBindTexture(GL_TEXTURE_RECTANGLE_EXT, other);
    square(GL_TEXTURE_RECTANGLE_EXT, 16);
    corners("surface changed");

    CGLSetCurrentContext(NULL);
    static const GLint plain[] = {AGL_RGBA, AGL_RED_SIZE, 8, AGL_ALPHA_SIZE, 8, AGL_PBUFFER, AGL_NONE};
    AGLPixelFormat agl = aglCreatePixelFormat(plain);
    AGLContext front = aglCreateContext(agl, NULL), back = aglCreateContext(agl, front);
    AGLPbuffer source = NULL, target = NULL;
    aglCreatePBuffer(16, 16, GL_TEXTURE_2D, GL_RGBA, 0, &source);
    aglCreatePBuffer(32, 32, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, 0, &target);
    aglSetPBuffer(back, source, 0, 0, 0);
    aglSetPBuffer(front, target, 0, 0, 0);
    aglSetCurrentContext(back);
    fill(16);
    aglSetCurrentContext(front);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    printf("agl pbuffer %d\n", aglTexImagePBuffer(front, source, GL_FRONT));
    square(GL_TEXTURE_2D, 1);
    corners("agl");
    aglSetCurrentContext(NULL);
    aglDestroyContext(back);
    aglDestroyContext(front);
    aglDestroyPBuffer(source);
    aglDestroyPBuffer(target);
    aglDestroyPixelFormat(agl);
    CGLDestroyContext(painter);
    CGLDestroyContext(screen);
    CGLDestroyPBuffer(small);
    CGLDestroyPBuffer(large);
    CGLDestroyPixelFormat(format);
    CFRelease(surface);
    CFRelease(properties);
    return 0;
}
