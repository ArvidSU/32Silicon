// sdk: 10.6
// The zlib data compressor and decompressor components, whole and in pieces.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static char source[6000], packed[8000], back[8000];

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    for (int k = 0; k < sizeof source; ++k) source[k] = "the quick brown fox "[k % 20] + (k % 700 == 0);
    ComponentInstance pack = OpenDefaultComponent(DataCompressorComponentType, zlibDataCompressorSubType);
    ComponentInstance unpack = OpenDefaultComponent(DataDecompressorComponentType, zlibDataCompressorSubType);
    printf("open %d %d\n", pack != NULL, unpack != NULL);
    UInt32 room = 0, used = 0, slop = 99;
    printf("buffer size %ld", (long)DataCodecGetCompressBufferSize(pack, sizeof source, &room));
    printf(" %s\n", room >= sizeof source && room < sizeof packed ? "a little more" : "other");
    fprintf(stderr, "room %lu\n", (unsigned long)room);
    printf("interrupt safe %ld", (long)DataCodecBeginInterruptSafe(unpack, sizeof source));
    printf(" %ld\n", (long)DataCodecEndInterruptSafe(unpack));
    printf("compress %ld", (long)DataCodecCompress(pack, source, sizeof source, packed, sizeof packed, &used, &slop));
    printf(" smaller %d header %02x slop %lu\n", used > 0 && used < 1000, packed[0] & 0xff, (unsigned long)slop);
    fprintf(stderr, "used %lu\n", (unsigned long)used);
    printf("decompress %ld", (long)DataCodecDecompress(unpack, packed, used, back, sizeof source));
    printf(" same %d\n", !memcmp(source, back, sizeof source));
    memset(back, 0, sizeof back);
    printf("into more room %ld", (long)DataCodecDecompress(unpack, packed, used, back, sizeof back));
    printf(" same %d\n", !memcmp(source, back, sizeof source));
    long err = DataCodecDecompress(unpack, packed, used, back, 100);
    printf("too little room %s\n", err ? "fails" : "works");
    fprintf(stderr, "too little %ld\n", err);
    memset(packed + 10, 0x55, 20);
    err = DataCodecDecompress(unpack, packed, used, back, sizeof back);
    printf("damaged %s\n", err ? "fails" : "works");
    fprintf(stderr, "damaged %ld\n", err);
    err = DataCodecCompress(pack, source, sizeof source, packed, 10, &used, &slop);
    printf("compress into little %s\n", err ? "fails" : "works");
    fprintf(stderr, "little %ld\n", err);
    CloseComponent(pack);
    CloseComponent(unpack);
    pack = OpenDefaultComponent(DataCompressorComponentType, zlibDataCompressorSubType);
    unpack = OpenDefaultComponent(DataDecompressorComponentType, zlibDataCompressorSubType);
    void *in = source, *out = packed;
    unsigned long in_left = 0, in_total = 0, out_left = sizeof packed, out_total = 0;
    Boolean done = false;
    err = noErr;
    int calls = 0;
    while (!err && !done && calls++ < 20) {
        int last = (char *)in >= source + sizeof source - 1500;
        in_left = last ? source + sizeof source - (char *)in : 1500;
        err = DataCodecCompressPartial(pack, &in, &in_left, &in_total, &out, &out_left, &out_total, last, &done);
    }
    printf("in pieces %ld done %d in %lu left %lu\n", err, done, in_total, in_left);
    unsigned long size = out_total;
    memset(back, 0, sizeof back);
    in = packed, out = back;
    in_total = out_total = 0;
    out_left = sizeof back;
    done = false;
    calls = 0;
    while (!err && !done && calls++ < 50) {
        unsigned long left = packed + size - (char *)in;
        in_left = left > 30 ? 30 : left;
        err = DataCodecDecompressPartial(unpack, &in, &in_left, &in_total, &out, &out_left, &out_total, &done);
    }
    printf("back in pieces %ld done %d out %lu same %d\n", err, done, out_total, !memcmp(source, back, sizeof source));
    printf("compressing with the decompressor %ld\n", (long)DataCodecCompress(unpack, source, 10, packed, sizeof packed, &used, &slop));
    printf("close %d", CloseComponent(pack));
    printf(" %d\n", CloseComponent(unpack));
    return 0;
}
