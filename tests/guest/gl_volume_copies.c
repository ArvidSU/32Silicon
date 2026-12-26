// sdk: 10.6
// glCopyTexSubImage3D into volumes and arrays, and reading every slice back.
#include "gl_offscreen.h"

static unsigned char volume[4 * 4 * 4 * 4], out[4 * 4 * 4 * 4];

static void slices(GLenum target, int w, int h, int d)
{
    memset(out, 0, sizeof(out));
    glGetTexImage(target, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    for (int z = 0; z < d; ++z) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const unsigned char *p = out + (z * w * h + y * w + x) * 4;
                printf(" %02x%02x", p[0], p[1]);
            }
            printf(" |");
        }
        printf("\n");
    }
    printf("error %x\n", glGetError());
}

static void copy(const char *label, GLenum target, GLint level, int x, int y, int z, int w, int h)
{
    glCopyTexSubImage3D(target, level, x, y, z, 2, 2, w, h);
    printf("%s error %x\n", label, glGetError());
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    glClearColor(1, 0.4f, 0.2f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 4, 4);
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    memset(volume, 7, sizeof(volume));
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 4, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, volume);
    copy("volume", GL_TEXTURE_3D, 0, 1, 1, 2, 3, 3);
    slices(GL_TEXTURE_3D, 4, 4, 4);
    copy("slice 4", GL_TEXTURE_3D, 0, 0, 0, 4, 1, 1);
    copy("too wide", GL_TEXTURE_3D, 0, 2, 0, 0, 3, 1);
    copy("negative", GL_TEXTURE_3D, 0, -1, 0, 0, 1, 1);
    copy("no level", GL_TEXTURE_3D, 1, 0, 0, 0, 1, 1);
    copy("two dimensions", GL_TEXTURE_2D, 0, 0, 0, 0, 1, 1);
    glBindTexture(GL_TEXTURE_2D_ARRAY_EXT, 5);
    glTexImage3D(GL_TEXTURE_2D_ARRAY_EXT, 0, GL_RGBA8, 3, 2, 3, 0, GL_RGBA, GL_UNSIGNED_BYTE, volume);
    copy("array", GL_TEXTURE_2D_ARRAY_EXT, 0, 0, 0, 1, 3, 2);
    slices(GL_TEXTURE_2D_ARRAY_EXT, 3, 2, 3);
    offscreen_close();
    return 0;
}
