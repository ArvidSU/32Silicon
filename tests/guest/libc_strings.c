// sdk: 10.6
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

static int sign(int x) { return (x > 0) - (x < 0); }

static void hex(const char *label, const void *p, size_t n) {
    printf("%s", label);
    for (size_t i = 0; i < n; i++)
        printf(" %02x", ((const unsigned char *)p)[i]);
    printf("\n");
}

static void classes(const char *label) {
    static const struct { const char *name; int (*f)(int); } is[] = {
        {"alnum", isalnum}, {"alpha", isalpha}, {"cntrl", iscntrl}, {"digit", isdigit}, {"graph", isgraph}, {"lower", islower},
        {"print", isprint}, {"punct", ispunct}, {"space", isspace}, {"upper", isupper}, {"xdigit", isxdigit}, {"blank", isblank}};
    for (int k = 0; k < 12; k++) {
        int (*volatile f)(int) = is[k].f;
        unsigned char map[32] = {0};
        for (int c = 0; c < 256; c++)
            if (f(c))
                map[c >> 3] |= 1 << (c & 7);
        printf("%s is%s eof %d", label, is[k].name, f(EOF) != 0);
        hex("", map, 32);
    }
    uint32_t up = 0, low = 0;
    for (int c = 0; c < 256; c++)
        up = up * 31 + (uint32_t)toupper(c), low = low * 31 + (uint32_t)tolower(c);
    printf("%s toupper %08x tolower %08x %d %d %d\n", label, up, low, toupper(0xe9), tolower(0xc9), toupper(EOF));
}

static int va(char *b, size_t n, const char *f, ...) {
    va_list l;
    va_start(l, f);
    int r = vsnprintf(b, n, f, l);
    va_end(l);
    return r;
}

