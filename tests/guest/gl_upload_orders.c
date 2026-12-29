// sdk: 10.6
// Rows of any width, in every order of 8 bit channels, sent to a texture and to a part of it.
#include "gl_offscreen.h"
#include <string.h>

enum { W = 37, H = 5 };

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    static const struct { GLenum format, type; int size; const char *name; } kinds[] = {
        {GL_RGBA, GL_UNSIGNED_BYTE, 4, "rgba"},
        {GL_BGRA, GL_UNSIGNED_BYTE, 4, "bgra"},
        {GL_RGBA, GL_UNSIGNED_INT_8_8_8_8_REV, 4, "rgba reversed"},
        {GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, 4, "bgra reversed"},
        {GL_RGBA, GL_UNSIGNED_INT_8_8_8_8, 4, "rgba packed"},
        {GL_BGRA, GL_UNSIGNED_INT_8_8_8_8, 4, "bgra packed"},
        {GL_RGB, GL_UNSIGNED_BYTE, 3, "rgb"},
        {GL_BGR, GL_UNSIGNED_BYTE, 3, "bgr"},
    };
    static const GLint internals[] = {GL_RGBA8, GL_RGB8, GL_SRGB8_ALPHA8_EXT};
    static unsigned char in[W * H * 4 + 1], out[W * H * 4];
    for (unsigned k = 0; k < sizeof(in); ++k) in[k] = (unsigned char)(k * 37 + (k >> 4) + 3);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (unsigned i = 0; i < sizeof(internals) / sizeof(internals[0]); ++i)
        for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k)
            for (int w = 1; w <= W; w += 9) {
                GLuint t;
                glGenTextures(1, &t);
                glBindTexture(GL_TEXTURE_2D, t);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexImage2D(GL_TEXTURE_2D, 0, internals[i], w, H, 0, kinds[k].format, kinds[k].type, in);
                if (w > 2) glTexSubImage2D(GL_TEXTURE_2D, 0, 1, 1, w - 2, H - 2, kinds[k].format, kinds[k].type, in + 1);
                memset(out, 0, sizeof(out));
                glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
                unsigned sum = 2166136261u;
                for (int n = 0; n < w * H * 4; ++n) sum = (sum ^ out[n]) * 16777619u;
                printf("%04x %-14s %2d %08x %02x%02x%02x%02x error %x\n", internals[i], kinds[k].name, w, sum, out[0], out[1], out[2], out[3], glGetError());
                glDeleteTextures(1, &t);
            }
    return 0;
}
