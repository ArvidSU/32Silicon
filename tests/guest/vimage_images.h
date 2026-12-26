#include <Accelerate/Accelerate.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 12, H = 10 };

static vImage_Buffer image(int width, int height, int bytes)
{
    vImage_Buffer b = {calloc((size_t)height, (size_t)(width * bytes + 16)), (vImagePixelCount)height, (vImagePixelCount)width,
                       (size_t)(width * bytes + 16)};
    return b;
}

static vImage_Buffer picture8(int channels)
{
    vImage_Buffer b = image(W, H, channels);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W * channels; ++x) ((unsigned char *)b.data)[y * (int)b.rowBytes + x] = (unsigned char)(17 * y + 5 * x + x * y);
    return b;
}

static vImage_Buffer pictureF(int channels)
{
    vImage_Buffer b = image(W, H, 4 * channels);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W * channels; ++x)
            ((float *)(void *)((char *)b.data + y * (int)b.rowBytes))[x] = (float)((17 * y + 5 * x + x * y) % 256) / 255;
    return b;
}

static void show8(const char *name, vImage_Error error, const vImage_Buffer *b, int channels)
{
    unsigned sum = 0;
    const unsigned char *p = b->data;
    for (int y = 0; y < (int)b->height; ++y)
        for (int x = 0; x < (int)b->width * channels; ++x) sum = sum * 31 + p[y * (int)b->rowBytes + x];
    const unsigned char *m = p + (int)b->height / 2 * (int)b->rowBytes + (int)b->width / 2 * channels;
    printf("%s %d: %08x middle", name, (int)error, sum);
    for (int k = 0; k < channels; ++k) printf(" %d", m[k]);
    printf("\n");
}

static void showF(const char *name, vImage_Error error, const vImage_Buffer *b, int channels)
{
    double sum = 0;
    for (int y = 0; y < (int)b->height; ++y)
        for (int x = 0; x < (int)b->width * channels; ++x) sum += (1 + (x + y) % 7) * ((float *)(void *)((char *)b->data + y * (int)b->rowBytes))[x];
    const float *m = (const float *)(void *)((char *)b->data + (int)b->height / 2 * (int)b->rowBytes) + (int)b->width / 2 * channels;
    printf("%s %d: %.1f middle", name, (int)error, sum);
    for (int k = 0; k < channels; ++k) printf(" %.3f", m[k] + 0.0f);
    printf("\n");
}
