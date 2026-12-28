// sdk: 10.6
// Textures that are read back again and again while they are changed in every way a program can change them.
#include "gl_offscreen.h"
#include <string.h>

enum { W = 24, H = 16 };

static unsigned char out[W * H * 16], in[W * H * 16];

static int size_of(GLenum format, GLenum type)
{
    int n = format == GL_RGBA || format == GL_BGRA ? 4 : format == GL_RGB ? 3 : format == GL_LUMINANCE_ALPHA ? 2 : 1;
    if (type == GL_UNSIGNED_INT_8_8_8_8_REV) return 4;
    return n * (type == GL_FLOAT ? 4 : type == GL_UNSIGNED_SHORT || type == GL_HALF_FLOAT_ARB ? 2 : 1);
}

static void show(const char *what, GLint level, GLenum format, GLenum type)
{
    GLint w, h;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, &h);
    memset(out, 0xcd, sizeof(out));
    glGetTexImage(GL_TEXTURE_2D, level, format, type, out);
    if (type == GL_FLOAT)
        for (int k = 0; k < w * h * size_of(format, type) / 4; ++k) {
            float f;
            memcpy(&f, out + 4 * k, 4);
            int v = (int)(f * 65535 + 0.5f);
            memcpy(out + 4 * k, &v, 4);
        }
    unsigned n = (unsigned)(w * h * size_of(format, type)), sum = 2166136261u;
    for (unsigned k = 0; k < n; ++k) sum = (sum ^ out[k]) * 16777619u;
    printf("  %-30s %2dx%-2d %08x %02x%02x%02x%02x %02x%02x%02x%02x end %02x error %x\n", what, w, h, sum, out[0], out[1], out[2], out[3], out[n / 2],
           out[n / 2 + 1], out[n / 2 + 2], out[n / 2 + 3], out[n], glGetError());
}

