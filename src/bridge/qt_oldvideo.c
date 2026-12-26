#include <stdlib.h>

#include "qt_internal.h"
#include "qd_internal.h"
#include "qt_oldvideo.h"

enum { codecBadDataErr = -8969 };

struct codebook {
    uint8_t rgb[256][4][3];
};

struct qt_old {
    uint32_t type;
    int width, height, depth, across, down;
    uint8_t *pixels;
    uint8_t palette[256][3];
    uint8_t pairs[256][2], quads[256][4], octets[256][8];
    struct codebook *books;
    int nbooks;
};

struct reader {
    const uint8_t *p, *end;
    int failed;
};

static uint32_t take(struct reader *r, int bytes)
{
    if (r->end - r->p < bytes) {
        r->failed = 1;
        r->p = r->end;
        return 0;
    }
    uint32_t v = 0;
    while (bytes--) v = v << 8 | *r->p++;
    return v;
}

static void read_palette(struct qt_old *o, const uint8_t *desc, uint32_t size)
{
    int bits = o->depth > 32 ? o->depth - 32 : o->depth, count = 1 << bits;
    int16_t clut = -1;
    if (size >= 86) memcpy(&clut, desc + 84, 2);
    const uint8_t *table = clut == 0 && size >= 94 ? desc + 86 : NULL;
    uint32_t room = table ? size - 86 : 0;
    if (!table && o->depth > 32) {
        for (int k = 0; k < count; ++k) memset(o->palette[k], 255 - k * 255 / (count - 1), 3);
        return;
    }
    if (!table) {
        uint32_t standard = qd_standard_table(bits);
        table = standard ? qt_handle_data(standard) : NULL;
        room = standard ? s32_handle_size(standard) : 0;
    }
    if (!table) return;
    uint16_t flags, last;
    memcpy(&flags, table + 4, 2);
    memcpy(&last, table + 6, 2);
    for (uint32_t k = 0; k <= last && 8 + 8 * (k + 1) <= room && k < 256; ++k) {
        uint16_t entry[4];
        memcpy(entry, table + 8 + 8 * k, 8);
        uint32_t index = flags & 0x8000 ? k : entry[0] & 255;
        for (int i = 0; i < 3; ++i) o->palette[index][i] = (uint8_t)(entry[i + 1] >> 8);
    }
}

int qt_old_knows(uint32_t type)
{
    return type == QT_FOURCC('r', 'l', 'e', ' ') || type == QT_FOURCC('c', 'v', 'i', 'd') ||
           type == QT_FOURCC('r', 'p', 'z', 'a') || type == QT_FOURCC('s', 'm', 'c', ' ');
}

struct qt_old *qt_old_open(uint32_t type, int width, int height, const uint8_t *desc, uint32_t size)
{
    if (!qt_old_knows(type) || width <= 0 || height <= 0) return NULL;
    struct qt_old *o = calloc(1, sizeof(*o));
    uint16_t depth = 0;
    if (desc && size >= 84) memcpy(&depth, desc + 82, 2);
    o->type = type;
    o->width = width;
    o->height = height;
    o->depth = type == QT_FOURCC('s', 'm', 'c', ' ') ? (depth > 32 ? 40 : 8) : depth ? depth : 24;
    o->across = (width + 31) & ~31;
    o->down = (height + 3) & ~3;
    o->pixels = calloc((size_t)o->across * (size_t)o->down, 4);
    if (!o->pixels) {
        free(o);
        return NULL;
    }
    for (int k = 0; k < o->across * o->down; ++k) o->pixels[4 * k] = 255;
    int bits = o->depth > 32 ? o->depth - 32 : o->depth;
    if (bits <= 8) read_palette(o, desc, size);
    return o;
}

void qt_old_close(struct qt_old *o)
{
    if (!o) return;
    free(o->pixels);
    free(o->books);
    free(o);
}

static uint8_t *pixel(struct qt_old *o, int x, int y) { return o->pixels + 4 * ((size_t)y * (size_t)o->across + (size_t)x); }

