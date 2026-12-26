// sdk: 10.6
// aglUseFont makes one display list per character: a bitmap and the step to the next one. Sizes may differ by a pixel.
#include <AGL/agl.h>
#include <Carbon/Carbon.h>
#include <OpenGL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static unsigned char pixels[256 * 64 * 4];

static int near(int value, int expected, int slack) { return abs(value - expected) <= slack; }

static void draw(const char *label, GLuint base, const char *text, int right, int bottom, int top, int next)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glRasterPos2i(20, 20);
    glListBase(base);
    glCallLists((GLsizei)strlen(text), GL_UNSIGNED_BYTE, text);
    glReadPixels(0, 0, 256, 64, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    int x0 = 256, x1 = -1, y0 = 64, y1 = -1;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 256; ++x)
            if (pixels[(y * 256 + x) * 4]) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    GLfloat at[4];
    glGetFloatv(GL_CURRENT_RASTER_POSITION, at);
    printf("%s \"%s\": ", label, text);
    if (x1 < 0) printf("nothing drawn");
    else {
        int slack = (int)strlen(text);
        printf("left edge %d right %d bottom %d top %d", near(x0, 22, 1), near(x1, right, slack), near(y0, bottom, 1), near(y1, top, 1));
        if (x1 > right + slack || x1 < right - slack || y1 > top + 1 || y1 < top - 1) printf(" (x %d to %d y %d to %d)", x0, x1, y0, y1);
    }
    printf(" next %d on the line %d error %x\n", near((int)at[0], next, (int)strlen(text)), at[1] == 20, glGetError());
}

int main(void)
{
    static const GLint attributes[] = {AGL_RGBA, AGL_RED_SIZE, 8, AGL_GREEN_SIZE, 8, AGL_BLUE_SIZE, 8, AGL_ALPHA_SIZE, 8, AGL_PBUFFER, AGL_NONE};
    AGLPixelFormat format = aglCreatePixelFormat(attributes);
    AGLContext ctx = aglCreateContext(format, NULL);
    AGLPbuffer buffer = NULL;
    printf("context %d", ctx != NULL);
    printf(" pbuffer %d", aglCreatePBuffer(256, 64, GL_TEXTURE_RECTANGLE_EXT, GL_RGBA, 0, &buffer));
    printf(" attached %d", aglSetPBuffer(ctx, buffer, 0, 0, 0));
    printf(" current %d\n", aglSetCurrentContext(ctx));
    glViewport(0, 0, 256, 64);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 256, 0, 64, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glClearColor(0, 0, 0, 0);
    glColor4f(1, 1, 1, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 8);

    FMFontFamily family = FMGetFontFamilyFromName((ConstStr255Param)"\011Helvetica");
    printf("family found %d\n", family != kInvalidFontFamily);
    GLuint base = glGenLists(256);
    printf("use font %d error %d", aglUseFont(ctx, family, normal, 24, 32, 96, base + 32), aglGetError());
    printf(" gl error %x lists %d %d %d\n", glGetError(), glIsList(base + 32), glIsList(base + 'A'), glIsList(base + 127));
    GLint alignment = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    printf("unpack alignment %d\n", alignment);
    draw("plain", base, "H", 35, 21, 38, 38);
    draw("plain", base, "HH", 53, 21, 38, 56);
    draw("plain", base, "Hi g", 60, 16, 38, 63);
    draw("plain", base, " ", 0, 0, 0, 27);
    GLuint second = glGenLists(256);
    printf("bold %d\n", aglUseFont(ctx, family, bold, 24, 32, 96, second + 32));
    draw("bold", second, "HH", 53, 21, 38, 56);
    printf("small %d\n", aglUseFont(ctx, family, normal, 12, 32, 96, second + 32));
    draw("small", second, "HH", 36, 21, 29, 38);
    printf("italic %d\n", aglUseFont(ctx, family, italic, 24, 32, 96, second + 32));
    draw("italic", second, "HH", 55, 21, 37, 54);

    printf("no characters %d error %d\n", aglUseFont(ctx, family, normal, 24, 32, 0, base), aglGetError());
    printf("size 0 %d error %d\n", aglUseFont(ctx, family, normal, 0, 32, 1, second), aglGetError());
    printf("negative %d", aglUseFont(ctx, family, normal, 24, 32, -1, second));
    printf(" error %d\n", aglGetError());
    printf("unknown family %d error %d\n", aglUseFont(ctx, 31234, normal, 24, 65, 1, second), aglGetError());
    printf("no context %d", aglUseFont(NULL, family, normal, 24, 32, 1, second));
    printf(" error %d\n", aglGetError());
    aglSetCurrentContext(NULL);
    printf("context given but none current %d error %d\n", aglUseFont(ctx, family, normal, 24, 65, 1, second), aglGetError());
    aglDestroyContext(ctx);
    aglDestroyPBuffer(buffer);
    aglDestroyPixelFormat(format);
    return 0;
}
