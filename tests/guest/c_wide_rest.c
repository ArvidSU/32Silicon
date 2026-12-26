// sdk: 10.6
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <runetype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <vis.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static locale_t french, utf8;
static FILE *file;

static FILE *holding(const char *text)
{
    if (file) fclose(file);
    file = tmpfile();
    fputs(text, file);
    rewind(file);
    return file;
}
static const char *written(void)
{
    static char text[512];
    rewind(file);
    text[fread(text, 1, sizeof(text) - 1, file)] = 0;
    return text;
}
static const char *narrow(const wchar_t *w)
{
    static char text[4][256];
    static int turn;
    char *out = text[turn = (turn + 1) & 3], *p = out;
    for (; w && *w && p < out + 240; ++w) p += sprintf(p, *w < 127 && *w > 31 ? "%c" : "{%x}", (int)*w);
    *p = 0;
    return out;
}

static int v_fprintf_l(FILE *f, locale_t l, const char *format, ...) { va_list a; va_start(a, format); int n = vfprintf_l(f, l, format, a); va_end(a); return n; }
static int v_sprintf_l(char *s, locale_t l, const char *format, ...) { va_list a; va_start(a, format); int n = vsprintf_l(s, l, format, a); va_end(a); return n; }
static int v_asprintf_l(char **s, locale_t l, const char *format, ...) { va_list a; va_start(a, format); int n = vasprintf_l(s, l, format, a); va_end(a); return n; }
static int v_printf_l(locale_t l, const char *format, ...) { va_list a; va_start(a, format); int n = vprintf_l(l, format, a); va_end(a); return n; }
static int v_fscanf(FILE *f, const char *format, ...) { va_list a; va_start(a, format); int n = vfscanf(f, format, a); va_end(a); return n; }
static int v_fscanf_l(FILE *f, locale_t l, const char *format, ...) { va_list a; va_start(a, format); int n = vfscanf_l(f, l, format, a); va_end(a); return n; }
static int v_sscanf_l(const char *s, locale_t l, const char *format, ...) { va_list a; va_start(a, format); int n = vsscanf_l(s, l, format, a); va_end(a); return n; }
static int v_scanf(const char *format, ...) { va_list a; va_start(a, format); int n = vscanf(format, a); va_end(a); return n; }
static int v_scanf_l(locale_t l, const char *format, ...) { va_list a; va_start(a, format); int n = vscanf_l(l, format, a); va_end(a); return n; }
static int v_fwprintf(FILE *f, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vfwprintf(f, format, a); va_end(a); return n; }
static int v_fwprintf_l(FILE *f, locale_t l, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vfwprintf_l(f, l, format, a); va_end(a); return n; }
static int v_swprintf_l(wchar_t *s, size_t size, locale_t l, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vswprintf_l(s, size, l, format, a); va_end(a); return n; }
static int v_wprintf(const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vwprintf(format, a); va_end(a); return n; }
static int v_wprintf_l(locale_t l, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vwprintf_l(l, format, a); va_end(a); return n; }
static int v_fwscanf(FILE *f, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vfwscanf(f, format, a); va_end(a); return n; }
static int v_fwscanf_l(FILE *f, locale_t l, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vfwscanf_l(f, l, format, a); va_end(a); return n; }
static int v_swscanf(const wchar_t *s, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vswscanf(s, format, a); va_end(a); return n; }
static int v_swscanf_l(const wchar_t *s, locale_t l, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vswscanf_l(s, l, format, a); va_end(a); return n; }
static int v_wscanf(const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vwscanf(format, a); va_end(a); return n; }
static int v_wscanf_l(locale_t l, const wchar_t *format, ...) { va_list a; va_start(a, format); int n = vwscanf_l(l, format, a); va_end(a); return n; }

