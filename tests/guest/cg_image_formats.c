// sdk: 10.6
// Picture files of many pixel formats: the layout of the decoded image and the bytes its data provider hands out.
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char f[4096];
static int n;

static void b1(int v) { f[n++] = (unsigned char)v; }
static void l2(int v) { b1(v), b1(v >> 8); }
static void l4(unsigned v) { l2((int)v), l2((int)(v >> 16)); }
static void m4(unsigned v) { b1((int)(v >> 24)), b1((int)(v >> 16)), b1((int)(v >> 8)), b1((int)v); }

static void show(const char *label, CFStringRef hint)
{
    CFDataRef d = CFDataCreate(NULL, f, n);
    const void *key = kCGImageSourceTypeIdentifierHint, *value = hint;
    CFDictionaryRef options = hint ? CFDictionaryCreate(NULL, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks) : NULL;
    CGImageSourceRef s = CGImageSourceCreateWithData(d, options);
    CGImageRef i = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
    printf("%s:", label);
    if (!i) printf(" no image, count %d", s ? (int)CGImageSourceGetCount(s) : -1);
    else {
        CGColorSpaceRef space = CGImageGetColorSpace(i);
        printf(" %dx%d %d/%d row %d info %x space %d", (int)CGImageGetWidth(i), (int)CGImageGetHeight(i), (int)CGImageGetBitsPerComponent(i), (int)CGImageGetBitsPerPixel(i), (int)CGImageGetBytesPerRow(i),
               (int)CGImageGetBitmapInfo(i), space ? CGColorSpaceGetModel(space) : -1);
        if (space && CGColorSpaceGetModel(space) == kCGColorSpaceModelIndexed) printf(" of %d", (int)CGColorSpaceGetColorTableCount(space));
        CFDataRef raw = CGDataProviderCopyData(CGImageGetDataProvider(i));
        printf(" bytes %d:", raw ? (int)CFDataGetLength(raw) : -1);
        for (int k = 0; raw && k < CFDataGetLength(raw) && k < 24; ++k) printf("%s%02x", k % 4 ? "" : " ", CFDataGetBytePtr(raw)[k]);
        if (raw) CFRelease(raw);
        unsigned char p[4 * 2 * 4] = {0};
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGContextRef c = CGBitmapContextCreate(p, 4, 2, 8, 16, space && CGColorSpaceGetModel(space) == kCGColorSpaceModelRGB ? space : rgb, kCGImageAlphaPremultipliedLast);
        CGContextDrawImage(c, CGRectMake(0, 0, 4, 2), i);
        printf(" drawn");
        for (int k = 0; k < 8; ++k) printf(" %x%x%x%x", (p[4 * k] + 8) / 17, (p[4 * k + 1] + 8) / 17, (p[4 * k + 2] + 8) / 17, (p[4 * k + 3] + 8) / 17);
        CGContextRelease(c);
        CGColorSpaceRelease(rgb);
    }
    printf("\n");
    CGImageRelease(i);
    if (s) CFRelease(s);
    if (options) CFRelease(options);
    CFRelease(d);
}

static void bmp(int header, int height, int bits, int compression, int colours, int bytes)
{
    n = 0;
    int offset = 14 + header + 4 * colours;
    b1('B'), b1('M'), l4((unsigned)(offset + bytes)), l4(0), l4((unsigned)offset);
    l4((unsigned)header), l4(4), l4((unsigned)height), l2(1), l2(bits), l4((unsigned)compression), l4((unsigned)bytes), l4(2835), l4(2835), l4((unsigned)colours), l4(0);
}
static const unsigned colours[4] = {0xff0000, 0x00ff00, 0x0000ff, 0xffffff};

static void tga(int type, int bits, int flags, int map)
{
    n = 0;
    b1(0), b1(map ? 1 : 0), b1(type), l2(0), l2(map), b1(map ? 24 : 0), l2(0), l2(0), l2(4), l2(2), b1(bits), b1(flags);
}

static unsigned crc(const unsigned char *p, int count)
{
    unsigned c = 0xffffffff;
    while (count--) {
        c ^= *p++;
        for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320 ^ c >> 1 : c >> 1;
    }
    return ~c;
}
static void chunk(const char *type, const unsigned char *data, int count)
{
    m4((unsigned)count);
    int at = n;
    for (int k = 0; k < 4; ++k) b1(type[k]);
    for (int k = 0; k < count; ++k) b1(data[k]);
    m4(crc(f + at, count + 4));
}
static void png(int depth, int type, const unsigned char *palette, int entries, const unsigned char *transparent, int tn, const char *extra, const unsigned char *ed, int en, const unsigned char *rows, int row)
{
    static const unsigned char magic[] = {137, 80, 78, 71, 13, 10, 26, 10};
    n = 0;
    for (int k = 0; k < 8; ++k) b1(magic[k]);
    unsigned char h[13] = {0, 0, 0, 4, 0, 0, 0, 2, (unsigned char)depth, (unsigned char)type, 0, 0, 0};
    chunk("IHDR", h, 13);
    if (extra) chunk(extra, ed, en);
    if (palette) chunk("PLTE", palette, 3 * entries);
    if (transparent) chunk("tRNS", transparent, tn);
    unsigned char z[200] = {0x78, 1, 1};
    int size = 2 * (row + 1), at = 7;
    z[3] = (unsigned char)size, z[4] = 0, z[5] = (unsigned char)~size, z[6] = 0xff;
    unsigned a = 1, b = 0;
    for (int y = 0; y < 2; ++y)
        for (int x = -1; x < row; ++x) {
            z[at] = x < 0 ? 0 : rows[y * row + x];
            a = (a + z[at++]) % 65521;
            b = (b + a) % 65521;
        }
    z[at++] = (unsigned char)(b >> 8), z[at++] = (unsigned char)b, z[at++] = (unsigned char)(a >> 8), z[at++] = (unsigned char)a;
    chunk("IDAT", z, at);
    chunk("IEND", NULL, 0);
}

