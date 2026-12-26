// sdk: 10.6
#include <errno.h>
#include <iconv.h>
#include <localcharset.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int utf8_encodestr(const uint16_t *, size_t, uint8_t *, size_t *, size_t, uint16_t, int);
int utf8_decodestr(const uint8_t *, size_t, uint16_t *, size_t *, size_t, uint16_t, int, size_t *);

static int sets, found, passed;
static int one(unsigned int count, const char *const *names, void *data)
{
    ++sets;
    passed += !strcmp(data, "data");
    for (unsigned k = 0; k < count; ++k) found |= !strcmp(names[k], "UTF-8") | !strcmp(names[k], "ISO-8859-1") << 1 | !strcmp(names[k], "SHIFT_JIS") << 2 | !strcmp(names[k], "KOI8-R") << 3 | !strcmp(names[k], "MACINTOSH") << 4;
    return 0;
}
static int stop(unsigned int count, const char *const *names, void *data) { return ++*(int *)data == 3; }

static void seen(unsigned int c, void *data) { printf(" %x", c); }

static void encode(const uint16_t *s, size_t n, size_t space, int flags)
{
    uint8_t out[64];
    size_t length = 999;
    memset(out, 0xee, sizeof(out));
    int r = utf8_encodestr(s, n * 2, out, &length, space, '_', flags);
    printf("encode %d %d", r, (int)length);
    for (int k = 0; k < 14; ++k) printf(" %02x", out[k]);
    printf("\n");
}
static void decode(const char *s, size_t space, int flags)
{
    uint16_t out[64];
    size_t length = 999, used = 777;
    memset(out, 0xee, sizeof(out));
    int r = utf8_decodestr((const uint8_t *)s, strlen(s), out, &length, space, '_', flags, &used);
    printf("decode %d %d %d", r, (int)length, length ? (int)used : 0);
    for (int k = 0; k < 9; ++k) printf(" %04x", out[k]);
    printf("\n");
}

int main(void)
{
    printf("plain %s", locale_charset());
    setlocale(LC_ALL, "en_US.UTF-8");
    printf(" utf8 %s", locale_charset());
    setlocale(LC_ALL, "en_US.ISO8859-1");
    printf(" latin %s\n", locale_charset());
    setlocale(LC_ALL, "C");

    iconvlist(one, "data");
    printf("sets %d same data %d found %d\n", sets > 50, passed == sets, found);
    int calls = 0;
    iconvlist(stop, &calls);
    printf("stopped after %d\n", calls);

    iconv_t c = iconv_open("ASCII", "UTF-8");
    int value = 9;
    int r = iconvctl(c, ICONV_TRIVIALP, &value);
    printf("trivial %d %d", r, value);
    r = iconvctl(c, ICONV_GET_TRANSLITERATE, &value);
    printf(" transliterate %d %d", r, value);
    r = iconvctl(c, ICONV_GET_DISCARD_ILSEQ, &value);
    printf(" discard %d %d\n", r, value);
    char text[] = "a\xe2\x82\xac" "b", out[32] = "", *in = text, *to = out;
    size_t left = strlen(text), space = sizeof(out);
    errno = 0;
    size_t n = iconv(c, &in, &left, &to, &space);
    printf("convert %d %d left %d\n", (int)n, errno, (int)left);
    value = 1;
    r = iconvctl(c, ICONV_SET_DISCARD_ILSEQ, &value);
    value = 9;
    int again = iconvctl(c, ICONV_GET_DISCARD_ILSEQ, &value);
    printf("set %d get %d %d", r, again, value);
    in = text, to = out, left = strlen(text), space = sizeof(out);
    memset(out, 0, sizeof(out));
    n = iconv(c, 0, 0, 0, 0);
    n = iconv(c, &in, &left, &to, &space);
    printf(" out %s left %d\n", out, (int)left);
    errno = 0;
    r = iconvctl(c, 99, &value);
    printf("wrong request %d %d\n", r, errno);
    iconv_close(c);
    c = iconv_open("UTF-8", "UTF-8");
    r = iconvctl(c, ICONV_TRIVIALP, &value);
    printf("same %d %d\n", r, value);
    struct iconv_hooks hooks = {seen, 0, 0};
    r = iconvctl(c, ICONV_SET_HOOKS, &hooks);
    printf("hooks %d", r);
    in = text, to = out, left = strlen(text), space = sizeof(out);
    iconv(c, &in, &left, &to, &space);
    printf("\n");
    iconv_close(c);

    const uint16_t word[] = {'a', 0xe9, '/', 0x20ac, 0xd83d, 0xde00, 'z'}, lone[] = {'a', 0xd83d, 'b'}, zero[] = {'a', 0, 'b'};
    encode(word, 7, 64, 0);
    encode(word, 7, 64, 2);
    encode(word, 7, 64, 4);
    encode(word, 7, 6, 0);
    encode(word, 7, 7, 0);
    encode(word, 7, 8, 0);
    encode(word, 7, 7, 2);
    const uint16_t marks[] = {0xac01, 0x212b, 0x1e69, 0xf900};
    encode(marks, 4, 64, 4);
    encode(lone, 3, 64, 0);
    encode(zero, 3, 64, 0);
    const uint16_t turned[] = {0x6100, 0xe900};
    encode(turned, 2, 64, 1);
    decode("a\xc3\xa9/\xe2\x82\xac\xf0\x9f\x98\x80z", 128, 0);
    decode("a\xc3\xa9z", 128, 4);
    decode("ae\xcc\x81z", 128, 8);
    decode("a\xc3\xa9z", 4, 0);
    decode("a\xc3\xa9z", 6, 0);
    decode("a\xffz", 128, 0);
    decode("\xe1\x84\x80\xe1\x85\xa1\xe1\x86\xa8", 128, 8);
    decode("s\xcc\xa3\xcc\x87", 128, 8);
    decode("a\xc3", 128, 0);
    decode("ab", 128, 1);
    decode("e\xcc\x81", 128, 8);
    decode("e\xcc\x81" "ab", 128, 8);
    decode("a\xcc\x80\xcc\x81", 128, 8);
    decode("\xea\xb0\x81", 128, 4);
    decode("\xc0\x80", 128, 0);
    decode("\xe2\x82", 128, 0);
    decode("\xed\xa0\xbd", 128, 0);
    return 0;
}