static int compare(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

int main(void) {
    char b[256], c[64];
    classes("C");
    printf("setlocale %s mb_cur_max %d\n", setlocale(LC_ALL, NULL), (int)MB_CUR_MAX);
    printf("setlocale %s\n", setlocale(LC_ALL, "") ? "set" : "null");
    printf("en_US.UTF-8 %s", setlocale(LC_ALL, "en_US.UTF-8"));
    printf(" mb_cur_max %d\n", (int)MB_CUR_MAX);
    classes("utf8");
    printf("wide: %d %d %d %d %d\n", iswalpha(0xe9) != 0, iswspace(0x3000) != 0, (int)towupper(0xe9), (int)towlower(0x416), iswdigit('5') != 0);
    struct lconv *lc = localeconv();
    printf("lconv '%s' '%s' '%s' '%s' '%s' '%s' %d %d\n", lc->decimal_point, lc->thousands_sep, lc->int_curr_symbol, lc->currency_symbol,
           lc->mon_decimal_point, lc->mon_thousands_sep, lc->int_frac_digits, lc->p_cs_precedes);
    hex("grouping", lc->grouping, 2);
    printf("strcoll %d %d %d\n", sign(strcoll("abc", "ABD")), sign(strcoll("Zebra", "apple")), sign(strcoll("cote", "c\xc3\xb4te")));
    strxfrm(b, "Zebra", sizeof b);
    strxfrm(c, "apple", sizeof c);
    printf("strxfrm order %d\n", sign(strcmp(b, c)));
    wchar_t w[32];
    memset(w, 0x55, sizeof w);
    printf("mbstowcs %d", (int)mbstowcs(w, "a\xc3\xa9\xe2\x82\xac", 32));
    printf(" %x %x %x %x\n", (int)w[0], (int)w[1], (int)w[2], (int)w[3]);
    printf("mbstowcs bad %d count %d\n", (int)mbstowcs(w, "a\xff", 32), (int)mbstowcs(NULL, "a\xc3\xa9", 0));
    memset(b, 0x55, 16);
    printf("wcstombs %d", (int)wcstombs(b, L"a\u00e9\u20ac", 16));
    hex("", b, 9);
    printf("wctob %d %d btowc %x %x\n", wctob(L'a'), wctob(0xe9), btowc('a'), btowc(0xe9));
    printf("mblen %d %d %d %d\n", mblen("\xc3\xa9", 4), mblen("", 4), mblen("\xc3", 1), mblen(NULL, 0));
    mbstate_t state;
    memset(&state, 0, sizeof state);
    wchar_t one = 0;
    printf("mbrtowc %d %d %x\n", (int)mbrtowc(&one, "\xc3", 1, &state), (int)mbrtowc(&one, "\xa9", 1, &state), (int)one);
    swprintf(w, 32, L"%d %ls %s %5.2f", 42, L"wide", "narrow", 3.14159);
    printf("swprintf %ls len %d\n", w, (int)wcslen(w));
    printf("swprintf too small %d\n", swprintf(w, 4, L"%d", 123456));
    printf("wcs %d %d %d %ls %ls\n", sign(wcscmp(L"a", L"b")), sign(wcsncmp(L"abc", L"abd", 2)), (int)(wcschr(L"hello", L'l') - L"hello") * 0 + 1, wcsstr(L"hello", L"ll"), wcsrchr(L"hello", L'l'));
    printf("wcstol %ld wcstod %g\n", wcstol(L" -0x1f", NULL, 16), wcstod(L"2.5e3x", NULL));
    printf("setlocale back %s\n", setlocale(LC_ALL, "C"));
    printf("bad locale %s\n", setlocale(LC_ALL, "xx_YY") ? "set" : "null");

    static const char *numbers[] = {"42", " -17abc", "0x1F", "077", "2147483648", "-2147483649", "4294967296", "99999999999999999999", "", "+", "0x", "1e3", " 12 34"};
    for (int i = 0; i < 13; i++) {
        char *e1, *e2, *e3;
        errno = 0;
        long l = strtol(numbers[i], &e1, 0);
        int n1 = errno;
        errno = 0;
        unsigned long u = strtoul(numbers[i], &e2, 0);
        int n2 = errno;
        errno = 0;
        long long ll = strtoll(numbers[i], &e3, 10);
        printf("'%s': strtol %ld at %d errno %d strtoul %lu at %d errno %d strtoll %lld at %d errno %d atoi %d atol %ld atoll %lld\n", numbers[i], l,
               (int)(e1 - numbers[i]), n1, u, (int)(e2 - numbers[i]), n2, ll, (int)(e3 - numbers[i]), errno, atoi(numbers[i]), atol(numbers[i]), atoll(numbers[i]));
    }
    static const char *reals[] = {"1.5", "  -2.25e2x", ".5", "5.", "1e", "0x1.8p1", "inf", "INFINITYx", "nan", "1e400", "1e-400", "3.4028236e38", "0.1", "", "-", "1,5", "4.9406564584124654e-324"};
    for (int i = 0; i < 17; i++) {
        char *e;
        errno = 0;
        double d = strtod(reals[i], &e);
        int n = errno, at = (int)(e - reals[i]);
        errno = 0;
        float f = strtof(reals[i], &e);
        printf("'%s': strtod %.17g at %d errno %d strtof %.9g errno %d atof %g\n", reals[i], d, at, n, f, errno, atof(reals[i]));
    }

    printf("%d|%5d|%-5d|%05d|%+d|% d|%x|%X|%#x|%o|%#o|%u|%c|%%|%5s|%-5s|%.2s\n", -42, 42, 42, 42, 42, 42, 255, 255, 255, 8, 8, 4000000000u, 'c', "ab", "ab", "abcdef");
    printf("%f|%.0f|%.1f|%e|%E|%g|%G|%10.3f|%-10.3f|%+.2f|%#.0f|%a\n", 3.14159, 2.5, 0.25, 12345.678, 0.00012, 1e-5, 1e20, 3.14159, 3.14159, 1.005, 3.0, 1.5);
    printf("%f %e %g %.3g %.10g %5.1f\n", 1e15, 0.0, 100000.0, 1234567.0, 0.1, -0.04);
    printf("%f %f %f %F %05f\n", (double)INFINITY, -(double)INFINITY, (double)NAN, (double)INFINITY, (double)INFINITY);
    printf("%hd %hhd %ld %lld %qd %zu %jd %td\n", (short)70000, (char)300, 1L, 1LL << 40, 5LL, (size_t)9, (intmax_t)-3, (ptrdiff_t)4);
    printf("%p %p %s %.3s %*d %-*d| %.*f\n", (void *)0, (void *)0x1234, (char *)NULL, (char *)NULL, 6, 42, 6, 42, 2, 1.23456);
    printf("%2$s %1$s %1$s\n", "one", "two");
    printf("%.3d|%8.3d|%-8.3d|%+.3d|%.0d|\n", 5, 5, 5, 5, 0);
    printf("%lc %ls %C %S\n", (wint_t)L'x', L"wide", (wint_t)L'y', L"WIDE");
    printf("snprintf %d '%s'", snprintf(b, 4, "%d", 123456), b);
    printf(" va %d '%s'\n", va(b, 8, "%s-%d", "abcdef", 77), b);
    int got = 0, i1 = 9, i2 = 9;
    float f1 = 9;
    double d1 = 9;
    char s1[16] = "?", s2[16] = "?";
    got = sscanf("12 0x1f 3.5 2.25 word [abc]", "%d %i %f %lf %s [%[a-c]]", &i1, &i2, &f1, &d1, s1, s2);
    printf("sscanf %d: %d %d %g %g %s %s\n", got, i1, i2, f1, d1, s1, s2);
    got = sscanf("12abc", "%d%n%3c", &i1, &i2, s1);
    s1[3] = 0;
    printf("sscanf %d: %d %d %s, empty %d, mismatch %d, skip %d\n", got, i1, i2, s1, sscanf("", "%d", &i1), sscanf("x", "%d", &i1), sscanf("1 2", "%*d %d", &i1));

    printf("strcasecmp %d %d strncasecmp %d\n", sign(strcasecmp("HeLLo", "hello")), sign(strcasecmp("a", "B")), sign(strncasecmp("HELp", "helm", 3)));
    printf("strcasestr %s strnstr %s strpbrk %s strspn %d strcspn %d\n", strcasestr("Hello World", "WORLD"), strnstr("find me here", "me", 7), strpbrk("key=value", "=:"), (int)strspn("12345abc", "0123456789"), (int)strcspn("abc123", "0123456789"));
    printf("strnstr short %s\n", strnstr("find me here", "here", 9) ? "found" : "null");
    memset(b, 'x', 20);
    printf("strlcpy %d '%s'", (int)strlcpy(b, "abcdefgh", 5), b);
    printf(" strlcat %d '%s'", (int)strlcat(b, "WXYZ", 7), b);
    printf(" full %d\n", (int)strlcat(b, "Q", 3));
    memset(b, 'x', 12);
    strncpy(b, "ab", 5);
    hex("strncpy pads", b, 7);
    strcpy(b, "a,b,,c");
    char *last, *t = strtok_r(b, ",", &last);
    printf("strtok_r");
    for (; t; t = strtok_r(NULL, ",", &last))
        printf(" '%s'", t);
    strcpy(b, "a,b,,c");
    char *walk = b;
    printf(" strsep");
    while ((t = strsep(&walk, ",")))
        printf(" '%s'", t);
    printf("\n");
    swab("abcdef", c, 6);
    c[6] = 0;
    bcopy("0123456789", b, 11);
    bcopy(b, b + 2, 8);
    printf("swab %s bcopy overlap %s rindex %s\n", c, b, rindex("a/b/c", '/'));
    for (int e = -1; e < 110; e++)
        printf("%d %s\n", e, strerror(e));
    printf("strerror_r %d", strerror_r(2, b, 8));
    printf(" '%s'\n", b);
    int numbers2[] = {5, 3, 9, 1, 7}, key = 7;
    qsort(numbers2, 5, 4, compare);
    printf("bsearch %d missing %d\n", (int)((int *)bsearch(&key, numbers2, 5, 4, compare) - numbers2), bsearch(&(int){4}, numbers2, 5, 4, compare) == NULL);
    div_t dv = div(-7, 2);
    ldiv_t lv = ldiv(-7, 2);
    printf("div %d %d ldiv %ld %ld abs %d %d\n", dv.quot, dv.rem, lv.quot, lv.rem, abs(-5), abs(INT_MIN));
    int dec, neg;
    printf("ecvt %s", ecvt(-123.456, 5, &dec, &neg));
    printf(" %d %d fcvt %s", dec, neg, fcvt(0.00123, 4, &dec, &neg));
    printf(" %d %d gcvt %s\n", dec, neg, gcvt(1234567.0, 5, b));
    srand(1);
    int r1 = rand(), r2 = rand();
    srandom(1);
    long q1 = random(), q2 = random();
    srand48(1);
    printf("rand %d %d random %ld %ld drand48 %.17g lrand48 %ld RAND_MAX %d\n", r1, r2, q1, q2, drand48(), lrand48(), RAND_MAX);
    unsigned r3 = 5;
    int r4 = rand_r(&r3);
    printf("rand_r %d %u\n", r4, r3);
    return 0;
}