static void narrow_streams(void)
{
    char text[64], *made = NULL;
    double d = 0;
    int n = 0, k;
    holding("");
    k = v_fprintf_l(file, french, "%.2f|%d", 1.5, 7);
    printf("vfprintf_l %d %s\n", k, written());
    k = v_sprintf_l(text, french, "%g %s", 2.25, "x");
    printf("vsprintf_l %d %s\n", k, text);
    k = v_asprintf_l(&made, french, "%5.1f", 3.5);
    printf("vasprintf_l %d %s\n", k, made);
    k = asprintf(&made, "%s-%d-%lld-%.1f", "a", 5, 1LL << 40, 0.5);
    printf("asprintf %d %s\n", k, made);
    k = v_printf_l(french, "vprintf_l %.1f", 4.5);
    printf(" %d\n", k);
    k = printf_l(french, "printf_l %.1f", 4.5);
    printf(" %d\n", k);
    k = v_fscanf(holding("12 word 3.5"), "%d %s %lf", &n, text, &d);
    printf("vfscanf %d %d %s %g\n", k, n, text, d);
    k = v_fscanf_l(holding("12 3,5"), french, "%d %lf", &n, &d);
    printf("vfscanf_l %d %d %g\n", k, n, d);
    k = fscanf_l(holding("1,25"), french, "%lf", &d);
    printf("fscanf_l %d %g\n", k, d);
    k = v_sscanf_l("0x1f;9,5", french, "%i;%lf", &n, &d);
    printf("vsscanf_l %d %d %g\n", k, n, d);
    freopen("/dev/null", "r", stdin);
    printf("scanf at the end %d", scanf("%d", &n));
    printf(" %d", scanf_l(french, "%d", &n));
    printf(" %d", v_scanf("%d", &n));
    printf(" %d\n", v_scanf_l(french, "%d", &n));
    holding("line one\nline two");
    printf("getc_unlocked %c", getc_unlocked(file));
    putc_unlocked('L', file);
    printf(" eof %d error %d", feof(file), ferror(file));
    clearerr_unlocked(file);
    setlinebuf(file);
    printf(" getchar_unlocked %d\n", getchar_unlocked());
    fflush(stdout);
    putchar_unlocked('p'), putchar_unlocked('\n');
}

static void wide_streams(void)
{
    wchar_t text[64], word[32];
    double d = 0;
    int n = 0, k;
    holding("");
    k = v_fwprintf(file, L"%d %ls %.1f", 7, L"wide", 1.5);
    printf("vfwprintf %d %s\n", k, written());
    holding("");
    k = v_fwprintf_l(file, french, L"%d %ls %.1f", 7, L"\u00e9t\u00e9", 1.5);
    printf("vfwprintf_l %d %s\n", k, written());
    holding("");
    k = fwprintf_l(file, french, L"%.3f %s", 1.5, "narrow");
    printf("fwprintf_l %d %s\n", k, written());
    k = swprintf_l(text, 64, french, L"%.1f %S %c", 2.5, L"S", 'c');
    printf("swprintf_l %d %s\n", k, narrow(text));
    k = v_swprintf_l(text, 64, french, L"%08.2f %x", 2.5, 255);
    printf("vswprintf_l %d %s\n", k, narrow(text));
    k = v_swprintf_l(text, 4, french, L"%d", 1234567);
    printf("vswprintf_l too long %d\n", k);
    k = v_fwscanf(holding("12 word 3.5"), L"%d %ls %lf", &n, word, &d);
    printf("vfwscanf %d %d %s %g\n", k, n, narrow(word), d);
    k = v_fwscanf_l(holding("12 3,5"), french, L"%d %lf", &n, &d);
    printf("vfwscanf_l %d %d %g\n", k, n, d);
    k = fwscanf_l(holding("8,5 x"), french, L"%lf %l[a-z]", &d, word);
    printf("fwscanf_l %d %g %s\n", k, d, narrow(word));
    k = v_swscanf(L"5 five", L"%d %l[a-z]", &n, word);
    printf("vswscanf %d %d %s\n", k, n, narrow(word));
    k = v_swscanf_l(L"6,5", french, L"%lf", &d);
    printf("vswscanf_l %d %g\n", k, d);
    k = swscanf_l(L"7,5 9", french, L"%lf %d", &d, &n);
    printf("swscanf_l %d %g %d\n", k, d, n);
    k = wscanf(L"%d", &n);
    printf("wscanf at the end %d", k);
    printf(" %d", wscanf_l(french, L"%d", &n));
    printf(" %d", v_wscanf(L"%d", &n));
    printf(" %d\n", v_wscanf_l(french, L"%d", &n));
    printf("getwchar %d %d\n", (int)getwchar(), (int)getwchar_l(utf8));
    holding("\xc3\xa9" "b\nnext");
    printf("getwc_l %x", (int)getwc_l(file, utf8));
    wint_t c = fgetwc_l(file, utf8);
    printf(" fgetwc_l %x", (int)c);
    printf(" ungetwc_l %x", (int)ungetwc_l(c, file, utf8));
    printf(" fgetws_l %s", narrow(fgetws_l(word, 32, file, utf8)));
    printf(" %s\n", narrow(fgetws_l(word, 3, file, utf8)));
    holding("");
    printf("fputwc_l %x", (int)fputwc_l(0xe9, file, utf8));
    printf(" putwc_l %x", (int)putwc_l('x', file, utf8));
    printf(" fputws_l %d", fputws_l(L" text \u20ac", file, utf8) >= 0);
    printf(" %s\n", written());
}