static void fill(int seed)
{
    for (unsigned k = 0; k < sizeof(in); ++k) in[k] = (unsigned char)(k * 7 + (unsigned)seed * 31 + (k >> 5));
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    static const struct { GLint internal; GLenum format, type; const char *name; } kinds[] = {
        {GL_RGBA8, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, "rgba8 as bgra"},
        {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, "rgba8"},
        {GL_SRGB8_ALPHA8_EXT, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, "srgb"},
        {GL_RGB8, GL_BGRA, GL_UNSIGNED_BYTE, "rgb8 as bgra"},
        {GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT, "rgba16"},
        {GL_LUMINANCE8, GL_LUMINANCE, GL_UNSIGNED_BYTE, "luminance"},
        {GL_ALPHA8, GL_ALPHA, GL_UNSIGNED_BYTE, "alpha"},
        {GL_LUMINANCE8_ALPHA8, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, "luminance and alpha"},
    };
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k) {
        GLenum f = kinds[k].format, y = kinds[k].type;
        GLuint t;
        printf("%s\n", kinds[k].name);
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        fill(1);
        glTexImage2D(GL_TEXTURE_2D, 0, kinds[k].internal, W, H, 0, f, y, in);
        show("first", 0, f, y);
        show("second", 0, f, y);
        show("third", 0, f, y);
        fill(2);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 3, 2, 9, 5, f, y, in);
        show("a part", 0, f, y);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 20);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 3);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, W - 7, H - 4, 7, 4, f, y, in);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        show("a corner from a larger picture", 0, f, y);
        glTexSubImage2D(GL_TEXTURE_2D, 0, W - 2, 0, 4, 4, f, y, in);
        show("a part that does not fit", 0, f, y);
        GLuint b;
        glGenBuffers(1, &b);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, b);
        fill(3);
        glBufferData(GL_PIXEL_UNPACK_BUFFER, sizeof(in), in, GL_STREAM_DRAW);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 8, W, 2, f, y, (const void *)16);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glDeleteBuffers(1, &b);
        show("rows from a buffer", 0, f, y);
        show("as floats", 0, f == GL_BGRA ? GL_RGBA : f, GL_FLOAT);
        fill(4);
        glTexImage2D(GL_TEXTURE_2D, 0, kinds[k].internal, W, H, 0, f, y, in);
        show("all of it again", 0, f, y);
        glTexImage2D(GL_TEXTURE_2D, 0, kinds[k].internal, W / 2, H / 2, 0, f, y, in);
        show("smaller", 0, f, y);
        show("smaller, second", 0, f, y);
        show("smaller, third", 0, f, y);
        glTexImage2D(GL_TEXTURE_2D, 0, kinds[k].internal, W, H, 0, f, y, in);
        for (int r = 0; r < 3; ++r) show("larger", 0, f, y);
        for (int r = 0; r < 70; ++r) {
            fill(r);
            glTexSubImage2D(GL_TEXTURE_2D, 0, r % 20, r % 12, 4, 4, f, y, in);
        }
        show("after 70 parts", 0, f, y);
        if (k < 3) {
            GLuint fb;
            glGenFramebuffersEXT(1, &fb);
            show("before it is drawn to", 0, f, y);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fb);
            glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, t, 0);
            glViewport(0, 0, W, H);
            glClearColor(1, 0, 1, 0);
            glEnable(GL_SCISSOR_TEST);
            glScissor(2, 2, 6, 6);
            glClear(GL_COLOR_BUFFER_BIT);
            show("cleared in part", 0, f, y);
            glScissor(4, 4, 6, 6);
            glClearColor(0, 1, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            glDisable(GL_SCISSOR_TEST);
            show("and again", 0, f, y);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
            glDeleteFramebuffersEXT(1, &fb);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 3, 3, f, y, in);
            show("a part after that", 0, f, y);

            GLuint u;
            glGenTextures(1, &u);
            glGenFramebuffersEXT(1, &fb);
            glBindTexture(GL_TEXTURE_2D, u);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, kinds[k].internal, W, H, 0, f, y, in);
            for (int r = 0; r < 3; ++r) show("another", 0, f, y);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fb);
            glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, t, 0);
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 5, 5, 1, 1, 8, 8);
            show("copied from the first", 0, f, y);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
            glDeleteFramebuffersEXT(1, &fb);
            glDeleteTextures(1, &u);
            glBindTexture(GL_TEXTURE_2D, t);
        }
        glDeleteTextures(1, &t);
    }

    GLuint t;
    printf("levels\n");
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    fill(5);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, in);
    for (int r = 0; r < 3; ++r) show("largest", 0, GL_RGBA, GL_UNSIGNED_BYTE);
    glTexImage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, in + 100);
    glTexImage2D(GL_TEXTURE_2D, 2, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, in + 200);
    for (int r = 0; r < 3; ++r) {
        show("largest", 0, GL_RGBA, GL_UNSIGNED_BYTE);
        show("second level", 1, GL_RGBA, GL_UNSIGNED_BYTE);
        show("third level", 2, GL_RGBA, GL_UNSIGNED_BYTE);
    }
    glTexSubImage2D(GL_TEXTURE_2D, 1, 2, 2, 3, 3, GL_RGBA, GL_UNSIGNED_BYTE, in);
    show("largest", 0, GL_RGBA, GL_UNSIGNED_BYTE);
    show("second level, changed", 1, GL_RGBA, GL_UNSIGNED_BYTE);
    memset(in, 0x40, sizeof(in));
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 16, 16, GL_RGBA, GL_UNSIGNED_BYTE, in);
    glGenerateMipmapEXT(GL_TEXTURE_2D);
    show("second level, made from the first", 1, GL_RGBA, GL_UNSIGNED_BYTE);
    show("third level, made from the first", 2, GL_RGBA, GL_UNSIGNED_BYTE);
    memset(in, 0x80, sizeof(in));
    glTexSubImage2D(GL_TEXTURE_2D, 1, 0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, in);
    show("second level, replaced", 1, GL_RGBA, GL_UNSIGNED_BYTE);
    return 0;
}
