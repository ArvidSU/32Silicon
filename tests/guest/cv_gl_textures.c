// sdk: 10.6
// A CoreVideo image becomes a GL texture that a program binds and draws, right side up.
#include <CoreVideo/CoreVideo.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <stdio.h>
#include <string.h>

static unsigned char out[32 * 32 * 4];

static CVPixelBufferRef image(OSType format, unsigned shade)
{
    CVPixelBufferRef buffer = NULL;
    CVPixelBufferCreate(NULL, 16, 8, format, NULL, &buffer);
    if (!buffer) return NULL;
    CVPixelBufferLockBaseAddress(buffer, 0);
    unsigned char *base = CVPixelBufferGetBaseAddress(buffer);
    size_t stride = CVPixelBufferGetBytesPerRow(buffer);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 16; ++x) {
            unsigned char *p = base + y * stride + x * (format == '2vuy' ? 2 : 4);
            unsigned char r = y < 4 ? 0xff : 0, b = y < 4 ? 0 : 0xff, g = shade;
            if (format == kCVPixelFormatType_32ARGB) p[0] = 0xff, p[1] = r, p[2] = g, p[3] = b;
            else if (format == kCVPixelFormatType_32BGRA) p[0] = b, p[1] = g, p[2] = r, p[3] = 0xff;
            else p[0] = 128, p[1] = y < 4 ? 235 : 16;
        }
    CVPixelBufferUnlockBaseAddress(buffer, 0);
    return buffer;
}

static void draw(const char *label, CVOpenGLTextureRef texture)
{
    GLenum target = CVOpenGLTextureGetTarget(texture);
    GLfloat ll[2], lr[2], ur[2], ul[2];
    CVOpenGLTextureGetCleanTexCoords(texture, ll, lr, ur, ul);
    glEnable(target);
    glBindTexture(target, CVOpenGLTextureGetName(texture));
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glClear(GL_COLOR_BUFFER_BIT);
    glBegin(GL_QUADS);
    glTexCoord2fv(ll);
    glVertex2f(0, 0);
    glTexCoord2fv(lr);
    glVertex2f(32, 0);
    glTexCoord2fv(ur);
    glVertex2f(32, 32);
    glTexCoord2fv(ul);
    glVertex2f(0, 32);
    glEnd();
    glDisable(target);
    glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, out);
    const unsigned char *low = out + (4 * 32 + 16) * 4, *high = out + (28 * 32 + 16) * 4;
    printf("%s: named %d size %.0f x %.0f bottom %02x%02x%02x top %02x%02x%02x error %x\n", label,
           CVOpenGLTextureGetName(texture) != 0, lr[0] > ll[0] ? lr[0] - ll[0] : ll[0] - lr[0],
           ul[1] > ll[1] ? ul[1] - ll[1] : ll[1] - ul[1], low[0], low[1], low[2], high[0], high[1], high[2], glGetError());
}

int main(void)
{
    CGLPixelFormatAttribute attributes[] = {kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFAPBuffer, 0};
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

    CVOpenGLTextureCacheRef cache = NULL;
    printf("cache %d\n", CVOpenGLTextureCacheCreate(NULL, NULL, ctx, format, NULL, &cache));
    static const struct {
        const char *name;
        OSType type;
    } types[] = {{"argb", kCVPixelFormatType_32ARGB}, {"bgra", kCVPixelFormatType_32BGRA}, {"2vuy", '2vuy'}};
    for (int k = 0; k < 3; ++k) {
        CVPixelBufferRef frame = image(types[k].type, 0x40);
        CVOpenGLTextureRef texture = NULL;
        CVReturn status = CVOpenGLTextureCacheCreateTextureFromImage(NULL, cache, frame, NULL, &texture);
        printf("%s texture %d rectangle %d\n", types[k].name, status, texture && CVOpenGLTextureGetTarget(texture) == GL_TEXTURE_RECTANGLE_EXT);
        if (texture) draw(types[k].name, texture);
        CVOpenGLTextureRelease(texture);
        CVPixelBufferRelease(frame);
    }

    GLuint bound = 0, mine = 0;
    glGenTextures(1, &mine);
    glBindTexture(GL_TEXTURE_RECTANGLE_EXT, mine);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 5);
    CVPixelBufferRef frames[3] = {image(kCVPixelFormatType_32BGRA, 0x20), image(kCVPixelFormatType_32BGRA, 0x60), image(kCVPixelFormatType_32BGRA, 0xa0)};
    CVOpenGLTextureRef textures[3] = {NULL, NULL, NULL};
    for (int k = 0; k < 3; ++k) CVOpenGLTextureCacheCreateTextureFromImage(NULL, cache, frames[k], NULL, &textures[k]);
    glGetIntegerv(GL_TEXTURE_BINDING_RECTANGLE_EXT, (GLint *)&bound);
    printf("three at once, all different %d\n", CVOpenGLTextureGetName(textures[0]) != CVOpenGLTextureGetName(textures[1]) &&
           CVOpenGLTextureGetName(textures[1]) != CVOpenGLTextureGetName(textures[2]) && CVOpenGLTextureGetName(textures[0]) != mine);
    draw("first", textures[0]);
    draw("third", textures[2]);
    draw("second", textures[1]);
    for (int k = 0; k < 3; ++k) {
        CVOpenGLTextureRelease(textures[k]);
        CVPixelBufferRelease(frames[k]);
    }
    CVOpenGLTextureCacheFlush(cache, 0);
    CVOpenGLTextureCacheRelease(cache);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPBuffer(buffer);
    CGLDestroyPixelFormat(format);
    return 0;
}