int main(void)
{
    char label[100];
    for (int up = 0; up < 2; ++up) {
        int h = up ? -2 : 2;
        const char *way = up ? "top down" : "bottom up";
        bmp(40, h, 1, 0, 2, 8), l4(colours[0]), l4(colours[1]), l4(0x50), l4(0xa0);
        snprintf(label, sizeof(label), "bmp 1 bit %s", way), show(label, NULL);
        bmp(40, h, 4, 0, 4, 8), l4(colours[0]), l4(colours[1]), l4(colours[2]), l4(colours[3]), l4(0x2301), l4(0x0123);
        snprintf(label, sizeof(label), "bmp 4 bit %s", way), show(label, NULL);
        bmp(40, h, 8, 0, 4, 8), l4(colours[0]), l4(colours[1]), l4(colours[2]), l4(colours[3]), l4(0x03020100), l4(0x00010203);
        snprintf(label, sizeof(label), "bmp 8 bit %s", way), show(label, NULL);
        bmp(40, h, 16, 0, 0, 16), l4(0x03e07c00), l4(0x7fff001f), l4(0x7fff001f), l4(0x03e07c00);
        snprintf(label, sizeof(label), "bmp 16 bit %s", way), show(label, NULL);
        bmp(40, h, 24, 0, 0, 24);
        for (int k = 0; k < 24; ++k) b1(k < 12 ? 10 * k : 255 - 10 * (k - 12));
        snprintf(label, sizeof(label), "bmp 24 bit %s", way), show(label, NULL);
        bmp(40, h, 32, 0, 0, 32);
        for (int k = 0; k < 8; ++k) l4(colours[k % 4] | (unsigned)k * 0x22000000);
        snprintf(label, sizeof(label), "bmp 32 bit %s", way), show(label, NULL);
        bmp(40, h, 32, 0, 0, 32);
        for (int k = 0; k < 8; ++k) l4(colours[k % 4]);
        snprintf(label, sizeof(label), "bmp 32 bit without alpha %s", way), show(label, NULL);
    }
    bmp(40, 2, 16, 3, 3, 16), l4(0xf800), l4(0x07e0), l4(0x001f), l4(0x07e0f800), l4(0xffff001f), l4(0xffff001f), l4(0x07e0f800), show("bmp 565", NULL);
    bmp(40, 2, 32, 3, 3, 32), l4(0xff), l4(0xff00), l4(0xff0000);
    for (int k = 0; k < 8; ++k) l4(colours[k % 4] | (unsigned)k * 0x22000000);
    show("bmp 32 bit with masks", NULL);
    for (int kind = 0; kind < 2; ++kind) {
        bmp(108, 2, 32, 3, 0, 32), l4(0xff0000), l4(0xff00), l4(0xff), l4(kind ? 0xff000000 : 0), l4(0x73524742);
        for (int k = 0; k < 48; ++k) b1(0);
        for (int k = 0; k < 8; ++k) l4(colours[k % 4] | (unsigned)k * 0x22000000);
        show(kind ? "bmp version 4 with alpha" : "bmp version 4 without alpha", NULL);
    }
    bmp(40, 2, 8, 1, 4, 12), l4(colours[0]), l4(colours[1]), l4(colours[2]), l4(colours[3]), l4(0x01020102), l4(0x03040000), l2(0), l2(0x100), show("bmp run lengths", NULL);

    CFStringRef targa = CFSTR("com.truevision.tga-image");
    for (int top = 0; top < 2; ++top) {
        const char *way = top ? "top down" : "bottom up";
        tga(3, 8, top << 5, 0);
        for (int k = 0; k < 8; ++k) b1(30 * k);
        snprintf(label, sizeof(label), "tga gray %s", way), show(label, targa);
        tga(1, 8, top << 5, 4);
        for (int k = 0; k < 4; ++k) b1((int)colours[k]), b1((int)colours[k] >> 8), b1((int)colours[k] >> 16);
        for (int k = 0; k < 8; ++k) b1(k % 4);
        snprintf(label, sizeof(label), "tga colour map %s", way), show(label, targa);
        tga(2, 16, top << 5 | 1, 0), l4(0x03e0fc00), l4(0x7fff801f), l4(0x7fff801f), l4(0x03e0fc00);
        snprintf(label, sizeof(label), "tga 16 bit %s", way), show(label, targa);
        tga(2, 24, top << 5, 0);
        for (int k = 0; k < 24; ++k) b1(10 * k);
        snprintf(label, sizeof(label), "tga 24 bit %s", way), show(label, targa);
        tga(2, 32, top << 5 | 8, 0);
        for (int k = 0; k < 8; ++k) l4(colours[k % 4] | (unsigned)k * 0x22000000);
        snprintf(label, sizeof(label), "tga 32 bit %s", way), show(label, targa);
        tga(2, 32, top << 5, 0);
        for (int k = 0; k < 8; ++k) l4(colours[k % 4] | (unsigned)k * 0x22000000);
        snprintf(label, sizeof(label), "tga 32 bit, no alpha bits %s", way), show(label, targa);
        tga(10, 24, top << 5, 0);
        b1(0x83), b1(0), b1(0), b1(255), b1(3);
        for (int k = 0; k < 12; ++k) b1(20 * k);
        snprintf(label, sizeof(label), "tga run lengths %s", way), show(label, targa);
    }

    static const unsigned char rows[64] = {0, 60, 120, 255, 255, 128, 64, 0, 200, 100, 50, 25, 255, 255, 0, 128, 1, 2, 3, 4, 250, 240, 230, 220, 90, 80, 70, 60, 0, 0, 255, 255,
                                           17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255, 0, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 99, 98, 97, 96, 95, 94};
    static const unsigned char packed[] = {0x1b, 0xe4}, nibbles[] = {0x01, 0x23, 0x32, 0x10}, index[] = {0, 1, 2, 3, 3, 2, 1, 0}, one[] = {0x50, 0xa0};
    static const unsigned char table[] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255}, see[] = {0, 128}, key[] = {0, 60}, gama[] = {0, 0, 0xb1, 0x8f}, mac[] = {0, 0, 0xd9, 0x03}, srgb[] = {0};
    png(1, 0, NULL, 0, NULL, 0, NULL, NULL, 0, one, 1), show("png gray 1", NULL);
    png(2, 0, NULL, 0, NULL, 0, NULL, NULL, 0, packed, 1), show("png gray 2", NULL);
    png(4, 0, NULL, 0, NULL, 0, NULL, NULL, 0, nibbles, 2), show("png gray 4", NULL);
    png(8, 0, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 4), show("png gray 8", NULL);
    png(8, 0, NULL, 0, key, 2, NULL, NULL, 0, rows, 4), show("png gray 8 with a clear value", NULL);
    png(16, 0, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 8), show("png gray 16", NULL);
    png(8, 4, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 8), show("png gray alpha", NULL);
    png(8, 2, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 12), show("png rgb", NULL);
    png(8, 2, NULL, 0, (const unsigned char *)"\0\0\0\74\0\170", 6, NULL, NULL, 0, rows, 12), show("png rgb with a clear colour", NULL);
    png(16, 2, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 24), show("png rgb 16", NULL);
    png(8, 6, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 16), show("png rgba", NULL);
    png(16, 6, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 32), show("png rgba 16", NULL);
    png(8, 6, NULL, 0, NULL, 0, "sRGB", srgb, 1, rows, 16), show("png rgba srgb", NULL);
    png(8, 6, NULL, 0, NULL, 0, "gAMA", gama, 4, rows, 16), show("png rgba gamma 2.2", NULL);
    png(8, 6, NULL, 0, NULL, 0, "gAMA", mac, 4, rows, 16), show("png rgba gamma 1.8", NULL);
    png(1, 3, table, 2, NULL, 0, NULL, NULL, 0, one, 1), show("png palette 1", NULL);
    png(2, 3, table, 4, NULL, 0, NULL, NULL, 0, packed, 1), show("png palette 2", NULL);
    png(4, 3, table, 4, NULL, 0, NULL, NULL, 0, nibbles, 2), show("png palette 4", NULL);
    png(8, 3, table, 4, NULL, 0, NULL, NULL, 0, index, 4), show("png palette 8", NULL);
    png(8, 3, table, 4, see, 2, NULL, NULL, 0, index, 4), show("png palette 8 with alpha", NULL);
    png(8, 2, NULL, 0, NULL, 0, NULL, NULL, 0, rows, 12), n -= 30, show("png cut short", NULL);

    static const unsigned char gif[] = {'G', 'I', 'F', '8', '9', 'a', 4, 0, 2, 0, 0x81, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255, 0x21, 0xf9, 4, 1, 0, 0, 1, 0, 0x2c, 0, 0, 0, 0, 4, 0, 2, 0, 0, 2, 4, 0x44, 0x34, 0x12, 0x05, 0, 0x3b};
    memcpy(f, gif, sizeof(gif)), n = sizeof(gif), show("gif", NULL);
    n = 0;
    show("nothing", NULL);
    memcpy(f, "not a picture at all, only text", 31), n = 31, show("text", NULL);
    return 0;
}
