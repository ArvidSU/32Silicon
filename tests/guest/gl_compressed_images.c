// sdk: 10.6
// Compressed images: reading them back, and one-dimensional ones, which no format allows.
#include "gl_offscreen.h"

static const unsigned char blocks[32] = {0xff, 0xff, 0, 0, 0x1b, 0x1b, 0x1b, 0x1b, 0x00, 0xf8, 0xe0, 7, 0, 0x55, 0xaa, 0xff,
                                         1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
static unsigned char out[4096];

static void error(const char *label)
{
    printf("%s error %x\n", label, glGetError());
}

static void bytes(const char *label, int n)
{
    printf("%s:", label);
    for (int k = 0; k < n; ++k) printf(" %02x", out[k]);
    printf(" error %x\n", glGetError());
    memset(out, 0xee, 64);
}

static int level(GLenum target, GLint number, GLenum what)
{
    GLint v = -1;
    glGetTexLevelParameteriv(target, number, what, &v);
    return v;
}

static void worst(const char *label, const unsigned char *wanted, int n, int alpha, int limit)
{
    int most = 0;
    for (int k = 0; k < n * 4; ++k) {
        if (k % 4 == 3 && !alpha) continue;
        int d = abs(out[k] - wanted[k]);
        most = d > most ? d : most;
    }
    printf("%s close %d", label, most <= limit);
    if (most > limit) printf(" (%d)", most);
    printf(" error %x\n", glGetError());
}

int main(void)
{
    printf("context %d\n", offscreen_open(32, 32, 0, 0));
    GLuint t[6], buffer;
    GLint listed[17], count = 0;
    memset(listed, 0xee, sizeof(listed));
    glGetIntegerv(GL_NUM_COMPRESSED_TEXTURE_FORMATS_ARB, &count);
    glGetIntegerv(GL_COMPRESSED_TEXTURE_FORMATS_ARB, listed);
    printf("formats %d:", count);
    for (int k = 0; k <= count && k < 17; ++k) printf(" %x", listed[k]);
    printf(" error %x\n", glGetError());
    glGenTextures(6, t);
    memset(out, 0xee, sizeof(out));

    glCompressedTexImage1D(GL_TEXTURE_1D, 0, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 8, 0, 16, blocks);
    error("one dimension");
    glCompressedTexImage1D(GL_TEXTURE_1D, 0, GL_COMPRESSED_RGB, 8, 0, 16, blocks);
    error("one dimension, generic");
    glCompressedTexImage1DARB(GL_TEXTURE_1D, 0, GL_RGBA8, 8, 0, 32, blocks);
    error("one dimension, not compressed");
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, blocks);
    glCompressedTexSubImage1D(GL_TEXTURE_1D, 0, 0, 4, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 8, blocks);
    error("part of one dimension");
    glGetCompressedTexImage(GL_TEXTURE_1D, 0, out);
    bytes("one dimension back", 4);

    glBindTexture(GL_TEXTURE_2D, t[0]);
    glGetCompressedTexImage(GL_TEXTURE_2D, 0, out);
    bytes("nothing yet", 4);
    for (int k = 0; k < 4; ++k)
        glCompressedTexImage2D(GL_TEXTURE_2D, k, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 8 >> k, 8 >> k, 0, k ? 8 : 32, blocks + 8 * k);
    error("levels");
    printf("compressed %d size %d %d\n", level(GL_TEXTURE_2D, 0, GL_TEXTURE_COMPRESSED), level(GL_TEXTURE_2D, 0, GL_TEXTURE_COMPRESSED_IMAGE_SIZE),
           level(GL_TEXTURE_2D, 3, GL_TEXTURE_COMPRESSED_IMAGE_SIZE));
    glGetCompressedTexImage(GL_TEXTURE_2D, 0, out);
    bytes("level 0", 34);
    glGetCompressedTexImageARB(GL_TEXTURE_2D, 2, out);
    bytes("level 2", 10);
    glGetCompressedTexImage(GL_TEXTURE_2D, 3, out);
    bytes("level 3", 10);
    glGetCompressedTexImage(GL_TEXTURE_2D, 4, out);
    bytes("level 4", 2);
    glGetCompressedTexImage(GL_TEXTURE_2D, -1, out);
    error("level -1");
    glGetCompressedTexImage(GL_TEXTURE_2D, 40, out);
    error("level 40");
    glGetCompressedTexImage(GL_TEXTURE_CUBE_MAP, 0, out);
    error("a whole cube");
    glPixelStorei(GL_PACK_ROW_LENGTH, 64);
    glPixelStorei(GL_PACK_SKIP_ROWS, 2);
    glGetCompressedTexImage(GL_TEXTURE_2D, 0, out);
    bytes("pixel store modes do not count", 34);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);

    glGenBuffers(1, &buffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
    glBufferData(GL_PIXEL_PACK_BUFFER, 40, NULL, GL_STREAM_READ);
    glGetCompressedTexImage(GL_TEXTURE_2D, 0, (void *)16);
    error("past the end of a buffer");
    glGetCompressedTexImage(GL_TEXTURE_2D, 0, (void *)4);
    glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 4, 32, out);
    bytes("into a buffer", 34);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 4, 4, 4, 4, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 8, blocks);
    glGetCompressedTexImage(GL_TEXTURE_2D, 0, out);
    bytes("changed", 34);

    glBindTexture(GL_TEXTURE_2D, t[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGetCompressedTexImage(GL_TEXTURE_2D, 0, out);
    bytes("not compressed", 4);

    glBindTexture(GL_TEXTURE_CUBE_MAP, t[2]);
    for (int k = 0; k < 6; ++k)
        glCompressedTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + k, 0, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 4, 4, 0, 8, blocks + 3 * k);
    glGetCompressedTexImage(GL_TEXTURE_CUBE_MAP_NEGATIVE_Y, 0, out);
    bytes("a face", 10);
    glBindTexture(GL_TEXTURE_2D_ARRAY_EXT, t[3]);
    glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY_EXT, 0, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 4, 4, 3, 0, 24, blocks);
    glGetCompressedTexImage(GL_TEXTURE_2D_ARRAY_EXT, 0, out);
    bytes("an array", 26);

    static unsigned char image[16 * 16 * 4];
    for (int k = 0; k < 256; ++k) {
        image[4 * k] = (unsigned char)(k % 16 * 16);
        image[4 * k + 1] = (unsigned char)(k % 16 * 8 + 40);
        image[4 * k + 2] = 128;
        image[4 * k + 3] = (unsigned char)(255 - k / 16 * 17);
    }
    static const GLenum formats[] = {GL_COMPRESSED_RGB_S3TC_DXT1_EXT, GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT};
    glBindTexture(GL_TEXTURE_2D, t[4]);
    for (int k = 0; k < 3; ++k) {
        glTexImage2D(GL_TEXTURE_2D, 0, formats[k], 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
        printf("format %x compressed %d size %d", level(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT), level(GL_TEXTURE_2D, 0, GL_TEXTURE_COMPRESSED),
               level(GL_TEXTURE_2D, 0, GL_TEXTURE_COMPRESSED_IMAGE_SIZE));
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        worst("", image, 256, k > 0, 16);
        static unsigned char saved[256];
        glGetCompressedTexImage(GL_TEXTURE_2D, 0, saved);
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, formats[k], 16, 16, 0, k ? 256 : 128, saved);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        worst("loaded again", image, 256, k > 0, 16);
    }
    static unsigned char cut[8 * 8 * 4];
    for (int k = 0; k < 64; ++k) {
        cut[4 * k] = 200;
        cut[4 * k + 3] = k % 8 < 3 ? 0 : 255;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, cut);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    printf("one bit of alpha %d and %d red %d error %x\n", out[3], out[15], out[12] > 190 && out[12] < 210, glGetError());
    offscreen_close();
    return 0;
}
