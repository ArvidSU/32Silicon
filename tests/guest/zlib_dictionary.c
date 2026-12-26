// sdk: 10.6
#include <stdio.h>
#include <string.h>
#include <zlib.h>

int main(void)
{
    static const Bytef dictionary[] = "hello world common words", input[] = "hello world, these are common words, common words, hello";
    Bytef packed[300], open[300];
    z_stream s;
    printf("version %s same major %d\n", zlibVersion(), zlibVersion()[0] == ZLIB_VERSION[0]);
    for (int k = 2; k >= -6; --k) printf("%d '%s' ", k, zError(k));
    printf("\n");
    memset(&s, 0, sizeof(s));
    printf("deflate init %d", deflateInit(&s, 6));
    printf(" dictionary %d adler %lx", deflateSetDictionary(&s, dictionary, sizeof(dictionary)), s.adler);
    s.next_in = (Bytef *)input;
    s.avail_in = sizeof(input);
    s.next_out = packed;
    s.avail_out = sizeof(packed);
    printf(" params %d", deflateParams(&s, 9, Z_FILTERED));
    printf(" deflate %d", deflate(&s, Z_FINISH));
    int size = (int)s.total_out;
    printf(" in %lu left %u small %d\n", s.total_in, s.avail_in, size < (int)sizeof(input));
    printf("late dictionary %d\n", deflateSetDictionary(&s, dictionary, sizeof(dictionary)));
    printf("reset %d in %lu out %lu adler %lx", deflateReset(&s), s.total_in, s.total_out, s.adler);
    s.next_in = (Bytef *)input;
    s.avail_in = sizeof(input);
    Bytef again[300];
    s.next_out = again;
    s.avail_out = sizeof(again);
    printf(" deflate %d larger %d", deflate(&s, Z_FINISH), (int)s.total_out > size);
    int plain = (int)s.total_out;
    printf(" end %d\n", deflateEnd(&s));
    memset(&s, 0, sizeof(s));
    inflateInit(&s);
    s.next_in = packed;
    s.avail_in = (uInt)size;
    s.next_out = open;
    s.avail_out = sizeof(open);
    printf("inflate wants dictionary %d adler %lx", inflate(&s, Z_FINISH), s.adler);
    printf(" wrong %d", inflateSetDictionary(&s, input, 5));
    printf(" right %d", inflateSetDictionary(&s, dictionary, sizeof(dictionary)));
    printf(" inflate %d %d total %lu\n", inflate(&s, Z_FINISH), !memcmp(open, input, sizeof(input)), s.total_out);
    printf("reset %d total %lu", inflateReset(&s), s.total_out);
    s.next_in = again;
    s.avail_in = (uInt)plain;
    s.next_out = open;
    s.avail_out = sizeof(open);
    memset(open, 0, sizeof(open));
    printf(" inflate %d %d msg %s", inflate(&s, Z_FINISH), !memcmp(open, input, sizeof(input)), s.msg ? s.msg : "none");
    printf(" sync point %d", inflateSyncPoint(&s));
    inflateReset(&s);
    s.next_in = (Bytef *)"junk that is not zlib";
    s.avail_in = 20;
    printf(" junk %d %s", inflate(&s, Z_FINISH), s.msg ? s.msg : "none");
    printf(" end %d end again %d\n", inflateEnd(&s), inflateEnd(&s));
    printf("null reset %d %d params %d\n", deflateReset(NULL), inflateReset(NULL), deflateParams(NULL, 1, 0));
    return 0;
}
