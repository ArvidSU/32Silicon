// sdk: 10.6
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static const char text[] = "The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog.";

struct source {
    const unsigned char *data;
    unsigned size;
    int calls;
};

struct sink {
    unsigned char data[512];
    unsigned size;
};

static unsigned feed(void *desc, unsigned char **buf)
{
    struct source *s = desc;
    if (s->calls++) return 0;
    *buf = (unsigned char *)s->data;
    return s->size;
}

static int drain(void *desc, unsigned char *buf, unsigned len)
{
    struct sink *s = desc;
    memcpy(s->data + s->size, buf, len);
    s->size += len;
    return 0;
}

static unsigned deflate_raw(const char *input, unsigned char *out, unsigned capacity, int bits)
{
    z_stream z;
    memset(&z, 0, sizeof(z));
    deflateInit2(&z, Z_BEST_COMPRESSION, Z_DEFLATED, bits, 8, Z_DEFAULT_STRATEGY);
    z.next_in = (Bytef *)input;
    z.avail_in = (uInt)strlen(input);
    z.next_out = out;
    z.avail_out = capacity;
    deflate(&z, Z_FINISH);
    unsigned n = capacity - z.avail_out;
    deflateEnd(&z);
    return n;
}

int main(void)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/zlib_more.gz", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    gzFile out = gzopen(path, "wb9");
    printf("gzopen: %d\n", out != NULL);
    printf("gzputs: %d\n", gzputs(out, "line one\n"));
    printf("gzprintf: %d\n", gzprintf(out, "line %s %d\n", "two", 2));
    printf("gzputc: %d\n", gzputc(out, 'x'));
    printf("gzwrite: %d\n", gzwrite(out, "\nend\n", 5));
    printf("gzflush: %d\n", gzflush(out, Z_SYNC_FLUSH));
    printf("gzsetparams: %d\n", gzsetparams(out, 1, Z_DEFAULT_STRATEGY));
    printf("gzclose: %d\n", gzclose(out));

    gzFile in = gzopen(path, "rb");
    char line[64];
    printf("gzdirect: %d\n", gzdirect(in));
    printf("gzgets: %s", gzgets(in, line, sizeof(line)) == line ? line : "(null)\n");
    printf("gztell: %ld\n", (long)gztell(in));
    printf("gzgetc: %c\n", gzgetc(in));
    printf("gzungetc: %c\n", gzungetc('L', in));
    printf("gzgets: %s", gzgets(in, line, sizeof(line)));
    char rest[32] = {0};
    printf("gzread: %d\n", gzread(in, rest, sizeof(rest) - 1));
    printf("rest: [%s]\n", rest);
    printf("gzeof: %d\n", gzeof(in));
    printf("gzrewind: %d\n", gzrewind(in));
    printf("gzseek: %ld\n", (long)gzseek(in, 5, SEEK_SET));
    printf("gzgets after seek: %s", gzgets(in, line, sizeof(line)));
    int code = 1;
    gzerror(in, &code);
    printf("gzerror code: %d\n", code);
    gzclearerr(in);
    printf("gzclose: %d\n", gzclose(in));
    remove(path);

    uLong a1 = adler32(adler32(0, NULL, 0), (const Bytef *)"hello ", 6);
    uLong a2 = adler32(adler32(0, NULL, 0), (const Bytef *)"world", 5);
    uLong all = adler32(adler32(0, NULL, 0), (const Bytef *)"hello world", 11);
    printf("adler32_combine: %d\n", adler32_combine(a1, a2, 5) == all);
    uLong c1 = crc32(0, (const Bytef *)"hello ", 6), c2 = crc32(0, (const Bytef *)"world", 5);
    printf("crc32_combine: %d %08lx\n", crc32_combine(c1, c2, 5) == crc32(0, (const Bytef *)"hello world", 11),
           crc32_combine(c1, c2, 5));
    const uLongf *table = get_crc_table();
    printf("crc table: %08lx %08lx\n", (unsigned long)table[1], (unsigned long)table[255]);
    printf("compile flags sizes: %02lx\n", zlibCompileFlags() & 0xff);

    z_stream base;
    memset(&base, 0, sizeof(base));
    deflateInit(&base, Z_DEFAULT_COMPRESSION);
    printf("deflateTune: %d\n", deflateTune(&base, 8, 16, 128, 256));
    unsigned char half_buf[256];
    base.next_in = (Bytef *)text;
    base.avail_in = 20;
    base.next_out = half_buf;
    base.avail_out = sizeof(half_buf);
    deflate(&base, Z_NO_FLUSH);
    z_stream copy;
    printf("deflateCopy: %d\n", deflateCopy(&copy, &base));
    unsigned char out1[256], out2[256];
    unsigned produced = sizeof(half_buf) - base.avail_out;
    memcpy(out1, half_buf, produced);
    memcpy(out2, half_buf, produced);
    base.next_in = copy.next_in = (Bytef *)text + 20;
    base.avail_in = copy.avail_in = (uInt)strlen(text) - 20;
    base.next_out = out1 + produced;
    base.avail_out = sizeof(out1) - produced;
    copy.next_out = out2 + produced;
    copy.avail_out = sizeof(out2) - produced;
    deflate(&base, Z_FINISH);
    deflate(&copy, Z_FINISH);
    printf("copies agree: %d %d\n", base.total_out == copy.total_out, memcmp(out1, out2, base.total_out) == 0);
    deflateEnd(&base);
    deflateEnd(&copy);

    unsigned char gz[512];
    z_stream d;
    memset(&d, 0, sizeof(d));
    deflateInit2(&d, 6, Z_DEFLATED, 31, 8, Z_DEFAULT_STRATEGY);
    gz_header header;
    memset(&header, 0, sizeof(header));
    header.text = 1;
    header.time = 1234567;
    header.os = 3;
    header.name = (Bytef *)"payload.txt";
    header.comment = (Bytef *)"a comment";
    printf("deflateSetHeader: %d\n", deflateSetHeader(&d, &header));
    d.next_in = (Bytef *)text;
    d.avail_in = (uInt)strlen(text);
    d.next_out = gz;
    d.avail_out = sizeof(gz);
    printf("deflate: %d\n", deflate(&d, Z_FINISH));
    unsigned gz_size = (unsigned)d.total_out;
    deflateEnd(&d);

    z_stream i;
    memset(&i, 0, sizeof(i));
    inflateInit2(&i, 31);
    gz_header got;
    char name[32] = {0}, comment[32] = {0};
    memset(&got, 0, sizeof(got));
    got.name = (Bytef *)name;
    got.name_max = sizeof(name);
    got.comment = (Bytef *)comment;
    got.comm_max = sizeof(comment);
    printf("inflateGetHeader: %d\n", inflateGetHeader(&i, &got));
    char plain[256] = {0};
    i.next_in = gz;
    i.avail_in = gz_size;
    i.next_out = (Bytef *)plain;
    i.avail_out = sizeof(plain);
    printf("inflate: %d\n", inflate(&i, Z_FINISH));
    printf("header: done %d text %d time %lu os %d name %s comment %s\n", got.done, got.text, got.time, got.os, name,
           comment);
    printf("round trip: %d\n", strcmp(plain, text) == 0);
    inflateEnd(&i);

    unsigned char raw[256];
    unsigned raw_size = deflate_raw(text, raw, sizeof(raw), -15);
    memset(&i, 0, sizeof(i));
    inflateInit2(&i, -15);
    i.next_in = raw;
    i.avail_in = 5;
    i.next_out = (Bytef *)plain;
    i.avail_out = sizeof(plain);
    inflate(&i, Z_NO_FLUSH);
    z_stream icopy;
    printf("inflateCopy: %d\n", inflateCopy(&icopy, &i));
    icopy.next_in = raw + 5;
    icopy.avail_in = raw_size - 5;
    char plain2[256] = {0};
    unsigned head = (unsigned)(sizeof(plain) - i.avail_out);
    memcpy(plain2, plain, head);
    icopy.next_out = (Bytef *)plain2 + head;
    icopy.avail_out = sizeof(plain2) - head;
    printf("inflate copy: %d same %d\n", inflate(&icopy, Z_FINISH), strcmp(plain2, text) == 0);
    printf("inflateSyncPoint: %d\n", inflateSyncPoint(&icopy));
    inflateEnd(&icopy);
    inflateEnd(&i);

    unsigned char window[32768];
    z_stream b;
    memset(&b, 0, sizeof(b));
    printf("inflateBackInit: %d\n", inflateBackInit(&b, 15, window));
    struct source src = {raw, raw_size, 0};
    struct sink snk;
    memset(&snk, 0, sizeof(snk));
    printf("inflateBack: %d\n", inflateBack(&b, feed, &src, drain, &snk));
    printf("inflateBack output: %u %d\n", snk.size, snk.size == strlen(text) && !memcmp(snk.data, text, snk.size));
    printf("inflateBackEnd: %d\n", inflateBackEnd(&b));

    z_stream p;
    memset(&p, 0, sizeof(p));
    deflateInit2(&p, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    printf("deflatePrime: %d\n", deflatePrime(&p, 3, 5));
    deflateEnd(&p);
    memset(&p, 0, sizeof(p));
    inflateInit2(&p, -15);
    printf("inflatePrime: %d\n", inflatePrime(&p, 3, 5));
    unsigned char junk[4] = {1, 2, 3, 4};
    p.next_in = junk;
    p.avail_in = 4;
    printf("inflateSync: %d\n", inflateSync(&p));
    inflateEnd(&p);
    return 0;
}