static void put_rgb(uint8_t *d, const uint8_t rgb[3])
{
    d[0] = 255;
    memcpy(d + 1, rgb, 3);
}

static void put_555(uint8_t *d, uint32_t v)
{
    d[0] = 255;
    for (int k = 0; k < 3; ++k) {
        uint32_t c = v >> (10 - 5 * k) & 31;
        d[k + 1] = (uint8_t)(c << 3 | c >> 2);
    }
}

static int put_unit(struct qt_old *o, struct reader *r, int x, int y, int bits)
{
    if (bits > 8) {
        uint32_t v = take(r, bits / 8);
        if (r->failed || x >= o->across) return 1;
        uint8_t *d = pixel(o, x, y);
        if (bits == 16) put_555(d, v);
        else {
            d[0] = bits == 32 ? (uint8_t)(v >> 24) : 255;
            d[1] = (uint8_t)(v >> 16);
            d[2] = (uint8_t)(v >> 8);
            d[3] = (uint8_t)v;
        }
        return 1;
    }
    int bytes = bits == 1 ? 2 : 4, count = 8 * bytes / bits;
    uint32_t v = take(r, bytes);
    for (int k = 0; k < count && !r->failed; ++k)
        if (x + k < o->across) put_rgb(pixel(o, x + k, y), o->palette[v >> (8 * bytes - bits * (k + 1)) & ((1u << bits) - 1)]);
    return count;
}

static void repeat_unit(struct qt_old *o, struct reader *r, int x, int y, int bits, int times)
{
    int step = put_unit(o, r, x, y, bits);
    if (r->failed) return;
    for (int k = 1; k < times && x + k * step < o->across; ++k) {
        int n = x + (k + 1) * step <= o->across ? step : o->across - x - k * step;
        memcpy(pixel(o, x + k * step, y), pixel(o, x, y), 4 * (size_t)n);
    }
}

static int32_t decode_rle(struct qt_old *o, struct reader *r)
{
    int bits = o->depth > 32 ? o->depth - 32 : o->depth;
    if (r->end - r->p < 8) return noErr;
    take(r, 4);
    int first = 0, lines = o->height;
    if (take(r, 2) & 8) {
        first = (int)take(r, 2);
        take(r, 2);
        lines = (int)take(r, 2);
        take(r, 2);
    }
    int unit = bits > 8 ? 1 : bits == 1 ? 16 : 32 / bits;
    if (bits == 1) {
        int y = first - 1, x = 0;
        while (r->p < r->end) {
            int skip = (int)take(r, 1);
            int code = (int8_t)take(r, 1);
            if (r->failed) break;
            if (skip & 0x80) {
                ++y;
                x = 0;
                skip &= 0x7f;
            }
            if (!code || y >= first + lines) break;
            x += skip * unit;
            if (y < 0 || y >= o->height) break;
            if (code == -1) continue;
            if (code < 0) {
                repeat_unit(o, r, x, y, bits, -code);
                x += -code * unit;
            } else {
                for (; code; --code) x += put_unit(o, r, x, y, bits);
            }
        }
        return noErr;
    }
    for (int y = first; y < first + lines && y < o->height; ++y) {
        int skip = (int)take(r, 1);
        if (!skip) break;
        int x = (skip - 1) * unit;
        for (;;) {
            int code = (int8_t)take(r, 1);
            if (r->failed) return noErr;
            if (code == -1) break;
            if (!code) {
                x += ((int)take(r, 1) - 1) * unit;
            } else if (code < 0) {
                repeat_unit(o, r, x, y, bits, -code);
                x += -code * unit;
            } else {
                for (; code && !r->failed; --code) x += put_unit(o, r, x, y, bits);
            }
            if (x < 0) return noErr;
        }
    }
    return noErr;
}

struct blocks {
    struct qt_old *o;
    int at, count, wide;
};

static uint8_t *block(const struct blocks *b, int at)
{
    return at >= 0 && at < b->count ? pixel(b->o, at % b->wide * 4, at / b->wide * 4) : NULL;
}

