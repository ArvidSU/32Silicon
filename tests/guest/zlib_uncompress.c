// uncompress and adler32 in every way a stream can be whole, short, damaged or unusual.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

enum { SIZE = 70000 };
static Bytef raw[SIZE], packed[SIZE + 2000], out[SIZE + 2000];

static unsigned long plain_adler(unsigned long start, const Bytef *p, unsigned n)
{
    unsigned long a = start & 0xffff, b = start >> 16;
    while (n--) {
        a = (a + *p++) % 65521;
        b = (b + a) % 65521;
    }
    return b << 16 | a;
}

static void show(const char *name, uLong size, uLong room, uLong from)
{
    memset(out, 0xcc, sizeof(out));
    uLongf length = room;
    int status = uncompress(out, &length, packed + from, size);
    unsigned same = 0;
    while (same < SIZE && same < room && out[same] == raw[same]) ++same;
    printf("%s: %d, length %lu", name, status, length);
    if (status == Z_OK || status == Z_BUF_ERROR) printf(", same %d, beyond %02x", same >= length, out[room]);
    printf("\n");
}

static uLong pack(uLong n, int level, int bits, const char *dictionary)
{
    z_stream s;
    memset(&s, 0, sizeof(s));
    deflateInit2(&s, level, Z_DEFLATED, bits, 8, Z_DEFAULT_STRATEGY);
    if (dictionary) deflateSetDictionary(&s, (const Bytef *)dictionary, (uInt)strlen(dictionary));
    s.next_in = raw;
    s.avail_in = (uInt)n;
    s.next_out = packed;
    s.avail_out = sizeof(packed);
    deflate(&s, Z_FINISH);
    uLong size = s.total_out;
    deflateEnd(&s);
    return size;
}

int main(void)
{
    static const int levels[] = {0, 1, 6, 9};
    for (unsigned k = 0; k < SIZE; ++k) raw[k] = (Bytef)((k / 37) ^ (k >> 9) ^ (k % 1000 < 40 ? k * 2654435761u >> 24 : 0));
    for (int k = 0; k < 4; ++k) {
        char name[32];
        uLong size = pack(SIZE, levels[k], 15, NULL);
        sprintf(name, "level %d", levels[k]);
        show(name, size, SIZE, 0);
        show("  room to spare", size, SIZE + 1000, 0);
        show("  one byte short", size, SIZE - 1, 0);
        show("  half the room", size, SIZE / 2, 0);
        show("  no room", size, 0, 0);
        packed[size] = packed[size + 1] = 5;
        show("  bytes after it", size + 2, SIZE, 0);
        show("  sum cut", size - 1, SIZE, 0);
        show("  sum missing", size - 4, SIZE, 0);
        show("  half the input", size / 2, SIZE, 0);
        show("  header only", 2, SIZE, 0);
        packed[size - 1] ^= 1;
        show("  wrong sum", size, SIZE, 0);
        packed[size - 1] ^= 1;
        packed[1] ^= 1;
        show("  wrong header", size, SIZE, 0);
        packed[1] ^= 1;
        packed[2] = 7;
        show("  wrong block type", size, SIZE, 0);
    }
    show("nothing", pack(0, 6, 15, NULL), SIZE, 0);
    show("small window", pack(SIZE, 6, 9, NULL), SIZE, 0);
    show("dictionary", pack(SIZE, 6, 15, "a dictionary"), SIZE, 0);

    uLong size = pack(SIZE, 6, 15, NULL);
    uLongf length = SIZE;
    memmove(out + SIZE + 1000 - size, packed, size);
    int status = uncompress(out, &length, out + SIZE + 1000 - size, size);
    printf("input at the end of the output: %d, length %lu, same %d\n", status, length, !memcmp(out, raw, SIZE));

    unsigned bad = 0;
    for (unsigned n = 0; n < 700; ++n)
        for (unsigned from = 0; from < 20; from += 3) {
            unsigned long start = (n * 7919ul % 65521) << 16 | (n * 104729ul + from) % 65521;
            bad += adler32(start, raw + from, n) != plain_adler(start, raw + from, n);
        }
    memset(out, 0xff, sizeof(out));
    for (unsigned n = 4000; n < SIZE; n += 3999) {
        bad += adler32(65520ul << 16 | 65520, out, n) != plain_adler(65520ul << 16 | 65520, out, n);
        bad += adler32(1, raw, n) != plain_adler(1, raw, n);
    }
    printf("adler32: bad %u, of nothing %lu\n", bad, adler32(5, NULL, 0));
    return 0;
}
