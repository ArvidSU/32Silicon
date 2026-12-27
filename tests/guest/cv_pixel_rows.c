// sdk: 10.6
// The row sizes of pixel buffers. Old macOS rounds rows up to 32 bytes, current macOS to 64, and programs with frame
// buffers of a fixed size count on the old ones.
#include <CoreVideo/CoreVideo.h>
#include <stdio.h>
#include <string.h>

static const char *name(OSType f)
{
    static char text[8][5];
    static int next;
    char *t = text[next++ % 8];
    if (f < 256) sprintf(t, "%u", (unsigned)f);
    else sprintf(t, "%c%c%c%c", (char)(f >> 24), (char)(f >> 16), (char)(f >> 8), (char)f);
    return t;
}

/* writes a picture, lets go of it, and reads it again */
static int kept(CVPixelBufferRef b, int bytes)
{
    size_t height = CVPixelBufferGetHeight(b), row = CVPixelBufferGetBytesPerRow(b), wide = CVPixelBufferGetWidth(b) * (size_t)bytes;
    CVPixelBufferLockBaseAddress(b, 0);
    unsigned char *at = CVPixelBufferGetBaseAddress(b);
    for (size_t y = 0; y < height; ++y)
        for (size_t x = 0; x < wide; ++x) at[y * row + x] = (unsigned char)(x * 7 + y * 13);
    CVPixelBufferUnlockBaseAddress(b, 0);
    int wrong = 0;
    CVPixelBufferLockBaseAddress(b, kCVPixelBufferLock_ReadOnly);
    at = CVPixelBufferGetBaseAddress(b);
    for (size_t y = 0; y < height; ++y)
        for (size_t x = 0; x < wide; ++x) wrong += at[y * row + x] != (unsigned char)(x * 7 + y * 13);
    CVPixelBufferUnlockBaseAddress(b, kCVPixelBufferLock_ReadOnly);
    return wrong;
}

int main(void)
{
    static const OSType formats[] = {'2vuy', 'yuvs', 'BGRA', 32, 'v210'};
    static const int widths[] = {720, 854, 640, 100, 34, 1280, 1920};
    for (unsigned f = 0; f < sizeof(formats) / sizeof(*formats); ++f) {
        printf("%s:", name(formats[f]));
        for (unsigned w = 0; w < sizeof(widths) / sizeof(*widths); ++w) {
            CVPixelBufferRef b = NULL;
            CVReturn r = CVPixelBufferCreate(NULL, (size_t)widths[w], 48, formats[f], NULL, &b);
            if (r || !b) {
                printf(" error %d", r);
                continue;
            }
            printf(" %lu", CVPixelBufferGetBytesPerRow(b));
            CVPixelBufferRelease(b);
        }
        printf("\n");
    }
    CVPixelBufferRef b = NULL;
    CVPixelBufferCreate(NULL, 720, 480, '2vuy', NULL, &b);
    printf("a frame of 720x480: %lu bytes, %d wrong after a round trip\n", CVPixelBufferGetBytesPerRow(b) * CVPixelBufferGetHeight(b), kept(b, 2));
    CVPixelBufferRelease(b);
    CVPixelBufferCreate(NULL, 34, 20, 'BGRA', NULL, &b);
    printf("34x20: %d wrong after a round trip\n", kept(b, 4));
    CVPixelBufferRelease(b);
    return 0;
}
