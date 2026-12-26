#include <stdlib.h>

#include "oldcodecs.h"
#include "qt_internal.h"
#include "qt_sorenson.h"

enum { codecBadDataErr = -8969, IMAGE_DESC_SIZE = 86 };

struct qt_sorenson {
    void *decoder;
    int width, height;
    struct qt_image last;
};

int qt_sorenson_available(void) { return s32_oldcodecs() != NULL; }

int qt_sorenson_knows(uint32_t type) { return type == QT_FOURCC('S', 'V', 'Q', '1') || type == QT_FOURCC('S', 'V', 'Q', '3'); }

struct qt_sorenson *qt_sorenson_open(uint32_t type, int width, int height, const uint8_t *desc, uint32_t size)
{
    if (!qt_sorenson_knows(type) || width <= 0 || height <= 0 || !qt_sorenson_available()) return NULL;
    struct qt_sorenson *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    uint32_t skip = desc && size > IMAGE_DESC_SIZE ? IMAGE_DESC_SIZE : size;
    s->width = width;
    s->height = height;
    s->decoder = s32_oldcodecs()->video_open(type, width, height, desc ? desc + skip : NULL, size - skip);
    if (!s->decoder || !qt_image_alloc(&s->last, width, height)) {
        qt_sorenson_close(s);
        return NULL;
    }
    for (size_t k = 0; k < (size_t)s->last.row_bytes * (size_t)height; k += 4) s->last.argb[k] = 255;
    return s;
}

void qt_sorenson_close(struct qt_sorenson *s)
{
    if (!s) return;
    if (s->decoder) s32_oldcodecs()->close(s->decoder);
    qt_image_free(&s->last);
    free(s);
}

static uint8_t pinned(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* Sorenson Video 1 has one colour sample for 4 x 4 pixels; QuickTime doubles them by averaging neighbours, then repeats those */
static int colour(const struct oldcodecs_picture *p, int plane, int x, int y)
{
    const uint8_t *at = p->planes[plane] + (ptrdiff_t)p->row_bytes[plane] * (y >> p->chroma_y) + (x >> p->chroma_x);
    if (p->chroma_x != 2 || p->chroma_y != 2) return *at - 128;
    int right = x & 2 && x + 4 < p->width ? 1 : 0;
    ptrdiff_t down = y & 2 && y + 4 < p->height ? p->row_bytes[plane] : 0;
    return ((at[0] + at[right] + at[down] + at[down + right] + 2) >> 2) - 128;
}

static void draw(struct qt_sorenson *s, const struct oldcodecs_picture *p)
{
    int width = p->width < s->width ? p->width : s->width, height = p->height < s->height ? p->height : s->height;
    int luma = p->full_range ? 65536 : 76309, black = p->full_range ? 0 : 16;
    int rv = p->full_range ? 91881 : 104597, gu = p->full_range ? 22554 : 25675;
    int gv = p->full_range ? 46802 : 53279, bu = p->full_range ? 116130 : 132201;
    for (int y = 0; y < height; ++y) {
        const uint8_t *from = p->planes[0] + (ptrdiff_t)p->row_bytes[0] * y;
        uint8_t *d = s->last.argb + (size_t)s->last.row_bytes * (size_t)y;
        for (int x = 0, u = 0, v = 0; x < width; ++x, d += 4) {
            int l = (from[x] - black) * luma + 32768;
            if (!(x & 1)) {
                u = colour(p, 1, x, y);
                v = colour(p, 2, x, y);
            }
            d[1] = pinned((l + rv * v) >> 16);
            d[2] = pinned((l - gu * u - gv * v) >> 16);
            d[3] = pinned((l + bu * u) >> 16);
        }
    }
}

int32_t qt_sorenson_decode(struct qt_sorenson *s, const uint8_t *data, uint32_t size, struct qt_image *out)
{
    struct oldcodecs_picture picture;
    int got = s32_oldcodecs()->video_decode(s->decoder, data, size, &picture);
    if (got < 0) return codecBadDataErr;
    if (got) draw(s, &picture);
    if (!out) return noErr;
    if (!qt_image_alloc(out, s->width, s->height)) return memFullErr;
    memcpy(out->argb, s->last.argb, (size_t)out->row_bytes * (size_t)s->height);
    return noErr;
}
