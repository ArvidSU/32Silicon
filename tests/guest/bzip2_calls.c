#include <bzlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    printf("version %.3s\n", BZ2_bzlibVersion());
    static char text[20000], packed[30000], back[20001];
    for (int k = 0; k < 20000; ++k) text[k] = "the quick brown fox "[(k * 7 + k / 100) % 20];
    unsigned packed_size = sizeof(packed), back_size = sizeof(back);
    int status = BZ2_bzBuffToBuffCompress(packed, &packed_size, text, 20000, 9, 0, 30);
    printf("compress %d %u %.4s\n", status, packed_size, packed);
    status = BZ2_bzBuffToBuffDecompress(back, &back_size, packed, packed_size, 0, 0);
    printf("decompress %d %u %d\n", status, back_size, memcmp(back, text, 20000));
    unsigned small = 10;
    printf("too small %d", BZ2_bzBuffToBuffDecompress(back, &small, packed, packed_size, 0, 0));
    back_size = sizeof(back);
    printf(" garbage %d", BZ2_bzBuffToBuffDecompress(back, &back_size, text, 100, 0, 0));
    printf(" level %d\n", BZ2_bzBuffToBuffCompress(packed, &packed_size, text, 100, 12, 0, 0));

    struct { bz_stream s; int guard; } stream;
    memset(&stream, 0, sizeof(stream));
    stream.guard = 77;
    printf("init %d state %d\n", BZ2_bzCompressInit(&stream.s, 1, 0, 0), stream.s.state != NULL);
    stream.s.next_in = text;
    stream.s.avail_in = 20000;
    unsigned done = 0;
    do {
        stream.s.next_out = packed + done;
        stream.s.avail_out = 64;
        status = BZ2_bzCompress(&stream.s, BZ_FINISH);
        done += 64 - stream.s.avail_out;
    } while (status == BZ_FINISH_OK);
    printf("stream %d %u in %u out %u left %u moved %d", status, done, stream.s.total_in_lo32, stream.s.total_out_lo32, stream.s.avail_in, (int)(stream.s.next_in - text));
    printf(" again %d", BZ2_bzCompress(&stream.s, BZ_RUN));
    printf(" end %d %d guard %d\n", BZ2_bzCompressEnd(&stream.s), BZ2_bzCompressEnd(&stream.s), stream.guard);
    memset(&stream.s, 0, sizeof(stream.s));
    BZ2_bzDecompressInit(&stream.s, 0, 0);
    unsigned given = 0, got = 0;
    do {
        stream.s.next_in = packed + given;
        stream.s.avail_in = 50;
        stream.s.next_out = back + got;
        stream.s.avail_out = 20000 - got;
        status = BZ2_bzDecompress(&stream.s);
        given += 50 - stream.s.avail_in;
        got = 20000 - stream.s.avail_out;
    } while (status == BZ_OK);
    printf("back %d %u %u %d end %d\n", status, given, got, memcmp(back, text, 20000), BZ2_bzDecompressEnd(&stream.s));

    char path[] = "/tmp/bzip2_calls.XXXXXX";
    close(mkstemp(path));
    BZFILE *file = BZ2_bzopen(path, "w9");
    printf("open %d", file != NULL);
    int wrote = BZ2_bzwrite(file, text, 5000), error = 5;
    printf(" write %d flush %d", wrote, BZ2_bzflush(file));
    const char *message = BZ2_bzerror(file, &error);
    printf(" error %s %d\n", message, error);
    BZ2_bzclose(file);
    file = BZ2_bzopen(path, "r");
    memset(back, 0, sizeof(back));
    int read = BZ2_bzread(file, back, 3000);
    read += BZ2_bzread(file, back + read, 3000);
    printf("read %d %d end %d\n", read, memcmp(back, text, 5000), BZ2_bzread(file, back, 10));
    BZ2_bzclose(file);
    printf("missing %d\n", BZ2_bzopen("/tmp/no such file.bz2", "r") != NULL);

    FILE *plain = fopen(path, "wb");
    unsigned in = 0, out = 0;
    file = BZ2_bzWriteOpen(&error, plain, 3, 0, 0);
    printf("write open %d", error);
    BZ2_bzWrite(&error, file, text, 1234);
    printf(" %d", error);
    BZ2_bzWriteClose(&error, file, 0, &in, &out);
    fwrite("tail", 1, 4, plain);
    fclose(plain);
    printf(" close %d %u %u\n", error, in, out);
    plain = fopen(path, "rb");
    file = BZ2_bzReadOpen(&error, plain, 0, 0, NULL, 0);
    read = BZ2_bzRead(&error, file, back, 5000);
    printf("read open %d %d", read, error);
    void *unused = NULL;
    int count = 0;
    BZ2_bzReadGetUnused(&error, file, &unused, &count);
    printf(" unused %d %.*s", count, count, (char *)unused);
    BZ2_bzReadClose(&error, file);
    printf(" close %d\n", error);
    fclose(plain);
    unlink(path);
    return 0;
}
