// sdk: 10.6
// Pixel rectangles, bitmaps, several draws in one call and the EXT and ARB names of core functions.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static unsigned char out[32 * 32 * 4];

static void grid(const char *label)
{
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, out);
    int count = 0, x0 = 99, y0 = 99, x1 = -1, y1 = -1;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const unsigned char *p = out + (y * 32 + x) * 4;
            if (!(p[0] | p[1] | p[2])) continue;
            ++count;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    printf("%s: %d pixels", label, count);
    if (count) {
        const unsigned char *a = out + (y0 * 32 + x0) * 4, *b = out + (y1 * 32 + x1) * 4;
        printf(" x %d to %d y %d to %d first %02x%02x%02x last %02x%02x%02x", x0, x1, y0, y1, a[0], a[1], a[2], b[0], b[1], b[2]);
    }
    printf(" error %x\n", glGetError());
    glClear(GL_COLOR_BUFFER_BIT);
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFADepthSize, 24, kCGLPFAPBuffer, 0};
    CGLPixelFormatObj format = NULL;
    GLint n = 0;
    CGLChoosePixelFormat(attributes, &format, &n);
    CGLContextObj ctx = NULL;
    CGLCreateContext(format, NULL, &ctx);
    CGLPBufferObj buffer = NULL;
    CGLCreatePBuffer(32, 32, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, 0, &buffer);
    CGLSetPBuffer(ctx, buffer, 0, 0, 0);
    printf("context %d\n", CGLSetCurrentContext(ctx) == kCGLNoError);
    glViewport(0, 0, 32, 32);
    glMatrixMode(GL_PROJECTION);
    glOrtho(0, 32, 0, 32, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    static unsigned char rgba[4 * 4 * 4], rgb[4 * 4 * 3];
    for (int k = 0; k < 16; ++k) {
        rgba[k * 4] = rgb[k * 3] = 0x10 + k;
        rgba[k * 4 + 1] = rgb[k * 3 + 1] = 0x80;
        rgba[k * 4 + 2] = rgb[k * 3 + 2] = 0xff;
        rgba[k * 4 + 3] = 0xff;
    }
    glRasterPos2i(4, 5);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    grid("rgba rectangle");
    glRasterPos2i(4, 5);
    glDrawPixels(4, 4, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    grid("rgb rectangle");
    static const GLuint packed[2] = {0xff102030, 0xff405060};
    glRasterPos2i(0, 0);
    glDrawPixels(2, 1, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, packed);
    grid("bgra words");
    glPixelZoom(2, 3);
    glRasterPos2i(1, 1);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    grid("zoomed");
    glPixelZoom(1, -1);
    glRasterPos2i(3, 20);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    grid("upside down");
    glPixelZoom(1, 1);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_LIGHTING);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT_AND_BACK);
    glRasterPos2i(4, 5);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    grid("culling and lighting on");
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_SCISSOR_TEST);
    glScissor(5, 5, 2, 2);
    glRasterPos2i(4, 5);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glDisable(GL_SCISSOR_TEST);
    grid("scissored");
    glRasterPos2i(-4, 5);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    GLint valid = 7;
    glGetIntegerv(GL_CURRENT_RASTER_POSITION_VALID, &valid);
    printf("raster position outside is valid %d\n", valid);
    grid("outside");
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 4);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 1);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 2);
    glRasterPos2i(4, 5);
    glDrawPixels(2, 2, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    grid("part of an image");
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);

    static const unsigned char letter[8] = {0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81};
    glColor3f(1, 0.5f, 0);
    glRasterPos2i(10, 10);
    glBitmap(8, 8, 0, 0, 9, 1, letter);
    GLfloat at[4];
    glGetFloatv(GL_CURRENT_RASTER_POSITION, at);
    printf("raster moved to %.1f %.1f\n", at[0], at[1]);
    grid("bitmap");
    glRasterPos2i(10, 10);
    glBitmap(8, 8, 2, 3, 0, 0, letter);
    grid("bitmap with an origin");
    glBitmap(0, 0, 0, 0, -3, 5, NULL);
    glGetFloatv(GL_CURRENT_RASTER_POSITION, at);
    printf("raster moved to %.1f %.1f\n", at[0], at[1]);
    glColor3f(0, 1, 0);
    glRasterPos2i(10, 10);
    glColor3f(1, 0, 0);
    glBitmap(8, 8, 0, 0, 0, 0, letter);
    grid("bitmap keeps the raster color");
    GLuint list = glGenLists(2);
    glNewList(list, GL_COMPILE);
    glBitmap(8, 8, 0, 0, 10, 0, letter);
    glEndList();
    glNewList(list + 1, GL_COMPILE);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glEndList();
    glColor3f(1, 1, 1);
    glRasterPos2i(2, 2);
    glCallList(list);
    glCallList(list);
    grid("two from a list");
    glRasterPos2i(2, 2);
    glCallList(list + 1);
    grid("a rectangle from a list");
    GLint list_base = 0;
    glListBase(list);
    glPushAttrib(GL_LIST_BIT);
    glListBase(list + 7);
    glPopAttrib();
    glGetIntegerv(GL_LIST_BASE, &list_base);
    printf("list base restored %d\n", list_base == (GLint)list);
    glListBase(0);
    glNewList(list + 1, GL_COMPILE);
    glRasterPos2i(6, 7);
    glEndList();
    glRasterPos2i(1, 1);
    glGetFloatv(GL_CURRENT_RASTER_POSITION, at);
    printf("raster at %.0f %.0f", at[0], at[1]);
    glCallList(list + 1);
    glGetFloatv(GL_CURRENT_RASTER_POSITION, at);
    printf(" then %.0f %.0f from a list\n", at[0], at[1]);

    glRasterPos2i(1, 1);
    glDrawPixels(4, 4, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glRasterPos2i(10, 12);
    glCopyPixels(1, 1, 4, 4, GL_COLOR);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 8, 8);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    grid("copied");

    static const GLfloat corners[] = {0, 0, 4, 0, 0, 4, 4, 4, 10, 10, 13, 10, 10, 13, 13, 13};
    static const GLint first[] = {0, 4};
    static const GLsizei count[] = {4, 4};
    static const GLushort one[] = {0, 1, 2, 3}, two[] = {4, 5, 6, 7};
    const GLvoid *both[] = {one, two};
    glColor3f(0, 0, 1);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, corners);
    glMultiDrawArrays(GL_TRIANGLE_STRIP, first, count, 2);
    grid("two arrays");
    glMultiDrawElements(GL_TRIANGLE_STRIP, count, GL_UNSIGNED_SHORT, both, 2);
    grid("two element lists");
    glMultiDrawArraysEXT(GL_TRIANGLE_STRIP, first, count, 2);
    grid("two arrays, ext");
    glDrawRangeElementsEXT(GL_TRIANGLE_STRIP, 0, 7, 4, GL_UNSIGNED_SHORT, two);
    grid("a range, ext");
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    printf("bound %d is a texture %d\n", bound == (GLint)texture, glIsTexture(texture));
    glBlendEquationEXT(GL_FUNC_REVERSE_SUBTRACT);
    glGetIntegerv(GL_BLEND_EQUATION, &bound);
    printf("blend equation %x\n", bound);
    glBlendColorEXT(0.25f, 0.5f, 0.75f, 1);
    glGetFloatv(GL_BLEND_COLOR, at);
    printf("blend color %.2f %.2f %.2f\n", at[0], at[1], at[2]);
    GLuint array = 0;
    glGenVertexArraysAPPLE(1, &array);
    glBindVertexArrayAPPLE(array);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING_APPLE, &bound);
    printf("vertex array %d is one %d\n", bound == (GLint)array, glIsVertexArrayAPPLE(array));
    glBindVertexArrayAPPLE(0);
    glDeleteVertexArraysAPPLE(1, &array);
    glVertexAttrib4Nub(3, 255, 0, 51, 255);
    glGetVertexAttribfv(3, GL_CURRENT_VERTEX_ATTRIB, at);
    printf("attribute from bytes %.1f %.1f %.1f %.1f\n", at[0], at[1], at[2], at[3]);
    glVertexAttrib2d(3, 1.5, -2);
    glGetVertexAttribfv(3, GL_CURRENT_VERTEX_ATTRIB, at);
    printf("attribute from doubles %.1f %.1f %.1f %.1f\n", at[0], at[1], at[2], at[3]);
    GLboolean resident = 9;
    glAreTexturesResident(1, &texture, &resident);
    printf("resident error %x\n", glGetError());
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPBuffer(buffer);
    CGLDestroyPixelFormat(format);
    return 0;
}