static struct blocks blocks_of(struct qt_old *o)
{
    int wide = (o->width + 3) / 4, tall = (o->height + 3) / 4;
    return (struct blocks){o, 0, wide * tall, wide};
}

static void put_shade(struct blocks *b, int k, const uint8_t rgb[3])
{
    uint8_t *d = block(b, b->at);
    if (d) put_rgb(d + 4 * (k / 4 * b->o->across + k % 4), rgb);
}

static void shade_555(uint8_t rgb[3], uint32_t v)
{
    for (int k = 0; k < 3; ++k) rgb[k] = (uint8_t)((v >> (10 - 5 * k) & 31) << 3);
}

static int32_t decode_rpza(struct qt_old *o, struct reader *r)
{
    struct blocks b = blocks_of(o);
    if (r->end - r->p < 4) return noErr;
    take(r, 4);
    while (b.at < b.count && r->p < r->end) {
        int code = (int)take(r, 1), count = (code & 31) + 1;
        uint8_t shades[4][3];
        uint32_t a = 0;
        if (!(code & 0x80)) {
            a = (uint32_t)code << 8 | take(r, 1);
            code = r->p < r->end && (*r->p & 0x80) ? 0x20 : 0;
            count = 1;
        }
        switch (code & 0xe0) {
        case 0x80:
            b.at += count;
            break;
        case 0xa0:
            shade_555(shades[0], take(r, 2));
            for (; count && b.at < b.count && !r->failed; --count, ++b.at)
                for (int k = 0; k < 16; ++k) put_shade(&b, k, shades[0]);
            break;
        case 0xc0:
        case 0x20:
            if (code & 0x80) a = take(r, 2);
            shade_555(shades[3], a);
            shade_555(shades[0], take(r, 2));
            for (int k = 0; k < 3; ++k) {
                shades[1][k] = (uint8_t)((shades[3][k] + 3 * shades[0][k]) >> 2);
                shades[2][k] = (uint8_t)((3 * shades[3][k] + shades[0][k]) >> 2);
            }
            for (; count && b.at < b.count && !r->failed; --count, ++b.at) {
                uint32_t bits = take(r, 4);
                for (int k = 0; k < 16 && !r->failed; ++k) put_shade(&b, k, shades[bits >> (30 - 2 * k) & 3]);
            }
            break;
        case 0:
            for (int k = 0; k < 16; ++k) {
                if (k) a = take(r, 2);
                shade_555(shades[0], a);
                if (!r->failed) put_shade(&b, k, shades[0]);
            }
            ++b.at;
            break;
        default:
            return codecBadDataErr;
        }
    }
    return noErr;
}

static void copy_block(struct blocks *b, int from)
{
    const uint8_t *s = block(b, from);
    uint8_t *d = block(b, b->at);
    if (s && d)
        for (int y = 0; y < 4; ++y) memcpy(d + 4 * y * b->o->across, s + 4 * y * b->o->across, 16);
    ++b->at;
}

static void put_block(struct blocks *b, const uint8_t index[16])
{
    uint8_t *d = block(b, b->at++);
    for (int k = 0; d && k < 16; ++k) put_rgb(d + 4 * (k / 4 * b->o->across + k % 4), b->o->palette[index[k]]);
}