static void wide_output(void)
{
    int k = v_wprintf(L"vwprintf %d %ls", 5, L"w");
    wprintf(L" %d\n", k);
    k = v_wprintf_l(french, L"vwprintf_l %.1f", 5.5);
    wprintf(L" %d\n", k);
    k = wprintf_l(french, L"wprintf_l %.1f", 5.5);
    wprintf(L" %d\n", k);
    putwchar(L'p'), putwchar_l(L'\u00e9', utf8), putwchar(L'\n');
}

static void conversions(void)
{
    mbstate_t state;
    wchar_t wide[32];
    char text[64];
    const char *from = "a\xc3\xa9\xe2\x82\xac";
    const wchar_t *wfrom = L"a\u00e9\u20ac";
    memset(&state, 0, sizeof(state));
    printf("mbrlen %d %d %d", (int)mbrlen("\xc3\xa9", 2, &state), (int)mbrlen("\xc3", 1, &state), mbsinit(&state));
    memset(&state, 0, sizeof(state));
    printf(" mbrlen_l %d", (int)mbrlen_l("\xe2\x82\xac", 3, &state, utf8));
    printf(" C locale %d\n", (int)mbrlen_l("\xe2\x82\xac", 3, &state, NULL));
    printf("mbtowc %d", mbtowc(wide, "\xc3\xa9", 2));
    printf(" %x bad %d\n", (int)wide[0], mbtowc(wide, "\xff", 1));
    printf("wctomb %d", wctomb(text, 0xe9));
    printf(" %x %x\n", text[0] & 255, text[1] & 255);
    int n = (int)mbsrtowcs(wide, &from, 32, &state);
    printf("mbsrtowcs %d %s %d\n", n, narrow(wide), from == NULL);
    from = "a\xc3\xa9\xe2\x82\xac";
    n = (int)mbsrtowcs_l(wide, &from, 2, &state, utf8);
    wide[2] = 0;
    printf("mbsrtowcs_l %d %s rest %d\n", n, narrow(wide), from ? (int)strlen(from) : -1);
    from = "a\xc3\xa9\xe2\x82\xac";
    n = (int)mbsnrtowcs_l(wide, &from, 3, 32, &state, utf8);
    wide[n > 0 ? n : 0] = 0;
    printf("mbsnrtowcs_l %d %s rest %d\n", n, narrow(wide), from ? (int)strlen(from) : -1);
    n = (int)wcsrtombs(text, &wfrom, sizeof(text), &state);
    printf("wcsrtombs %d %d", n, wfrom == NULL);
    wfrom = L"a\u00e9\u20ac";
    n = (int)wcsrtombs_l(text, &wfrom, 4, &state, utf8);
    printf(" wcsrtombs_l %d rest %d", n, wfrom ? (int)wcslen(wfrom) : -1);
    wfrom = L"a\u00e9\u20ac";
    n = (int)wcsnrtombs_l(text, &wfrom, 2, sizeof(text), &state, utf8);
    printf(" wcsnrtombs_l %d rest %d\n", n, wfrom ? (int)wcslen(wfrom) : -1);
    printf("wcscspn %d wcsspn %d wcswidth %d %d\n", (int)wcscspn(L"hello world", L"ow"), (int)wcsspn(L"aabbc", L"ab"), wcswidth(L"abc", 3), wcswidth(L"a\001", 2));
    wchar_t *end;
    printf("wcstold_l %Lg", wcstold_l(L"1,5x", &end, french));
    printf(" %s", narrow(end));
    printf(" wcstoimax_l %lld", (long long)wcstoimax_l(L"-0x10z", &end, 0, french));
    printf(" %s wcstoumax_l %llu\n", narrow(end), (unsigned long long)wcstoumax_l(L"777", NULL, 8, french));
    char *cend;
    printf("strtoimax %lld", (long long)strtoimax("-99999999999999999999 x", &cend, 10));
    printf(" errno %d rest%s", errno, cend);
    printf(" strtoumax %llu strtouq %llu\n", (unsigned long long)strtoumax("0777", NULL, 0), (unsigned long long)strtouq("ffffffffffffffff", NULL, 16));
    n = (int)wcsxfrm_l(wide, L"abc", 32, NULL);
    printf("wcsxfrm_l %d %d\n", n > 0, wcscmp(wide, L"abc") >= 0);
}

