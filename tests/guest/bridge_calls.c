#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <malloc/malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <wchar.h>

static int (*volatile p_upper)(int) = __toupper;
static int (*volatile p_lower)(int) = __tolower;
static size_t (*volatile p_strlen)(const char *) = strlen;
static int (*volatile p_strcmp)(const char *, const char *) = strcmp;
static int (*volatile p_memcmp)(const void *, const void *, size_t) = memcmp;
static void *(*volatile p_memcpy)(void *, const void *, size_t) = memcpy;
static void *(*volatile p_memmove)(void *, const void *, size_t) = memmove;
static void *(*volatile p_memset)(void *, int, size_t) = memset;
static void *(*volatile p_memchr)(const void *, int, size_t) = memchr;
static size_t (*volatile p_wcslen)(const wchar_t *) = wcslen;
static int (*volatile p_wmemcmp)(const wchar_t *, const wchar_t *, size_t) = wmemcmp;
static wchar_t *(*volatile p_wmemcpy)(wchar_t *, const wchar_t *, size_t) = wmemcpy;

static unsigned seed = 1;
static unsigned next_random(void)
{
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static int sign(int v) { return (v > 0) - (v < 0); }

static int ctype_mismatches(void)
{
    static const int extra[] = {-1, -2, -128, -129, 256, 300, 0x100, 0xe9, 0xc9, 0xff, 0x7fffffff, 0x10000, 0x3a3};
    int bad = 0;
    for (int c = -1; c < 384; ++c) {
        bad += toupper(c) != p_upper(c);
        bad += tolower(c) != p_lower(c);
    }
    for (unsigned k = 0; k < sizeof(extra) / sizeof(extra[0]); ++k) {
        bad += toupper(extra[k]) != p_upper(extra[k]);
        bad += tolower(extra[k]) != p_lower(extra[k]);
    }
    return bad;
}

static void ctype_checks(void)
{
    printf("ctype C: mismatches %d, upper a %c, upper 0xe9 %#x\n", ctype_mismatches(), toupper('a'), toupper(0xe9));
    const char *latin = setlocale(LC_CTYPE, "en_US.ISO8859-1");
    printf("ctype latin-1: set %d, mismatches %d, upper 0xe9 changed %d\n", latin != NULL, ctype_mismatches(),
           toupper(0xe9) != 0xe9);
    const char *utf8 = setlocale(LC_CTYPE, "en_US.UTF-8");
    printf("ctype utf-8: set %d, mismatches %d\n", utf8 != NULL, ctype_mismatches());
    setlocale(LC_CTYPE, "C");
    printf("ctype back to C: mismatches %d, upper 0xe9 %#x\n", ctype_mismatches(), toupper(0xe9));
}

static void string_checks(void)
{
    static char a[300], b[300], c[300], d[300];
    int bad = 0, signs[3] = {0, 0, 0};
    for (int round = 0; round < 3000; ++round) {
        unsigned n = next_random() % 64, off = next_random() % 8;
        for (unsigned k = 0; k < 200; ++k) a[k] = b[k] = (char)('A' + next_random() % 20);
        if (round % 3) b[off + next_random() % (n + 1)] ^= (char)(1 + next_random() % 0x9f);
        a[off + n] = b[off + n] = 0;
        int x = memcmp(a + off, b + off, n), y = p_memcmp(a + off, b + off, n);
        bad += x != y;
        ++signs[sign(x) + 1];
        bad += strcmp(a + off, b + off) != p_strcmp(a + off, b + off);
        bad += strlen(a + off) != p_strlen(a + off);
        int ch = a[off + n / 2];
        bad += memchr(a + off, ch, n) != p_memchr(a + off, ch, n);
        bad += memchr(a + off, 0x7f, n) != p_memchr(a + off, 0x7f, n);
        unsigned len = next_random() % 100, from = next_random() % 100, to = next_random() % 100;
        memcpy(c, a, sizeof(a));
        memcpy(d, a, sizeof(a));
        bad += (memmove(c + to, c + from, len) == c + to) != (p_memmove(d + to, d + from, len) == d + to);
        bad += memcmp(c, d, sizeof(c)) != 0;
        bad += (memcpy(c + 200, b, len % 90) == c + 200) != (p_memcpy(d + 200, b, len % 90) == d + 200);
        bad += (memset(c + from, (int)(round * 7), len) == c + from) != (p_memset(d + from, (int)(round * 7), len) == d + from);
        bad += memcmp(c, d, sizeof(c)) != 0;
    }
    printf("string: mismatches %d, memcmp signs %d %d %d\n", bad, signs[0], signs[1], signs[2]);
    printf("memcmp zero length %d, strcmp equal %d\n", memcmp(a, b, 0), strcmp("same", "same"));
    printf("memcmp high byte sign %d, strcmp high byte sign %d\n", sign(memcmp("\x90", "\x10", 1)),
           sign(strcmp("\x90", "\x10")));
}

static void wide_checks(void)
{
    static wchar_t a[80], b[80], c[80], d[80];
    int bad = 0;
    for (int round = 0; round < 1000; ++round) {
        unsigned n = next_random() % 60;
        for (unsigned k = 0; k < 70; ++k) a[k] = b[k] = (wchar_t)(next_random() % 5 ? 'a' + k % 7 : 0x10000 + k);
        if (round & 1) b[next_random() % (n + 1)] = (wchar_t)-5;
        a[n] = 0;
        bad += wcslen(a) != p_wcslen(a);
        bad += wmemcmp(a, b, n) != p_wmemcmp(a, b, n);
        memset(c, 0, sizeof(c));
        memset(d, 0, sizeof(d));
        bad += (wmemcpy(c + 3, a, n) == c + 3) != (p_wmemcpy(d + 3, a, n) == d + 3);
        bad += memcmp(c, d, sizeof(c)) != 0;
    }
    printf("wide: mismatches %d, wmemcmp sign %d\n", bad, sign(wmemcmp(L"\x10000", L"\x01", 1)));
}

static void loop_checks(void)
{
    static const char text[] = "The Quick Brown Fox Jumps Over The Lazy Dog 0123456789";
    unsigned long upper = 0, lower = 0, lengths = 0, compares = 0;
    for (unsigned k = 0; k < 400000; ++k) {
        upper += (unsigned)toupper(text[k % 54]);
        lower += (unsigned)tolower(text[k % 54] + (int)(k & 1));
        lengths += strlen(text + k % 40);
        compares += memcmp(text + k % 3, text + 1, 8) == 0;
    }
    printf("loops: %lu %lu %lu %lu\n", upper, lower, lengths, compares);
}

static unsigned edx_after_strlen(const char *s, int through_pointer)
{
    unsigned eax, edx;
    if (through_pointer) {
        __asm__ volatile("subl $12, %%esp\n\tmovl %2, (%%esp)\n\tmovl $0x12345678, %%edx\n\tcall *%3\n\taddl $12, %%esp"
                         : "=&a"(eax), "=&d"(edx)
                         : "S"(s), "D"(p_strlen)
                         : "ecx", "memory", "cc");
    } else {
        __asm__ volatile("subl $12, %%esp\n\tmovl %2, (%%esp)\n\tmovl $0x12345678, %%edx\n\tcall _strlen\n\taddl $12, %%esp"
                         : "=&a"(eax), "=&d"(edx)
                         : "S"(s)
                         : "ecx", "memory", "cc");
    }
    return eax == 5 ? edx : 0xdead;
}

static void errno_checks(void)
{
    errno = 0;
    long v = strtol("99999999999999999999", NULL, 10);
    int first = errno;
    size_t n = strlen("errno stays");
    int second = errno;
    errno = 0;
    n += strlen("errno stays");
    printf("errno: %ld %d %d %d %zu\n", v, first == ERANGE, second == ERANGE, errno, n);
}

static void float_checks(void)
{
    volatile double x = 2.75;
    double sum = 0, roots = 0;
    for (int k = 0; k < 20000; ++k) {
        sum += floor(x + k % 17) - ceil(x - k % 5) + fabs(x - k % 9);
        roots += sqrt((double)(k % 100));
    }
    printf("float: %.6f %.6f %.3f\n", sum, roots, ldexp(x, 10));
}

static void pop_checks(void)
{
    long long quot = 0, rem = 0;
    unsigned dq = 0, dr = 0;
    for (int k = 1; k < 30000; ++k) {
        lldiv_t r = lldiv((long long)k * 1000003, k % 97 + 1);
        quot += r.quot;
        rem += r.rem;
        div_t s = div(k * 31, k % 13 + 1);
        dq += (unsigned)s.quot;
        dr += (unsigned)s.rem;
    }
    printf("callee pops: %lld %lld %u %u\n", quot, rem, dq, dr);
}

static unsigned generated_sum;

static void run_generated(void)
{
    enum { COUNT = 20000, SIZE = 512 };
    uint8_t *code = mmap(NULL, COUNT * SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (code == MAP_FAILED) return;
    for (int f = 0; f < COUNT; ++f) {
        uint8_t *p = code + f * SIZE;
        *p++ = 0xb8;
        memset(p, 0, 4);
        p += 4;
        for (int k = 0; k < 59; ++k) {
            uint32_t imm = (uint32_t)(f + k);
            *p++ = 0x05;
            memcpy(p, &imm, 4);
            p += 4;
        }
        *p = 0xc3;
    }
    for (int f = 0; f < COUNT; ++f) generated_sum += ((unsigned (*)(void))(void *)(code + f * SIZE))();
    munmap(code, COUNT * SIZE);
}

static int compares;

static int by_name(const void *a, const void *b)
{
    if (!compares++) run_generated();
    const char *x = *(const char *const *)a, *y = *(const char *const *)b;
    int r = strcmp(x, y);
    if (!r) r = (int)strlen(x) - (int)strlen(y);
    return r ? r : toupper(x[0]) - toupper(y[0]);
}

static void callback_checks(void)
{
    static char names[400][12];
    static char *list[400];
    for (int k = 0; k < 400; ++k) {
        snprintf(names[k], sizeof(names[k]), "n%05u", next_random() % 50000);
        list[k] = names[k];
    }
    qsort(list, 400, sizeof(list[0]), by_name);
    int sorted = 1;
    for (int k = 1; k < 400; ++k) sorted &= strcmp(list[k - 1], list[k]) <= 0;
    printf("qsort: sorted %d, generated %u, compares > 0 %d\n", sorted, generated_sum, compares > 0);
}

int main(void)
{
    ctype_checks();
    string_checks();
    wide_checks();
    loop_checks();
    printf("edx after strlen: %#x %#x\n", edx_after_strlen("hello", 0), edx_after_strlen("hello", 1));
    errno_checks();
    float_checks();
    pop_checks();
    callback_checks();
    printf("malloc_good_size %zu\n", malloc_good_size(17));
    return 0;
}
