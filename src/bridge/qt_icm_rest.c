#include <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>

#include "cf.h"
#include "qd_internal.h"
#include "qt_rest.h"

enum {
    IMAGE_DESC_SIZE = 86,
    RAW = QT_FOURCC('r', 'a', 'w', ' '),
    TWO_VUY = QT_FOURCC('2', 'v', 'u', 'y'),
    YUV2 = QT_FOURCC('y', 'u', 'v', '2'),
    cDepthErrValue = -157,
    reallocPixFlag = 1 << 20,
    PF_INDEXED = 16,
    PF_QD = 32,
    PF_MONO = 64,
    PF_ALPHA = 128,
    kICMGetChainUltimateParent = 0,
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static uint32_t rd32(uint32_t a) { return gr32(a); }
static int16_t rd16(uint32_t a) { return (int16_t)gr16(a); }

static int desc_ok(uint32_t desc) { return desc && gr32(desc) && s32_handle_size(desc) >= IMAGE_DESC_SIZE; }

static uint32_t desc_data_size(uint32_t desc) { return rd32(gr32(desc) + 44); }

static int32_t decode(uint32_t desc, uint32_t data, uint32_t size, struct qt_image *out)
{
    if (!desc_ok(desc) || !data) return paramErr;
    return qt_decode_frame(desc, g2h(data), size ? size : desc_data_size(desc), out);
}

BRIDGE(b_ConvertImage)
{
    uint32_t src = A(c, 0), data = A(c, 1), ctab = A(c, 3), dst = A(c, 8), out = A(c, 9);
    int depth = (int16_t)A(c, 2);
    uint32_t quality = A(c, 5), type = A(c, 6), codec = A(c, 7);
    if (!desc_ok(src) || !dst || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!type && codec) {
        uint32_t cd = gcalloc(1, 20);
        uint32_t args[5] = {codec, cd, 0, 0, 0};
        qt_toolbox("_GetComponentInfo", args, 5);
        type = gr32(cd + 4);
        gfree(cd);
    }
    struct qt_image img;
    int32_t err = decode(src, data, 0, &img);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    if (!depth) depth = rd16(gr32(src) + 82);
    uint8_t *bytes = NULL;
    uint32_t size = 0;
    int sync = 1;
    err = qt_encode_image(type ? type : RAW, &img, depth, quality, 0, NULL, 1, &bytes, &size, dst, &sync, 0);
    qt_image_free(&img);
    if (!err) {
        memcpy(g2h(out), bytes, size);
        if (ctab && depth <= 8) {
            uint32_t args[2] = {dst, ctab};
            qt_toolbox("_SetImageDescriptionCTable", args, 2);
        }
    }
    free(bytes);
    R32(c, (uint32_t)err);
}

BRIDGE(b_TrimImage)
{
    uint32_t desc = A(c, 0), in = A(c, 1), out = A(c, 4), rect = A(c, 7);
    uint32_t in_size = A(c, 2), out_size = A(c, 5);
    if (!desc_ok(desc) || !in || !out || !rect) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct qt_image img;
    int32_t err = decode(desc, in, in_size, &img);
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    int16_t r[4];
    for (int k = 0; k < 4; ++k) r[k] = (int16_t)gr16(rect + 2 * (uint32_t)k);
    if (r[0] < 0) r[0] = 0;
    if (r[1] < 0) r[1] = 0;
    if (r[2] > img.height) r[2] = (int16_t)img.height;
    if (r[3] > img.width) r[3] = (int16_t)img.width;
    int w = r[3] - r[1], h = r[2] - r[0];
    if (w <= 0 || h <= 0) {
        qt_image_free(&img);
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct qt_image part;
    qt_image_alloc(&part, w, h);
    for (int y = 0; y < h; ++y)
        memcpy(part.argb + (size_t)y * (size_t)part.row_bytes,
               img.argb + (size_t)(y + r[0]) * (size_t)img.row_bytes + 4 * (size_t)r[1], 4 * (size_t)w);
    part.alpha = img.alpha;
    qt_image_free(&img);
    uint32_t d = gr32(desc), type = rd32(d + 4), quality = rd32(d + 28);
    int depth = rd16(d + 82);
    uint8_t *bytes = NULL;
    uint32_t size = 0;
    int sync = 1;
    uint32_t scratch = s32_handle_new(0, 0);
    err = qt_encode_image(type, &part, depth, quality, 0, NULL, 1, &bytes, &size, scratch, &sync, 0);
    qt_image_free(&part);
    if (!err && size > out_size) err = codecSpoolErr;
    if (!err) {
        memcpy(g2h(out), bytes, size);
        uint32_t nd = gr32(desc);
        gw16(nd + 32, (uint16_t)w);
        gw16(nd + 34, (uint16_t)h);
        gw32(nd + 44, size);
        int16_t z[4] = {0, 0, (int16_t)h, (int16_t)w};
        for (int k = 0; k < 4; ++k) gw16(rect + 2 * (uint32_t)k, (uint16_t)z[k]);
    }
    s32_handle_dispose(scratch);
    free(bytes);
    R32(c, (uint32_t)err);
}

static int region_image(uint32_t pixmap, const int16_t r[4], struct qt_image *out)
{
    struct qt_pixels src;
    if (!qt_pixmap_pixels(pixmap, &src)) return 0;
    int w = r[3] - r[1], h = r[2] - r[0];
    if (w <= 0 || h <= 0 || !qt_image_alloc(out, w, h)) return 0;
    struct qt_pixels to;
    qt_image_view(out, &to);
    qt_copy_pixels(&src, r, &to, to.bounds, 0, 0);
    return 1;
}

BRIDGE(b_GetSimilarity)
{
    uint32_t pixmap = A(c, 0), rect = A(c, 1), desc = A(c, 2), data = A(c, 3), out = A(c, 4);
    struct qt_image img, ref;
    int32_t err = decode(desc, data, 0, &img);
    if (err || !out) {
        if (!err) qt_image_free(&img);
        if (out) gw32(out, 0);
        R32(c, (uint32_t)(err ? err : paramErr));
        return;
    }
    struct qt_pixels src;
    int16_t r[4] = {0, 0, (int16_t)img.height, (int16_t)img.width};
    if (rect) {
        for (int k = 0; k < 4; ++k) r[k] = (int16_t)gr16(rect + 2 * (uint32_t)k);
    } else if (qt_pixmap_pixels(pixmap, &src)) {
        memcpy(r, src.bounds, sizeof(r));
    }
    if (!region_image(pixmap, r, &ref)) {
        qt_image_free(&img);
        gw32(out, 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    int w = ref.width < img.width ? ref.width : img.width, h = ref.height < img.height ? ref.height : img.height;
    double total = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 1; k < 4; ++k)
                total += abs(ref.argb[(size_t)y * (size_t)ref.row_bytes + 4 * (size_t)x + (size_t)k] -
                             img.argb[(size_t)y * (size_t)img.row_bytes + 4 * (size_t)x + (size_t)k]);
    double mean = w && h ? total / (3.0 * w * h * 255.0) : 1;
    gw32(out, (uint32_t)lround((1 - mean) * 65536.0));
    qt_image_free(&img);
    qt_image_free(&ref);
    R32(c, noErr);
}

struct compressed_pixmap {
    uint32_t pixmap, desc, data, size;
    uint8_t data_proc[8], progress[8];
    struct compressed_pixmap *next;
};

static struct compressed_pixmap *compressed;

static struct compressed_pixmap *compressed_of(uint32_t pixmap)
{
    for (struct compressed_pixmap *p = compressed; p; p = p->next)
        if (p->pixmap == pixmap) return p;
    return NULL;
}

void qt_compressed_pixmap_set(uint32_t pixmap, uint32_t desc, uint32_t data, uint32_t size)
{
    pthread_mutex_lock(&lock);
    struct compressed_pixmap *p = compressed_of(pixmap);
    if (!p) {
        p = calloc(1, sizeof(*p));
        p->pixmap = pixmap;
        p->next = compressed;
        compressed = p;
    }
    p->desc = desc;
    p->data = data;
    p->size = size;
    pthread_mutex_unlock(&lock);
}

void qt_compressed_pixmap_clear(uint32_t pixmap)
{
    pthread_mutex_lock(&lock);
    for (struct compressed_pixmap **p = &compressed; *p; p = &(*p)->next) {
        if ((*p)->pixmap != pixmap) continue;
        struct compressed_pixmap *dead = *p;
        *p = dead->next;
        free(dead);
        break;
    }
    pthread_mutex_unlock(&lock);
}

BRIDGE(b_SetCompressedPixMapInfo)
{
    uint32_t pm = A(c, 0);
    if (!pm || !desc_ok(A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    struct compressed_pixmap *p = compressed_of(pm);
    if (!p) {
        p = calloc(1, sizeof(*p));
        p->pixmap = pm;
        p->next = compressed;
        compressed = p;
    }
    p->desc = A(c, 1);
    p->data = A(c, 2);
    p->size = A(c, 3);
    memset(p->data_proc, 0, 8);
    memset(p->progress, 0, 8);
    if (A(c, 4)) memcpy(p->data_proc, g2h(A(c, 4)), 8);
    if (A(c, 5)) memcpy(p->progress, g2h(A(c, 5)), 8);
    pthread_mutex_unlock(&lock);
    uint32_t d = gr32(A(c, 1));
    gw32(pm, A(c, 2));
    gw16(pm + 4, 0x8000);
    gw32(pm + 6, 0);
    gw16(pm + 10, gr16(d + 34));
    gw16(pm + 12, gr16(d + 32));
    gw16(pm + 16, 0xffff);
    gw16(pm + 32, gr16(d + 82));
    R32(c, noErr);
}

BRIDGE(b_GetCompressedPixMapInfo)
{
    pthread_mutex_lock(&lock);
    struct compressed_pixmap *p = A(c, 0) ? compressed_of(A(c, 0)) : NULL;
    struct compressed_pixmap copy;
    if (p) copy = *p;
    pthread_mutex_unlock(&lock);
    if (!p) {
        for (int k = 1; k <= 3; ++k) qt_clear32(A(c, k));
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (A(c, 1)) gw32(A(c, 1), copy.desc);
    if (A(c, 2)) gw32(A(c, 2), copy.data);
    if (A(c, 3)) gw32(A(c, 3), copy.size);
    if (A(c, 4)) memcpy(g2h(A(c, 4)), copy.data_proc, 8);
    if (A(c, 5)) memcpy(g2h(A(c, 5)), copy.progress, 8);
    R32(c, noErr);
}

static uint32_t temp_handle(uint32_t pointer)
{
    uint32_t h = gcalloc(1, 8);
    gw32(h, pointer);
    return h;
}

static int16_t depth_for_format(uint32_t format);

BRIDGE(b_MakeImageDescriptionForPixMap)
{
    uint32_t pmh = A(c, 0), out = A(c, 1);
    struct qt_pixels px;
    if (out) gw32(out, 0);
    if (!out || !qt_pixmap_pixels(pmh, &px)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t pm = gr32(pmh);
    int bits = qd_format_bits(px.format);
    int qd = px.format == k32ARGBPixelFormat || px.format == k16BE555PixelFormat || px.format == k24RGBPixelFormat || bits <= 8;
    uint32_t desc = s32_handle_new(IMAGE_DESC_SIZE, 1);
    uint32_t d = gr32(desc);
    gw32(d, IMAGE_DESC_SIZE);
    gw32(d + 4, qd ? RAW : px.format);
    gw16(d + 14, 1);
    gw32(d + 28, 0x200);
    gw16(d + 32, (uint16_t)(px.bounds[3] - px.bounds[1]));
    gw16(d + 34, (uint16_t)(px.bounds[2] - px.bounds[0]));
    uint32_t hres = gr32(pm + 22), vres = gr32(pm + 26);
    gw32(d + 36, hres ? hres : 72u << 16);
    gw32(d + 40, vres ? vres : 72u << 16);
    gw16(d + 48, 1);
    int16_t depth = qd ? (int16_t)(bits ? bits : 32) : depth_for_format(px.format);
    gw16(d + 82, (uint16_t)depth);
    gw16(d + 84, (uint16_t)(qd && bits <= 8 && px.ctab ? 0 : -1));
    if (qd && bits <= 8 && px.ctab) {
        uint32_t args[2] = {desc, px.ctab};
        qt_toolbox("_SetImageDescriptionCTable", args, 2);
        gw16(gr32(desc) + 84, 0);
    }
    uint8_t row[4];
    qt_put32(row, (uint32_t)px.row_bytes);
    const uint32_t add[] = {desc, qt_handle_from(row, sizeof(row)), QT_FOURCC('r', 'o', 'w', 'b')};
    qt_toolbox("_AddImageDescriptionExtension", add, 3);
    s32_handle_dispose(add[1]);
    gw32(gr32(desc) + 44, (uint32_t)px.row_bytes * (uint32_t)(px.bounds[2] - px.bounds[0]));
    gw32(out, desc);
    R32(c, noErr);
}

BRIDGE(b_NewImageGWorld)
{
    uint32_t out = A(c, 0), desc = A(c, 1), flags = A(c, 2);
    if (out) gw32(out, 0);
    if (!out || !desc_ok(desc)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t d = gr32(desc);
    int depth = rd16(d + 82);
    int16_t r[4] = {0, 0, rd16(d + 34), rd16(d + 32)};
    uint32_t format = k32ARGBPixelFormat, ctab = 0;
    if (depth == 34 || depth == 36 || depth == 40) {
        format = k8IndexedGrayPixelFormat;
    } else if (depth > 0 && depth <= 8) {
        format = depth == 8 ? k8IndexedPixelFormat : (uint32_t)depth;
        uint32_t cell = qt_guest_cell();
        gw32(cell, 0);
        uint32_t args[2] = {desc, cell};
        if (!qt_toolbox("_GetImageDescriptionCTable", args, 2)) ctab = gr32(cell);
    } else if (depth == 16) {
        format = k16BE555PixelFormat;
    }
    uint32_t rect = gcalloc(1, 8);
    for (int k = 0; k < 4; ++k) gw16(rect + 2 * (uint32_t)k, (uint16_t)r[k]);
    uint32_t args[6] = {out, format, rect, ctab, 0, flags};
    int32_t err = (int16_t)qt_toolbox("_QTNewGWorld", args, 6);
    if (err && format != k32ARGBPixelFormat && format != k8IndexedGrayPixelFormat) {
        args[1] = k8IndexedPixelFormat;
        err = (int16_t)qt_toolbox("_QTNewGWorld", args, 6);
    }
    gfree(rect);
    if (ctab) s32_handle_dispose(ctab);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTGetFileNameExtension)
{
    const uint8_t *name = AP(c, 0);
    uint32_t out = A(c, 2);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw32(out, 0);
    if (!name) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int n = name[0], dot = -1;
    for (int k = 1; k <= n; ++k)
        if (name[k] == '.') dot = k;
    if (dot > 0 && n - dot <= 4 && !A(c, 1)) {
        uint8_t ext[4] = {' ', ' ', ' ', ' '};
        for (int k = 0; dot + 1 + k <= n; ++k) ext[k] = (uint8_t)toupper(name[dot + 1 + k]);
        gw32(out, qt_be32(ext));
    }
    R32(c, noErr);
}

static void square_to_quad(const double q[8], double m[3][3])
{
    double x0 = q[0], y0 = q[1], x1 = q[2], y1 = q[3], x2 = q[4], y2 = q[5], x3 = q[6], y3 = q[7];
    double sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
    double dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2;
    double det = dx1 * dy2 - dx2 * dy1;
    double a, b, cc, d, e, f, g, h;
    if (fabs(sx) < 1e-12 && fabs(sy) < 1e-12) {
        a = x1 - x0;
        b = y1 - y0;
        cc = x2 - x1;
        d = y2 - y1;
        g = h = 0;
    } else {
        int flat = fabs(det) < 1e-12;
        g = flat ? 0 : (sx * dy2 - dx2 * sy) / det;
        h = flat ? 0 : (dx1 * sy - sx * dy1) / det;
        a = x1 - x0 + g * x1;
        b = y1 - y0 + g * y1;
        cc = x3 - x0 + h * x3;
        d = y3 - y0 + h * y3;
    }
    e = x0;
    f = y0;
    m[0][0] = a, m[0][1] = b, m[0][2] = g;
    m[1][0] = cc, m[1][1] = d, m[1][2] = h;
    m[2][0] = e, m[2][1] = f, m[2][2] = 1;
}

static int invert3(double m[3][3], double out[3][3])
{
    double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                 m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (fabs(det) < 1e-15) return 0;
    out[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det;
    out[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det;
    out[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det;
    out[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) / det;
    out[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det;
    out[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det;
    out[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det;
    out[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det;
    out[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det;
    return 1;
}

static int32_t saturate(double v)
{
    if (v > 2147483647.0) return 0x7FFFFFFF;
    if (v < -2147483648.0) return (int32_t)0x80000000;
    return (int32_t)llround(v);
}

BRIDGE(b_QuadToQuadMatrix)
{
    uint32_t src = A(c, 0), dst = A(c, 1), out = A(c, 2);
    if (!src || !dst || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    double s[8], d[8];
    for (int k = 0; k < 8; ++k) {
        s[k] = (int32_t)gr32(src + 4 * (uint32_t)k) / 65536.0;
        d[k] = (int32_t)gr32(dst + 4 * (uint32_t)k) / 65536.0;
    }
    double ms[3][3], md[3][3], inv[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, m[3][3];
    square_to_quad(s, ms);
    square_to_quad(d, md);
    invert3(ms, inv);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) m[i][j] = inv[i][0] * md[0][j] + inv[i][1] * md[1][j] + inv[i][2] * md[2][j];
    if (fabs(m[2][2]) > 1e-15)
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) m[i][j] /= m[2][2];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            gw32(out + 12 * (uint32_t)i + 4 * (uint32_t)j, (uint32_t)saturate(m[i][j] * (j == 2 ? 1073741824.0 : 65536.0)));
    R32(c, noErr);
}

struct pixel_format {
    uint32_t format;
    uint8_t info[100];
    struct pixel_format *next;
};

static struct pixel_format *custom_formats;

static void put16le(uint8_t *p, int16_t v) { memcpy(p, &v, 2); }

static int known_format(uint32_t format, uint8_t info[100])
{
    memset(info, 0, 100);
    uint32_t flags = 0;
    int bits = 0, cmp_count = 0, cmp_size = 0, hsub = 1;
    switch (format) {
    case 1:
    case 2:
    case 4:
    case 8:
        bits = (int)format;
        flags = PF_INDEXED | PF_QD;
        cmp_count = 1;
        cmp_size = bits;
        break;
    case 0x21:
    case 0x22:
    case 0x24:
    case 0x28:
        bits = (int)(format & 0xF);
        flags = PF_INDEXED | PF_QD | PF_MONO;
        cmp_count = 1;
        cmp_size = bits;
        break;
    case k16BE555PixelFormat:
        bits = 16;
        flags = PF_QD;
        cmp_count = 3;
        cmp_size = 5;
        break;
    case k32ARGBPixelFormat:
        bits = 32;
        flags = PF_QD | PF_ALPHA;
        cmp_count = 4;
        cmp_size = 8;
        break;
    case k32BGRAPixelFormat:
    case k32RGBAPixelFormat:
        bits = 32;
        flags = PF_ALPHA;
        cmp_count = 4;
        cmp_size = 8;
        break;
    case k24RGBPixelFormat:
        bits = 24;
        cmp_count = 3;
        cmp_size = 8;
        break;
    case k2vuyPixelFormat:
    case kYUVSPixelFormat:
        bits = 16;
        hsub = 2;
        cmp_count = 3;
        cmp_size = 8;
        break;
    default:
        return 0;
    }
    uint32_t size = 100;
    memcpy(info, &size, 4);
    memcpy(info + 4, &flags, 4);
    put16le(info + 8, (int16_t)bits);
    put16le(info + 40, (int16_t)hsub);
    put16le(info + 68, 1);
    put16le(info + 96, (int16_t)cmp_count);
    put16le(info + 98, (int16_t)cmp_size);
    return 1;
}

static int format_info(uint32_t format, uint8_t info[100])
{
    if (known_format(format, info)) return 1;
    pthread_mutex_lock(&lock);
    for (struct pixel_format *p = custom_formats; p; p = p->next) {
        if (p->format != format) continue;
        memcpy(info, p->info, 100);
        pthread_mutex_unlock(&lock);
        return 1;
    }
    pthread_mutex_unlock(&lock);
    return 0;
}

BRIDGE(b_ICMGetPixelFormatInfo)
{
    uint32_t out = A(c, 1);
    uint8_t info[100];
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!format_info(A(c, 0), info)) {
        R32(c, (uint32_t)cDepthErrValue);
        return;
    }
    uint32_t size = gr32(out);
    if (size > 100) size = 100;
    memcpy(info, &size, 4);
    if (size > 4) memcpy(g2h(out + 4), info + 4, size - 4);
    gw32(out, size);
    R32(c, noErr);
}

BRIDGE(b_ICMSetPixelFormatInfo)
{
    uint32_t in = A(c, 1);
    uint8_t info[100];
    if (!in || format_info(A(c, 0), info)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct pixel_format *p = calloc(1, sizeof(*p));
    p->format = A(c, 0);
    uint32_t size = gr32(in);
    if (size > 100) size = 100;
    memcpy(p->info, g2h(in), size);
    pthread_mutex_lock(&lock);
    p->next = custom_formats;
    custom_formats = p;
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

static int16_t depth_for_format(uint32_t format)
{
    uint8_t info[100];
    if (!format_info(format, info)) return 0;
    uint32_t flags;
    int16_t bits;
    memcpy(&flags, info + 4, 4);
    memcpy(&bits, info + 8, 2);
    if (flags & PF_ALPHA) return 32;
    if ((flags & PF_MONO) && bits >= 8) return 40;
    if (flags & PF_MONO) return (int16_t)(32 + bits);
    if (flags & PF_INDEXED) return bits;
    if (format == k16BE555PixelFormat) return 16;
    return 24;
}

BRIDGE(b_QTGetPixelFormatDepthForImageDescription) { R32(c, (uint32_t)(int32_t)depth_for_format(A(c, 0))); }

BRIDGE(b_QTUpdateGWorld)
{
    uint32_t gw_at = A(c, 0), format = A(c, 1);
    int bits = qd_format_bits(format);
    int qd_depth = !format || format == k32ARGBPixelFormat || format == k16BE555PixelFormat || format == k8IndexedPixelFormat ||
                   format <= 8;
    if (!gw_at || !gr32(gw_at) || !qd_depth) {
        uint32_t old = gw_at ? gr32(gw_at) : 0;
        if (old) qt_toolbox("_DisposeGWorld", &old, 1);
        uint32_t args[6] = {gw_at, format, A(c, 2), A(c, 3), A(c, 4), A(c, 5) & ~(1u << 0)};
        int32_t err = gw_at ? (int16_t)qt_toolbox("_QTNewGWorld", args, 6) : paramErr;
        R32(c, err ? (uint32_t)(int32_t)err : reallocPixFlag);
        return;
    }
    uint32_t args[6] = {gw_at, (uint32_t)bits, A(c, 2), A(c, 3), A(c, 4), A(c, 5)};
    R32(c, (uint32_t)qt_toolbox("_UpdateGWorld", args, 6));
}

BRIDGE(b_StdPix)
{
    uint32_t src = A(c, 0), src_rect = A(c, 1), matrix = A(c, 2), mask = A(c, 4);
    int mode = (int16_t)A(c, 3);
    if (!src) return;
    pthread_mutex_lock(&lock);
    struct compressed_pixmap *p = compressed_of(src);
    struct compressed_pixmap copy;
    if (p) copy = *p;
    pthread_mutex_unlock(&lock);
    struct qt_image img;
    int have = 0;
    struct qt_pixels view;
    uint32_t handle = 0;
    if (p) {
        have = !decode(copy.desc, copy.data, copy.size, &img);
        if (!have) return;
        qt_image_view(&img, &view);
    } else {
        handle = temp_handle(src);
        if (!qt_pixmap_pixels(handle, &view)) {
            gfree(handle);
            return;
        }
    }
    int16_t sr[4];
    if (src_rect) {
        for (int k = 0; k < 4; ++k) sr[k] = (int16_t)gr16(src_rect + 2 * (uint32_t)k);
    } else {
        memcpy(sr, view.bounds, sizeof(sr));
    }
    int16_t dr[4];
    memcpy(dr, sr, sizeof(dr));
    if (matrix) {
        int32_t m[9];
        for (int k = 0; k < 9; ++k) m[k] = (int32_t)gr32(matrix + 4 * (uint32_t)k);
        int32_t box[4] = {sr[1] * 65536, sr[0] * 65536, sr[3] * 65536, sr[2] * 65536}, out[4];
        qt_matrix_transform_rect(m, box, out);
        dr[0] = (int16_t)(out[1] >> 16);
        dr[1] = (int16_t)(out[0] >> 16);
        dr[2] = (int16_t)(out[3] >> 16);
        dr[3] = (int16_t)(out[2] >> 16);
    }
    struct qt_pixels dst;
    uint32_t port = qt_current_port();
    if (qt_port_pixels(port, &dst)) {
        qt_copy_pixels(&view, sr, &dst, dr, mode & ~0x80, mask);
        qt_port_drawn(port, dr);
    }
    if (have) qt_image_free(&img);
    if (handle) gfree(handle);
}

BRIDGE(b_MakeImageDescriptionForEffect)
{
    static const uint8_t effect[] = {0, 0, 0, 12, 'i', 'd', 'f', 'm', 'f', 'x', 'a', 't', 0, 0, 0, 0};
    uint32_t slot = A(c, 1), size = IMAGE_DESC_SIZE + sizeof(effect);
    if (!slot) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (!gr32(slot)) gw32(slot, s32_handle_new(0, 0));
    if (s32_handle_resize(gr32(slot), size)) {
        R32(c, (uint32_t)memFullErr);
        return;
    }
    uint32_t d = gr32(gr32(slot));
    memset(g2h(d), 0, IMAGE_DESC_SIZE);
    gw32(d, size);
    gw32(d + 4, A(c, 0));
    gw32(d + 36, 72 << 16);
    gw32(d + 40, 72 << 16);
    gw16(d + 48, 1);
    gw16(d + 82, 24);
    gw16(d + 84, 0xffff);
    memcpy(g2h(d + IMAGE_DESC_SIZE), effect, sizeof(effect));
    R32(c, noErr);
}

BRIDGE(b_CodecManagerVersion)
{
    if (A(c, 0)) gw32(A(c, 0), 0x15);
    R32(c, A(c, 0) ? noErr : (uint32_t)paramErr);
}

struct field_sequence {
    struct qt_object o;
    uint32_t type;
    int width, height, depth;
    uint32_t desc;
};

static void destroy_field(void *self)
{
    struct field_sequence *f = self;
    if (f->desc) s32_handle_dispose(f->desc);
}

static int field_codec(uint32_t desc)
{
    uint32_t type = rd32(gr32(desc) + 4);
    return type == RAW || type == TWO_VUY || type == YUV2;
}

BRIDGE(b_ImageFieldSequenceBegin)
{
    uint32_t out = A(c, 0), d1 = A(c, 1), d2 = A(c, 2), dout = A(c, 3);
    if (out) gw32(out, 0);
    if (!out || !desc_ok(d1) || (d2 && !desc_ok(d2))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t p1 = gr32(d1);
    if (!field_codec(d1) || (d2 && (!field_codec(d2) || rd32(gr32(d2) + 4) != rd32(p1 + 4) ||
                                    rd16(gr32(d2) + 32) != rd16(p1 + 32) || rd16(gr32(d2) + 34) != rd16(p1 + 34)))) {
        R32(c, (uint32_t)codecUnimpErr);
        return;
    }
    struct field_sequence *f = qt_object_new(sizeof(*f), QT_KIND_FIELD_SEQUENCE, destroy_field);
    f->type = rd32(p1 + 4);
    f->width = rd16(p1 + 32);
    f->height = rd16(p1 + 34);
    f->depth = rd16(p1 + 82);
    f->desc = qt_handle_from(qt_handle_data(d1), s32_handle_size(d1));
    if (dout) qt_handle_set(dout, qt_handle_data(d1), s32_handle_size(d1));
    gw32(out, f->o.handle);
    R32(c, noErr);
}

static uint32_t row_bytes(const struct field_sequence *f)
{
    if (f->type != RAW) return (uint32_t)((f->width + 1) / 2) * 4;
    int depth = f->depth == 24 ? 24 : f->depth;
    return (uint32_t)((f->width * (depth ? depth : 32) + 7) / 8);
}

BRIDGE(b_ImageFieldSequenceExtractCombine)
{
    struct field_sequence *f = qt_object_of(A(c, 0), QT_KIND_FIELD_SEQUENCE);
    uint32_t flags = A(c, 1), data1 = A(c, 2), data2 = A(c, 4), out = A(c, 6), out_size = A(c, 7);
    if (!f || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int even_from = 0, odd_from = 0;
    if (flags & 1) even_from = 1;
    if (flags & 4) even_from = even_from ? -1 : 3;
    if (flags & 16) even_from = even_from ? -1 : 2;
    if (flags & 64) even_from = even_from ? -1 : 4;
    if (flags & 2) odd_from = 1;
    if (flags & 8) odd_from = odd_from ? -1 : 3;
    if (flags & 32) odd_from = odd_from ? -1 : 2;
    if (flags & 128) odd_from = odd_from ? -1 : 4;
    if (even_from <= 0 || odd_from <= 0 || ((even_from == 1 || even_from == 3) == (odd_from == 1 || odd_from == 3))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t rb = row_bytes(f), total = rb * (uint32_t)f->height;
    uint32_t sizes[2] = {A(c, 3), A(c, 5)}, datas[2] = {data1, data2};
    for (int y = 0; y < f->height; ++y) {
        int from = (y & 1) ? odd_from : even_from;
        int input = from == 1 || from == 3 ? 0 : 1;
        int source_row = (from == 1 || from == 2) ? (y & ~1) : (y | 1);
        if (source_row >= f->height) source_row = y;
        uint32_t data = datas[input];
        if (!data || (uint64_t)(source_row + 1) * rb > sizes[input]) {
            R32(c, (uint32_t)paramErr);
            return;
        }
        memcpy(g2h(out + (uint32_t)y * rb), g2h(data + (uint32_t)source_row * rb), rb);
    }
    if (out_size) gw32(out_size, total);
    R32(c, noErr);
}

BRIDGE(b_ImageFieldSequenceEnd)
{
    struct field_sequence *f = qt_object_of(A(c, 0), QT_KIND_FIELD_SEQUENCE);
    if (f) qt_object_free(f);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ImageTranscodeSequenceBegin)
{
    if (A(c, 0)) gw32(A(c, 0), 0);
    if (A(c, 3)) gw32(A(c, 3), 0);
    R32(c, (uint32_t)cantFindHandler);
}

BRIDGE(b_ImageTranscodeFrame)
{
    if (A(c, 3)) gw32(A(c, 3), 0);
    if (A(c, 4)) gw32(A(c, 4), 0);
    R32(c, (uint32_t)paramErr);
}

BRIDGE(b_ImageTranscodeDisposeFrameData) { R32(c, (uint32_t)paramErr); }
BRIDGE(b_ImageTranscodeSequenceEnd) { R32(c, (uint32_t)paramErr); }

static void call_alignment(uint32_t rect, uint32_t record)
{
    if (!record || !gr32(record)) return;
    uint32_t args[2] = {rect, gr32(record + 4)};
    cpu_call(gr32(record), args, 2);
}

BRIDGE(b_AlignScreenRect)
{
    if (A(c, 0)) call_alignment(A(c, 0), A(c, 1));
}

BRIDGE(b_AlignWindow)
{
    if ((uint8_t)A(c, 1) && A(c, 0)) qt_toolbox("_SelectWindow", &c->args[0], 1);
}

BRIDGE(b_DragAlignedWindow)
{
    uint32_t args[3] = {A(c, 0), A(c, 1), A(c, 2)};
    qt_toolbox("_DragWindow", args, 3);
}

BRIDGE(b_DragAlignedGrayRgn)
{
    uint32_t args[6] = {A(c, 0), A(c, 1), A(c, 2), A(c, 3), A(c, 4), A(c, 5)};
    R32(c, qt_toolbox("_DragGrayRgn", args, 6));
}

BRIDGE(b_GetBestDeviceRect)
{
    uint32_t gd = qt_toolbox("_GetMainDevice", NULL, 0);
    if (A(c, 0)) gw32(A(c, 0), gd);
    if (A(c, 1)) {
        int16_t r[4] = {0, 0, 0, 0};
        if (gd && gr32(gd))
            for (int k = 0; k < 4; ++k) r[k] = (int16_t)gr16(gr32(gd) + 34 + 2 * (uint32_t)k);
        r[0] = (int16_t)(r[0] + (int16_t)qt_toolbox("_GetMBarHeight", NULL, 0));
        for (int k = 0; k < 4; ++k) gw16(A(c, 1) + 2 * (uint32_t)k, (uint16_t)r[k]);
    }
    R32(c, noErr);
}

BRIDGE(b_GDHasScale)
{
    if (A(c, 2)) gw32(A(c, 2), 0x10000);
    R32(c, noErr);
}

BRIDGE(b_GDGetScale)
{
    if (A(c, 1)) gw32(A(c, 1), 0x10000);
    if (A(c, 2)) gw16(A(c, 2), 0);
    R32(c, noErr);
}

BRIDGE(b_GDSetScale) { R32(c, A(c, 1) == 0x10000 ? noErr : (uint32_t)controlErr); }

static int64_t wide_get(uint32_t a) { return (int64_t)gr64(a); }
static void wide_put(uint32_t a, int64_t v) { gw64(a, (uint64_t)v); }

BRIDGE(b_CompAdd)
{
    if (A(c, 0) && A(c, 1)) wide_put(A(c, 1), (int64_t)((uint64_t)wide_get(A(c, 1)) + (uint64_t)wide_get(A(c, 0))));
}

BRIDGE(b_CompSub)
{
    if (A(c, 0) && A(c, 1)) wide_put(A(c, 1), (int64_t)((uint64_t)wide_get(A(c, 1)) - (uint64_t)wide_get(A(c, 0))));
}

BRIDGE(b_CompNeg)
{
    if (A(c, 0)) wide_put(A(c, 0), (int64_t)(0 - (uint64_t)wide_get(A(c, 0))));
}

BRIDGE(b_CompShift)
{
    if (!A(c, 0)) return;
    int32_t shift = (int16_t)A(c, 1);
    int64_t v = wide_get(A(c, 0));
    if (shift <= -64) v = 0;
    else if (shift < 0) v = (int64_t)((uint64_t)v << -shift);
    else if (shift > 0) v = shift > 64 ? 0 : (int64_t)(((__int128)v + ((__int128)1 << (shift - 1))) >> shift);
    wide_put(A(c, 0), v);
}

BRIDGE(b_CompMul)
{
    if (A(c, 2)) wide_put(A(c, 2), (int64_t)(int32_t)A(c, 0) * (int32_t)A(c, 1));
}

BRIDGE(b_CompDiv)
{
    int64_t n = A(c, 0) ? wide_get(A(c, 0)) : 0;
    int32_t d = (int32_t)A(c, 1);
    int64_t q = 0, r = 0;
    int ok = d != 0;
    if (ok) {
        q = n / d;
        r = n % d;
        ok = q > INT32_MIN && q <= INT32_MAX;
    }
    if (!ok) {
        int negative = (n < 0) != (d < 0);
        q = negative ? INT32_MIN : INT32_MAX;
        r = INT32_MIN;
    }
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)(int32_t)r);
    R32(c, (uint32_t)(int32_t)q);
}

BRIDGE(b_CompFixMul)
{
    if (!A(c, 0) || !A(c, 2)) return;
    __int128 p = (__int128)wide_get(A(c, 0)) * (int32_t)A(c, 1);
    wide_put(A(c, 2), (int64_t)((p + 32768) >> 16));
}

static __int128 round_div(__int128 n, __int128 d)
{
    int negative = (n < 0) != (d < 0);
    __int128 an = n < 0 ? -n : n, ad = d < 0 ? -d : d;
    __int128 q = (an + ad / 2) / ad;
    return negative ? -q : q;
}

BRIDGE(b_CompMulDiv)
{
    if (!A(c, 0)) return;
    int32_t div = (int32_t)A(c, 2);
    __int128 p = (__int128)wide_get(A(c, 0)) * (int32_t)A(c, 1);
    wide_put(A(c, 0), div ? (int64_t)round_div(p, div) : (p < 0 ? INT64_MIN : INT64_MAX));
}

BRIDGE(b_CompMulDivTrunc)
{
    if (!A(c, 0)) return;
    int32_t div = (int32_t)A(c, 2);
    __int128 p = (__int128)wide_get(A(c, 0)) * (int32_t)A(c, 1);
    int64_t q = div ? (int64_t)(p / div) : (p < 0 ? INT64_MIN : INT64_MAX);
    int64_t r = div ? (int64_t)(p % div) : 0;
    wide_put(A(c, 0), q);
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)(int32_t)(r < 0 ? -r : r));
}

BRIDGE(b_CompCompare)
{
    int64_t a = A(c, 0) ? wide_get(A(c, 0)) : 0, b = A(c, 1) ? wide_get(A(c, 1)) : 0;
    R32(c, (uint32_t)(a > b ? 1 : a < b ? -1 : 0));
}

BRIDGE(b_CompSquareRoot)
{
    uint64_t v = A(c, 0) ? (uint64_t)wide_get(A(c, 0)) : 0;
    uint64_t r = (uint64_t)sqrtl((long double)v);
    if (r > 0xFFFFFFFFu) r = 0xFFFFFFFFu;
    while (r * r > v) --r;
    while ((r + 1) * (r + 1) <= v && r + 1 <= 0xFFFFFFFFu) ++r;
    if (v - r * r > r && r < 0xFFFFFFFFu) ++r;
    R32(c, (uint32_t)r);
}

BRIDGE(b_FixMulDiv)
{
    int32_t src = (int32_t)A(c, 0), mul = (int32_t)A(c, 1), div = (int32_t)A(c, 2);
    __int128 p = (__int128)src * mul;
    if (!div) {
        R32(c, p < 0 ? 0x80000000u : 0x7FFFFFFFu);
        return;
    }
    __int128 q = round_div(p, div);
    R32(c, q > INT32_MAX ? 0x7FFFFFFFu : q < INT32_MIN ? 0x80000000u : (uint32_t)(int32_t)q);
}

static uint32_t fixed_of(double v)
{
    double f = round(v * 65536.0);
    if (f > 2147483647.0) return 0x7FFFFFFFu;
    if (f < -2147483648.0) return 0x80000000u;
    return (uint32_t)(int32_t)f;
}

BRIDGE(b_FixExp2) { R32(c, fixed_of(exp2((int32_t)A(c, 0) / 65536.0))); }

BRIDGE(b_FixLog2)
{
    int32_t x = (int32_t)A(c, 0);
    R32(c, x <= 0 ? 0x80000000u : fixed_of(log2(x / 65536.0)));
}

BRIDGE(b_FixPow)
{
    double base = (int32_t)A(c, 0) / 65536.0, e = (int32_t)A(c, 1) / 65536.0;
    double v = pow(base, e);
    R32(c, isnan(v) ? 0x80000000u : fixed_of(v));
}

BRIDGE(b_FracSinCos)
{
    double radians = (int32_t)A(c, 0) / 65536.0 * M_PI / 180.0;
    double s = sin(radians), co = cos(radians);
    if (A(c, 1)) gw32(A(c, 1), (uint32_t)saturate(co * 1073741824.0));
    R32(c, (uint32_t)saturate(s * 1073741824.0));
}

struct listener_entry {
    uint32_t cls, id, proc, refcon;
};

struct collection {
    uint32_t magic;
    uint32_t version, filter, filter_data;
    struct listener_entry *entries;
    int count;
};

enum { COLLECTION_MAGIC = 0x51544c43 };

static void *collection_allocate(CFIndex size, CFOptionFlags hint, void *info) { return malloc((size_t)size); }

static void collection_deallocate(void *ptr, void *info)
{
    struct collection *k = ptr;
    if (k && k->magic == COLLECTION_MAGIC) {
        free(k->entries);
        k->magic = 0;
    }
    free(ptr);
}

static CFAllocatorRef allocator;

static void make_allocator(void)
{
    CFAllocatorContext context = {0, NULL, NULL, NULL, NULL, collection_allocate, NULL, collection_deallocate, NULL};
    allocator = CFAllocatorCreate(kCFAllocatorUseContext, &context);
}

static CFAllocatorRef collection_allocator(void)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, make_allocator);
    return allocator;
}

static struct collection *collection_of(uint32_t guest)
{
    CFTypeRef object = guest ? s32_cf_from_guest(guest) : NULL;
    if (!object || CFGetTypeID(object) != CFDataGetTypeID()) return NULL;
    struct collection *k = (struct collection *)CFDataGetBytePtr((CFDataRef)object);
    return k && CFDataGetLength((CFDataRef)object) == (CFIndex)sizeof(*k) && k->magic == COLLECTION_MAGIC ? k : NULL;
}

BRIDGE(b_QTComponentPropertyListenerCollectionCreate)
{
    uint32_t context = A(c, 1), out = A(c, 2);
    if (out) gw32(out, 0);
    if (!out || (context && gr32(context) != 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct collection *k = calloc(1, sizeof(*k));
    k->magic = COLLECTION_MAGIC;
    if (context) {
        k->version = gr32(context);
        k->filter = gr32(context + 4);
        k->filter_data = gr32(context + 8);
    }
    CFDataRef data = CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)k, sizeof(*k), collection_allocator());
    if (!data) {
        free(k);
        R32(c, (uint32_t)memFullErr);
        return;
    }
    gw32(out, s32_cf_to_guest(data));
    R32(c, noErr);
}

BRIDGE(b_QTComponentPropertyListenerCollectionAddListener)
{
    struct collection *k = collection_of(A(c, 0));
    if (!k || !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    for (int i = 0; i < k->count; ++i) {
        struct listener_entry *e = &k->entries[i];
        if (e->cls != A(c, 1) || e->id != A(c, 2) || e->proc != A(c, 3) || e->refcon != A(c, 4)) continue;
        pthread_mutex_unlock(&lock);
        R32(c, noErr);
        return;
    }
    k->entries = realloc(k->entries, sizeof(*k->entries) * (size_t)(k->count + 1));
    k->entries[k->count++] = (struct listener_entry){A(c, 1), A(c, 2), A(c, 3), A(c, 4)};
    pthread_mutex_unlock(&lock);
    R32(c, noErr);
}

BRIDGE(b_QTComponentPropertyListenerCollectionRemoveListener)
{
    struct collection *k = collection_of(A(c, 0));
    int32_t err = paramErr;
    pthread_mutex_lock(&lock);
    for (int i = 0; k && i < k->count; ++i) {
        struct listener_entry *e = &k->entries[i];
        if (e->cls != A(c, 1) || e->id != A(c, 2) || e->proc != A(c, 3) || e->refcon != A(c, 4)) continue;
        memmove(e, e + 1, sizeof(*e) * (size_t)(k->count - i - 1));
        --k->count;
        err = noErr;
        break;
    }
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)err);
}

BRIDGE(b_QTComponentPropertyListenerCollectionNotifyListeners)
{
    uint32_t coll = A(c, 0), notifier = A(c, 1), cls = A(c, 2), id = A(c, 3), filter_refcon = A(c, 4);
    struct collection *k = collection_of(coll);
    if (!k || !notifier) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    pthread_mutex_lock(&lock);
    int n = k->count;
    struct listener_entry *copy = malloc(sizeof(*copy) * (size_t)(n + 1));
    if (n) memcpy(copy, k->entries, sizeof(*copy) * (size_t)n);
    uint32_t filter = k->filter, version = k->version, data = k->filter_data;
    pthread_mutex_unlock(&lock);
    uint32_t ctx = 0;
    if (filter) {
        ctx = gcalloc(1, 12);
        gw32(ctx, version);
        gw32(ctx + 4, filter);
        gw32(ctx + 8, data);
    }
    for (int i = 0; i < n; ++i) {
        if (copy[i].cls != cls || copy[i].id != id) continue;
        if (filter) {
            uint32_t args[8] = {coll, ctx, notifier, cls, id, copy[i].proc, copy[i].refcon, filter_refcon};
            if (!(uint8_t)cpu_call(filter, args, 8)) continue;
        }
        uint32_t args[4] = {notifier, cls, id, copy[i].refcon};
        cpu_call(copy[i].proc, args, 4);
    }
    if (ctx) gfree(ctx);
    free(copy);
    R32(c, noErr);
}

BRIDGE(b_QTComponentPropertyListenerCollectionIsEmpty)
{
    struct collection *k = collection_of(A(c, 0));
    R32(c, !k || !k->count);
}

BRIDGE(b_QTComponentPropertyListenerCollectionHasListenersForProperty)
{
    struct collection *k = collection_of(A(c, 0));
    int has = 0;
    pthread_mutex_lock(&lock);
    for (int i = 0; k && i < k->count && !has; ++i) has = k->entries[i].cls == A(c, 1) && k->entries[i].id == A(c, 2);
    pthread_mutex_unlock(&lock);
    R32(c, (uint32_t)has);
}

static const struct bridge_def defs[] = {
    BFN("_ConvertImage", b_ConvertImage),
    BFN("_TrimImage", b_TrimImage),
    BFN("_GetSimilarity", b_GetSimilarity),
    BFN("_SetCompressedPixMapInfo", b_SetCompressedPixMapInfo),
    BFN("_GetCompressedPixMapInfo", b_GetCompressedPixMapInfo),
    BFN("_MakeImageDescriptionForPixMap", b_MakeImageDescriptionForPixMap),
    BFN("_NewImageGWorld", b_NewImageGWorld),
    BFN("_QTGetFileNameExtension", b_QTGetFileNameExtension),
    BFN("_QuadToQuadMatrix", b_QuadToQuadMatrix),
    BFN("_ICMGetPixelFormatInfo", b_ICMGetPixelFormatInfo),
    BFN("_ICMSetPixelFormatInfo", b_ICMSetPixelFormatInfo),
    BFN("_QTGetPixelFormatDepthForImageDescription", b_QTGetPixelFormatDepthForImageDescription),
    BFN("_QTUpdateGWorld", b_QTUpdateGWorld),
    BFN("_StdPix", b_StdPix),
    BFN("_MakeImageDescriptionForEffect", b_MakeImageDescriptionForEffect),
    BFN("_CodecManagerVersion", b_CodecManagerVersion),
    BFN("_ImageFieldSequenceBegin", b_ImageFieldSequenceBegin),
    BFN("_ImageFieldSequenceExtractCombine", b_ImageFieldSequenceExtractCombine),
    BFN("_ImageFieldSequenceEnd", b_ImageFieldSequenceEnd),
    BFN("_ImageTranscodeSequenceBegin", b_ImageTranscodeSequenceBegin),
    BFN("_ImageTranscodeFrame", b_ImageTranscodeFrame),
    BFN("_ImageTranscodeDisposeFrameData", b_ImageTranscodeDisposeFrameData),
    BFN("_ImageTranscodeSequenceEnd", b_ImageTranscodeSequenceEnd),
    BFN("_AlignScreenRect", b_AlignScreenRect),
    BFN("_AlignWindow", b_AlignWindow),
    BFN("_DragAlignedWindow", b_DragAlignedWindow),
    BFN("_DragAlignedGrayRgn", b_DragAlignedGrayRgn),
    BFN("_GetBestDeviceRect", b_GetBestDeviceRect),
    BFN("_GDHasScale", b_GDHasScale),
    BFN("_GDGetScale", b_GDGetScale),
    BFN("_GDSetScale", b_GDSetScale),
    BFN("_CompAdd", b_CompAdd),
    BFN("_CompSub", b_CompSub),
    BFN("_CompNeg", b_CompNeg),
    BFN("_CompShift", b_CompShift),
    BFN("_CompMul", b_CompMul),
    BFN("_CompDiv", b_CompDiv),
    BFN("_CompFixMul", b_CompFixMul),
    BFN("_CompMulDiv", b_CompMulDiv),
    BFN("_CompMulDivTrunc", b_CompMulDivTrunc),
    BFN("_CompCompare", b_CompCompare),
    BFN("_CompSquareRoot", b_CompSquareRoot),
    BFN("_FixMulDiv", b_FixMulDiv),
    BFN("_UnsignedFixMulDiv", b_FixMulDiv),
    BFN("_FixExp2", b_FixExp2),
    BFN("_FixLog2", b_FixLog2),
    BFN("_FixPow", b_FixPow),
    BFN("_FracSinCos", b_FracSinCos),
    BFN("_QTComponentPropertyListenerCollectionCreate", b_QTComponentPropertyListenerCollectionCreate),
    BFN("_QTComponentPropertyListenerCollectionAddListener", b_QTComponentPropertyListenerCollectionAddListener),
    BFN("_QTComponentPropertyListenerCollectionRemoveListener", b_QTComponentPropertyListenerCollectionRemoveListener),
    BFN("_QTComponentPropertyListenerCollectionNotifyListeners", b_QTComponentPropertyListenerCollectionNotifyListeners),
    BFN("_QTComponentPropertyListenerCollectionIsEmpty", b_QTComponentPropertyListenerCollectionIsEmpty),
    BFN("_QTComponentPropertyListenerCollectionHasListenersForProperty",
        b_QTComponentPropertyListenerCollectionHasListenersForProperty),
};

void qt_icm_rest_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