static void classes(void)
{
    static const wint_t sample[] = {0, 9, ' ', '0', 'A', 'f', 'z', '~', 127, 0xa0, 0xc9, 0xe9, 0x3b1, 0x20ac, 0x4e2d, 0x3042, 0xff11, 0x1f600};
#define ROW(call) printf("%-16s", #call); for (int k = 0; k < 18; ++k) { wint_t c = sample[k]; printf("%d", !!(call)); } printf("\n");
    ROW(iswalnum(c)) ROW(iswcntrl(c)) ROW(iswgraph(c)) ROW(iswlower(c)) ROW(iswupper(c)) ROW(iswxdigit(c)) ROW(iswphonogram(c)) ROW(iswrune(c)) ROW(iswspecial(c))
    ROW(iswhexnumber_l(c, utf8)) ROW(iswrune_l(c, utf8)) ROW(iswspecial_l(c, utf8)) ROW(isrune(c)) ROW(isrune_l(c, utf8)) ROW(iswctype(c, wctype("alpha")))
    ROW(iswctype(c, wctype("nothing"))) ROW(__istype(c, _CTYPE_P)) ROW(__istype_l(c, _CTYPE_U, utf8)) ROW(__isctype(c, _CTYPE_D)) ROW(__maskrune_l(c, _CTYPE_A, utf8)) ROW(isascii(c))
    printf("towctrans %x %x %x\n", (int)towctrans('a', wctrans("toupper")), (int)towctrans(0xc9, wctrans("tolower")), (int)wctrans("nothing"));
    printf("nextwctype %x %x\n", (int)nextwctype('9', wctype("digit")), (int)nextwctype('Z', wctype("upper")));
    printf("digittoint %d %d %d toascii %d\n", digittoint('7'), digittoint('f'), digittoint('g'), toascii(0xe1));
    printf("runetype %x %x mb_cur_max %d %d\n", (unsigned)___runetype_l('a', utf8), (unsigned)___runetype_l(0xe9, utf8), (int)MB_CUR_MAX, (int)MB_CUR_MAX_L(NULL));
    printf("rune locale %.8s %d\n", _CurrentRuneLocale->__magic, _CurrentRuneLocale->__runetype['A'] != 0);
}

static void bytes(void)
{
    char text[128];
    printf("bcmp %d %d", bcmp("abc", "abc", 3), bcmp("abc", "abd", 3) != 0);
    strcpy(text, "xxxxxx");
    bzero(text + 1, 2);
    printf(" bzero %d%d%d%d\n", text[0], text[1], text[2], text[3]);
    printf("ffs %d %d %d ffsl %d fls %d flsl %d\n", ffs(0), ffs(8), ffs(0x80000000), ffsl(0x100), fls(0x100), flsl(-1));
    memset(text, 0, sizeof(text));
    memset_pattern4(text, "abcd", 10);
    printf("memset_pattern4 %s", text);
    memset(text, 0, sizeof(text));
    memset_pattern8(text, "12345678", 19);
    printf(" memset_pattern8 %s\n", text);
    int n = strvis(text, "a\tb\n\\\001\xe9 z", VIS_CSTYLE | VIS_WHITE);
    printf("strvis %d %s", n, text);
    char back[64];
    n = strunvis(back, text);
    printf(" strunvis %d %x", n, back[7] & 255);
    n = strunvisx(back, "a%20b%41", VIS_HTTPSTYLE);
    printf(" strunvisx %d %s", n, back);
    int state = 0, results[4];
    char c = 0;
    results[0] = unvis(&c, '\\', &state, 0), results[1] = unvis(&c, 'n', &state, 0);
    printf(" unvis %d %d %x end %d\n", results[0], results[1], c, unvis(&c, 0, &state, UNVIS_END));
    char modes[16];
    strmode(0100755, modes);
    printf("strmode %s", modes);
    strmode(0041777, modes);
    printf(" %s", modes);
    strmode(0106711, modes);
    printf(" %s\n", modes);
    printf("a64l %ld", a64l("zz1"));
    printf(" l64a %s\n", l64a(1234567));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setlocale(LC_ALL, "en_US.UTF-8");
    french = newlocale(LC_ALL_MASK, "fr_FR.UTF-8", NULL);
    utf8 = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
    narrow_streams();
    wide_streams();
    conversions();
    classes();
    bytes();
    wide_output();
    return 0;
}
