#include <ctype.h>
#include <inttypes.h>
#include <langinfo.h>
#include <locale.h>
#include <monetary.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

static int say(locale_t l, char *out, size_t size, const char *format, ...)
{
    va_list va;
    va_start(va, format);
    int r = vsnprintf_l(out, size, l, format, va);
    va_end(va);
    return r;
}

static void run(const char *name, locale_t l)
{
    char text[200], *end;
    wchar_t wide[50];
    mbstate_t state;
    printf("== %s %d\n", name, l != NULL);
    int r = snprintf_l(text, sizeof(text), l, "%.2f %d %s", 1234.5, 7, "x");
    printf("snprintf_l %d %s\n", r, text);
    r = sprintf_l(text, l, strcmp(name, "de") ? "%'d %g" : "%d %g", 1234567, 0.25);
    printf("sprintf_l %d %s\n", r, text);
    r = say(l, text, sizeof(text), "%.1f|%s", 2.5, "va");
    printf("vsnprintf_l %d %s\n", r, text);
    char *made = NULL;
    r = asprintf_l(&made, l, "%.3f", 9.125);
    printf("asprintf_l %d %s\n", r, made);
    free(made);
    printf_l(l, "printf_l %.2f %s\n", 3.75, "ok");
    fprintf_l(stdout, l, "fprintf_l %.2f %s\n", 4.75, "ok");
    double d = 0, d2 = 0;
    r = sscanf_l("1,5 2.5", l, "%lf %lf", &d, &d2);
    printf("sscanf_l %d %g %g\n", r, d, d2);
    d = strtod_l("3,25rest", &end, l);
    printf("strtod_l %g %s\n", d, end);
    d = strtof_l("3.25rest", &end, l);
    printf("strtof_l %g %s\n", d, end);
    long double ld = strtold_l("7,5x", &end, l);
    printf("strtold_l %Lg %s\n", ld, end);
    printf("ato %g %d %ld %lld\n", atof_l("2,5", l), atoi_l("42", l), atol_l("-43", l), atoll_l("99999999999", l));
    printf("strto %ld %lu %lld %llu\n", strtol_l("ff", &end, 16, l), strtoul_l("77", &end, 8, l),
           strtoll_l("-123456789012", &end, 10, l), strtoull_l("123456789012", &end, 10, l));
    printf("strtoq %lld %llu %lld %llu\n", strtoq_l("-5", &end, 10, l), strtouq_l("5", &end, 10, l),
           strtoimax_l("-6", &end, 10, l), strtoumax_l("6", &end, 10, l));
    int in[] = {'a', 'Z', '5', ' ', '.', 9, 0xe9, 0xc9};
    for (int k = 0; k < 8; ++k)
        printf("%02x %d%d%d%d%d%d%d%d%d%d%d %d%d%d%d%d%d %d %x %x\n", in[k], !!isalnum_l(in[k], l), !!isalpha_l(in[k], l),
               !!iscntrl_l(in[k], l), !!isdigit_l(in[k], l), !!isgraph_l(in[k], l), !!islower_l(in[k], l), !!isprint_l(in[k], l),
               !!ispunct_l(in[k], l), !!isspace_l(in[k], l), !!isupper_l(in[k], l), !!isxdigit_l(in[k], l),
               !!isblank_l(in[k], l), !!ishexnumber_l(in[k], l), !!isideogram_l(in[k], l), !!isnumber_l(in[k], l),
               !!isphonogram_l(in[k], l), !!isspecial_l(in[k], l), digittoint_l(in[k], l), tolower_l(in[k], l), toupper_l(in[k], l));
    wint_t win[] = {'a', 'Z', '5', ' ', 0xe9, 0x3b1, 0x4e2d, 0x3042, 0x20ac};
    for (int k = 0; k < 9; ++k)
        printf("%04x %d%d%d%d%d%d%d%d%d%d%d %d%d%d%d %x %x %d\n", win[k], !!iswalnum_l(win[k], l), !!iswalpha_l(win[k], l),
               !!iswcntrl_l(win[k], l), !!iswdigit_l(win[k], l), !!iswgraph_l(win[k], l), !!iswlower_l(win[k], l),
               !!iswprint_l(win[k], l), !!iswpunct_l(win[k], l), !!iswspace_l(win[k], l), !!iswupper_l(win[k], l),
               !!iswxdigit_l(win[k], l), !!iswblank_l(win[k], l), !!iswideogram_l(win[k], l), !!iswnumber_l(win[k], l),
               !!iswphonogram_l(win[k], l), towlower_l(win[k], l), towupper_l(win[k], l), wcwidth_l(win[k], l));
    printf("wctype %d %x\n", !!iswctype_l('a', wctype_l("alpha", l), l), towctrans_l('a', wctrans_l("toupper", l), l));
    memset(&state, 0, sizeof(state));
    size_t n = mbrtowc_l(wide, "\xc3\xa9", 2, &state, l);
    printf("mbrtowc_l %d %x\n", (int)n, n < 3 ? wide[0] : 0);
    memset(&state, 0, sizeof(state));
    n = mbstowcs_l(wide, "abc", 50, l);
    printf("mbstowcs_l %d %x\n", (int)n, wide[2]);
    n = wcstombs_l(text, L"xyz", sizeof(text), l);
    printf("wcstombs_l %d %s\n", (int)n, text);
    int one = wctomb_l(text, 0xe9, l), two = mblen_l("\xc3\xa9", 2, l), three = mbtowc_l(wide, "q", 1, l);
    printf("wctomb_l %d %d %d %d %d\n", one, two, three, btowc_l('b', l), wctob_l(L'c', l));
    n = wcrtomb_l(text, 0xe9, &state, l);
    printf("wcrtomb_l %d %d\n", (int)n, mbsinit_l(&state, l));
    printf("wcswidth_l %d %d\n", wcswidth_l(L"abc", 3, l), wcswidth_l(L"\x4e2d\x6587", 2, l));
    wchar_t *wend;
    printf("wcsto %g %g", wcstod_l(L"1,5", &wend, l), wcstof_l(L"1.5", &wend, l));
    printf(" %ld %lu", wcstol_l(L"-12", &wend, 10, l), wcstoul_l(L"12", &wend, 10, l));
    printf(" %lld %llu\n", wcstoll_l(L"-12", &wend, 10, l), wcstoull_l(L"12", &wend, 10, l));
    printf("cases %d %d %s\n", strcasecmp_l("ABC", "abc", l), strncasecmp_l("ABx", "aby", 2, l), strcasestr_l("Hello World", "WORLD", l));
    int c = strcoll_l("a", "B", l), w = wcscoll_l(L"a", L"B", l);
    printf("collate %d %d\n", (c > 0) - (c < 0), (w > 0) - (w < 0));
    char ka[100], kb[100];
    strxfrm_l(ka, "a", sizeof(ka), l);
    strxfrm_l(kb, "B", sizeof(kb), l);
    c = strcmp(ka, kb);
    printf("strxfrm_l %d\n", (c > 0) - (c < 0));
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    tm.tm_year = 109; tm.tm_mon = 11; tm.tm_mday = 5; tm.tm_wday = 6; tm.tm_hour = 13; tm.tm_yday = 338;
    if (strcmp(name, "de")) {
    strftime_l(text, sizeof(text), "%A %d %B %Y %p|%x|%X|%c", &tm, l);
    printf("strftime_l %s\n", text);
    wcsftime_l(wide, 50, L"%a %b", &tm, l);
    printf("wcsftime_l %ls\n", wide);
    }
    memset(&tm, 0, sizeof(tm));
    char *rest = strptime_l("05 12 2009 tail", "%d %m %Y", &tm, l);
    printf("strptime_l %d %d %d%s\n", tm.tm_mday, tm.tm_mon, tm.tm_year, rest ? rest : " null");
    printf("nl_langinfo_l %s %s %s\n", nl_langinfo_l(CODESET, l), nl_langinfo_l(DAY_2, l), nl_langinfo_l(RADIXCHAR, l));
    if (!strcmp(name, "de")) return;
    struct lconv *lc = localeconv_l(l);
    printf("localeconv_l '%s' '%s' '%s' '%s' %d\n", lc->decimal_point, lc->thousands_sep, lc->int_curr_symbol, lc->currency_symbol, lc->frac_digits);
    ssize_t money = strfmon_l(text, sizeof(text), l, "%n|%i|%!n", 1234.567, -1234.567, 5.0);
    printf("strfmon_l %d %s\n", (int)money, text);
    if (l) printf("next %x mb %d\n", nextwctype_l('0', wctype_l("digit", l), l), (int)MB_CUR_MAX_L(l));
}