static int32_t decode_smc(struct qt_old *o, struct reader *r)
{
    struct blocks b = blocks_of(o);
    if (r->end - r->p < 4) return noErr;
    take(r, 4);
    uint8_t pair = 0, quad = 0, octet = 0, index[16];
    while (b.at < b.count && r->p < r->end) {
        int code = (int)take(r, 1), low = (code & 15) + 1, kind = code >> 4;
        if (kind < 8 && (kind & 1)) low = (int)take(r, 1) + 1;
        const uint8_t *colours;
        switch (kind) {
        case 0:
        case 1:
            b.at += low;
            break;
        case 2:
        case 3:
            for (; low; --low) copy_block(&b, b.at - 1);
            break;
        case 4:
        case 5:
            for (low *= 2; low; --low) copy_block(&b, b.at - 2);
            break;
        case 6:
        case 7:
            memset(index, (int)take(r, 1), 16);
            for (; low && !r->failed; --low) put_block(&b, index);
            break;
        case 8:
        case 9:
            if (kind == 8) {
                for (int k = 0; k < 2; ++k) o->pairs[pair][k] = (uint8_t)take(r, 1);
                colours = o->pairs[pair++];
            } else {
                colours = o->pairs[take(r, 1)];
            }
            for (; low && !r->failed; --low) {
                uint32_t bits = take(r, 2);
                for (int k = 0; k < 16; ++k) index[k] = colours[bits >> (15 - k) & 1];
                if (!r->failed) put_block(&b, index);
            }
            break;
        case 10:
        case 11:
            if (kind == 10) {
                for (int k = 0; k < 4; ++k) o->quads[quad][k] = (uint8_t)take(r, 1);
                colours = o->quads[quad++];
            } else {
                colours = o->quads[take(r, 1)];
            }
            for (; low && !r->failed; --low) {
                uint32_t bits = take(r, 4);
                for (int k = 0; k < 16; ++k) index[k] = colours[bits >> (30 - 2 * k) & 3];
                if (!r->failed) put_block(&b, index);
            }
            break;
        case 12:
        case 13:
            if (kind == 12) {
                for (int k = 0; k < 8; ++k) o->octets[octet][k] = (uint8_t)take(r, 1);
                colours = o->octets[octet++];
            } else {
                colours = o->octets[take(r, 1)];
            }
            for (; low && !r->failed; --low) {
                uint32_t p = take(r, 2), q = take(r, 2), s = take(r, 2);
                uint32_t rows[2] = {(p & 0xfff0) << 8 | q >> 4, (s & 0xfff0) << 8 | (p & 15) << 8 | (q & 15) << 4 | (s & 15)};
                for (int k = 0; k < 16; ++k) index[k] = colours[rows[k / 8] >> (21 - 3 * (k % 8)) & 7];
                if (!r->failed) put_block(&b, index);
            }
            break;
        case 14:
            for (; low && !r->failed; --low) {
                for (int k = 0; k < 16; ++k) index[k] = (uint8_t)take(r, 1);
                if (!r->failed) put_block(&b, index);
            }
            break;
        default:
            return codecBadDataErr;
        }
    }
    return noErr;
}

