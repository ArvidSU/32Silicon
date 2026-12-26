#include <stdio.h>
#include <string.h>
#include <zlib.h>

int main(void)
{
    static const char text[] = "the quick brown fox jumps over the lazy dog, again and again and again and again";
    unsigned char packed[256], unpacked[256];
    uLongf packed_size = sizeof(packed), unpacked_size = sizeof(unpacked);
    int status = compress2(packed, &packed_size, (const Bytef *)text, sizeof(text), 9);
    printf("compress2 %d, smaller %d\n", status, packed_size < sizeof(text));
    status = uncompress(unpacked, &unpacked_size, packed, packed_size);
    printf("uncompress %d, size %lu, same %d\n", status, (unsigned long)unpacked_size, !memcmp(unpacked, text, sizeof(text)));

    z_stream stream;
    memset(&stream, 0, sizeof(stream));
    status = inflateInit(&stream);
    printf("inflateInit %d\n", status);
    stream.next_in = packed;
    stream.avail_in = (uInt)packed_size;
    unsigned char out[256];
    size_t produced = 0;
    int calls = 0;
    do {
        stream.next_out = out + produced;
        stream.avail_out = 7;
        status = inflate(&stream, Z_NO_FLUSH);
        produced = (size_t)(stream.next_out - out);
        ++calls;
    } while (status == Z_OK && calls < 100);
    printf("inflate %d after %d calls, total in %lu out %lu, same %d\n", status, calls > 5, stream.total_in,
           stream.total_out, produced == sizeof(text) && !memcmp(out, text, sizeof(text)));
    printf("inflateEnd %d\n", inflateEnd(&stream));

    memset(&stream, 0, sizeof(stream));
    unsigned char bad[] = {0x78, 0x9c, 0xff, 0xff, 0xff, 0xff};
    inflateInit(&stream);
    stream.next_in = bad;
    stream.avail_in = sizeof(bad);
    stream.next_out = out;
    stream.avail_out = sizeof(out);
    status = inflate(&stream, Z_FINISH);
    printf("corrupt data %d, message %s\n", status, stream.msg ? "set" : "none");
    inflateEnd(&stream);

    printf("crc32 %08lx adler32 %08lx\n", crc32(0, (const Bytef *)text, sizeof(text) - 1),
           adler32(1, (const Bytef *)text, sizeof(text) - 1));
    return 0;
}