static void every_character(void)
{
    setlocale(LC_ALL, "en_US.UTF-8");
    unsigned sum[6] = {0};
    for (unsigned ch = 0x80; ch < 0x30000; ++ch) {
        unsigned mix = ch * 2654435761u;
        if (iswalpha(ch)) sum[0] += mix;
        if (iswpunct(ch)) sum[1] += mix;
        if (iswprint(ch)) sum[2] += mix;
        sum[3] += mix * (unsigned)towupper(ch);
        sum[4] += mix * (unsigned)towlower(ch);
        sum[5] += mix * (unsigned)(wcwidth(ch) + 2);
    }
    printf("every character %08x %08x %08x %08x %08x %08x\n", sum[0], sum[1], sum[2], sum[3], sum[4], sum[5]);
    setlocale(LC_ALL, "C");
}

int main(void)
{
    every_character();
    run("null", NULL);
    run("C", newlocale(LC_ALL_MASK, "C", NULL));
    run("de", newlocale(LC_ALL_MASK, "de_DE.UTF-8", NULL));
    run("en", newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL));
    char text[100];
    ssize_t money = strfmon(text, sizeof(text), "%n %(n", 12.5, -3.25);
    printf("strfmon %d %s\n", (int)money, text);
    int in[] = {'a', '5', ' ', 0xe9};
    for (int k = 0; k < 4; ++k)
        printf("%d%d%d%d%d\n", !!ishexnumber(in[k]), !!isnumber(in[k]), !!isideogram(in[k]), !!isphonogram(in[k]), !!isspecial(in[k]));
    printf("%d%d%d %d%d %d\n", !!iswascii('a'), !!iswascii(200), !!iswblank(' '), !!iswhexnumber('f'), !!iswnumber('3'), !!iswideogram(0x4e2d));
    printf("unlocked %d %d %d\n", feof_unlocked(stdin) != 0, ferror_unlocked(stdin), fileno_unlocked(stdout));
    return 0;
}