static uint8_t clamped(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void read_codebook(struct codebook *book, struct reader *r, int id)
{
    int grey = id & 4, partial = id & 1;
    uint32_t mask = 0;
    for (int k = 0; k < 256 && r->p < r->end; ++k) {
        if (partial) {
            if (k % 32 == 0) mask = take(r, 4);
            if (!(mask & 0x80000000u >> (k % 32))) continue;
        }
        if (r->end - r->p < (grey ? 4 : 6)) return;
        int y[4], u = 0, v = 0;
        for (int i = 0; i < 4; ++i) y[i] = (int)take(r, 1);
        if (!grey) {
            u = (int8_t)take(r, 1);
            v = (int8_t)take(r, 1);
        }
        for (int i = 0; i < 4; ++i) {
            book->rgb[k][i][0] = clamped(y[i] + 2 * v);
            book->rgb[k][i][1] = clamped(y[i] - (u >> 1) - v);
            book->rgb[k][i][2] = clamped(y[i] + 2 * u);
        }
    }
}

static void put_vectors(struct qt_old *o, const struct codebook *books, struct reader *r, int id, const int box[4])
{
    uint32_t flags = 0;
    int left = 0;
#define NEXT_FLAG() (left ? 0 : (flags = take(r, 4), left = 32), --left, (flags >> left) & 1)
    for (int y = box[0]; y < box[2]; y += 4) {
        for (int x = box[1]; x < box[3]; x += 4) {
            if (r->p >= r->end) return;
            if (id == 0x3100 && !NEXT_FLAG()) continue;
            int fine = id != 0x3200 && NEXT_FLAG();
            uint8_t index[4];
            index[0] = (uint8_t)take(r, 1);
            for (int k = 1; k < 4; ++k) index[k] = fine ? (uint8_t)take(r, 1) : index[0];
            if (r->failed) return;
            for (int k = 0; k < 16; ++k) {
                int px = x + k % 4, py = y + k / 4, quarter = k / 8 * 2 + k % 4 / 2;
                if (px >= o->across || py >= o->down) continue;
                const uint8_t *rgb = fine ? books[0].rgb[index[quarter]][k / 4 % 2 * 2 + k % 2] : books[1].rgb[index[0]][quarter];
                put_rgb(pixel(o, px, py), rgb);
            }
        }
    }
#undef NEXT_FLAG
}

static int32_t decode_cinepak(struct qt_old *o, struct reader *r)
{
    if (r->end - r->p < 10) return noErr;
    uint32_t flags = take(r, 1);
    take(r, 3);
    take(r, 4);
    int strips = (int)take(r, 2), bottom = 0, room = (int)((r->end - r->p) / 12);
    if (strips > room) strips = room;
    if (strips > o->nbooks) {
        o->books = realloc(o->books, sizeof(*o->books) * 2 * (size_t)strips);
        memset(o->books + 2 * o->nbooks, 0, sizeof(*o->books) * 2 * (size_t)(strips - o->nbooks));
        o->nbooks = strips;
    }
    for (int k = 0; k < strips && r->end - r->p >= 12; ++k) {
        struct codebook *books = o->books + 2 * k;
        if (k && !(flags & 1)) memcpy(books, books - 2, 2 * sizeof(*books));
        take(r, 2);
        int size = (int)take(r, 2) - 12, box[4];
        for (int i = 0; i < 4; ++i) box[i] = (int)take(r, 2);
        if (!box[0]) {
            box[0] = bottom;
            box[2] += bottom;
        }
        bottom = box[2];
        if (box[2] > o->down) box[2] = o->down;
        if (box[3] > o->across) box[3] = o->across;
        struct reader strip = {r->p, size >= 0 && r->end - r->p > size ? r->p + size : r->end, 0};
        while (strip.end - strip.p >= 4) {
            int id = (int)take(&strip, 2), length = (int)take(&strip, 2) - 4;
            if (length < 0) break;
            struct reader chunk = {strip.p, strip.end - strip.p > length ? strip.p + length : strip.end, 0};
            if ((id & 0xf800) == 0x2000) read_codebook(&books[id >> 9 & 1], &chunk, id >> 8);
            else if (id >= 0x3000 && id <= 0x3200) put_vectors(o, books, &chunk, id, box);
            strip.p = chunk.end;
        }
        r->p = strip.end;
    }
    return noErr;
}

int32_t qt_old_decode(struct qt_old *o, const uint8_t *data, uint32_t size, struct qt_image *out)
{
    struct reader r = {data, data + (data ? size : 0), 0};
    int32_t err = o->type == QT_FOURCC('r', 'l', 'e', ' ')   ? decode_rle(o, &r)
                  : o->type == QT_FOURCC('r', 'p', 'z', 'a') ? decode_rpza(o, &r)
                  : o->type == QT_FOURCC('s', 'm', 'c', ' ') ? decode_smc(o, &r)
                                                              : decode_cinepak(o, &r);
    if (err || !out) return err;
    if (!qt_image_alloc(out, o->width, o->height)) return memFullErr;
    out->alpha = o->depth == 32;
    for (int y = 0; y < o->height; ++y)
        memcpy(out->argb + (size_t)out->row_bytes * (size_t)y, pixel(o, 0, y), 4 * (size_t)o->width);
    return noErr;
}

static void pack(const struct qt_image *img, int y, int depth, uint8_t *out)
{
    const uint8_t *p = img->argb + (size_t)img->row_bytes * (size_t)y;
    for (int x = 0; x < img->width; ++x, p += 4) {
        if (depth == 16) {
            uint16_t v = (uint16_t)((p[1] >> 3) << 10 | (p[2] >> 3) << 5 | p[3] >> 3);
            out[2 * x] = (uint8_t)(v >> 8);
            out[2 * x + 1] = (uint8_t)v;
        } else {
            memcpy(out + (depth / 8) * x, depth == 32 ? p : p + 1, (size_t)depth / 8);
        }
    }
}

static uint8_t *encode_line(uint8_t *out, const uint8_t *now, const uint8_t *before, int width, size_t unit, int64_t *skipped)
{
#define SAME(a) (before && !memcmp(now + unit * (size_t)(a), before + unit * (size_t)(a), unit))
#define RUNS(a, b) (!memcmp(now + unit * (size_t)(a), now + unit * (size_t)(b), unit))
    int x = 0, first = 1;
    while (x < width) {
        int skip = 0;
        while (x + skip < width && SAME(x + skip)) ++skip;
        if (x + skip == width) {
            *skipped += skip;
            x = width;
            break;
        }
        if (first || skip) {
            for (;;) {
                int n = skip > 254 ? 254 : skip;
                if (!first) *out++ = 0;
                *out++ = (uint8_t)(n + 1);
                first = 0;
                skip -= n;
                x += n;
                *skipped += n;
                if (!skip) break;
            }
        }
        int run = 1;
        while (x + run < width && run < 128 && RUNS(x, x + run)) ++run;
        if (run > 1) {
            *out++ = (uint8_t)-run;
            memcpy(out, now + unit * (size_t)x, unit);
            out += unit;
            x += run;
            continue;
        }
        int n = 1;
        while (x + n < width && n < 127 && !SAME(x + n) && !(x + n + 1 < width && RUNS(x + n, x + n + 1))) ++n;
        *out++ = (uint8_t)n;
        memcpy(out, now + unit * (size_t)x, unit * (size_t)n);
        out += unit * (size_t)n;
        x += n;
    }
    if (first) *out++ = 1;
    *out++ = 0xff;
    return out;
#undef SAME
#undef RUNS
}

int32_t qt_rle_encode(const struct qt_image *img, const struct qt_image *before, int depth, uint8_t **data, uint32_t *size, int *similarity)
{
    size_t unit = (size_t)depth / 8, row = unit * (size_t)img->width;
    if (before && (before->width != img->width || before->height != img->height)) before = NULL;
    uint8_t *lines = malloc(2 * row + 1), *out = malloc(16 + (size_t)img->height * (row * 2 + 8));
    if (!lines || !out) {
        free(lines);
        free(out);
        return memFullErr;
    }
    int top = 0, bottom = img->height;
    int64_t skipped = 0, all = (int64_t)img->width * img->height;
    if (before) {
        for (; top < bottom; ++top) {
            pack(img, top, depth, lines);
            pack(before, top, depth, lines + row);
            if (memcmp(lines, lines + row, row)) break;
        }
        for (; bottom > top; --bottom) {
            pack(img, bottom - 1, depth, lines);
            pack(before, bottom - 1, depth, lines + row);
            if (memcmp(lines, lines + row, row)) break;
        }
    }
    int partial = top > 0 || bottom < img->height;
    skipped = (int64_t)(img->height - (bottom - top)) * img->width;
    uint8_t *p = out + 4;
    qt_put16(p, partial ? 8 : 0);
    p += 2;
    if (partial) {
        qt_put16(p, (uint16_t)top);
        qt_put16(p + 2, 0);
        qt_put16(p + 4, (uint16_t)(bottom - top));
        qt_put16(p + 6, 0);
        p += 8;
    }
    for (int y = top; y < bottom; ++y) {
        pack(img, y, depth, lines);
        if (before) pack(before, y, depth, lines + row);
        p = encode_line(p, lines, before ? lines + row : NULL, img->width, unit, &skipped);
    }
    *p++ = 0;
    *size = (uint32_t)(p - out);
    qt_put32(out, *size);
    free(lines);
    *data = out;
    *similarity = !skipped ? 0 : skipped == all ? 255 : (int)(1 + skipped * 253 / all);
    return noErr;
}
