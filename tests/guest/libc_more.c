// sdk: 10.6
#include <sys/types.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <langinfo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

extern unsigned long runetype3(int) __asm("____runetype");
extern int tolower3(int) __asm("____tolower");
extern int toupper3(int) __asm("____toupper");
extern char *crypt(const char *, const char *);
extern int dlopen_preflight(const char *);
extern int radixsort(const unsigned char **, int, const unsigned char *, unsigned);
extern int sradixsort(const unsigned char **, int, const unsigned char *, unsigned);

static char directory[1024];

static const char *in_dir(const char *name)
{
    static char path[1200];
    snprintf(path, sizeof(path), "%s/%s", directory, name);
    return path;
}

static int ascending(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static int with_thunk(void *thunk, const void *a, const void *b) { return *(int *)thunk * (*(const int *)a - *(const int *)b); }

static void show(const char *label, const int *v, int n)
{
    printf("%s:", label);
    for (int k = 0; k < n; ++k) printf(" %d", v[k]);
    printf("\n");
}

struct memory {
    char data[64];
    int length, position;
};

static int memory_read(void *cookie, char *buffer, int n)
{
    struct memory *m = cookie;
    int left = m->length - m->position;
    if (n > left) n = left;
    memcpy(buffer, m->data + m->position, n);
    m->position += n;
    return n;
}

static int memory_write(void *cookie, const char *buffer, int n)
{
    struct memory *m = cookie;
    memcpy(m->data + m->position, buffer, n);
    m->position += n;
    if (m->position > m->length) m->length = m->position;
    return n;
}

static fpos_t memory_seek(void *cookie, fpos_t offset, int whence)
{
    struct memory *m = cookie;
    m->position = (int)(whence == SEEK_SET ? offset : whence == SEEK_END ? m->length + offset : m->position + offset);
    return m->position;
}

static int closed;
static int memory_close(void *cookie) { closed = ((struct memory *)cookie)->length; return 0; }

int main(int argc, char **argv)
{
    setenv("TZ", "UTC", 1);
    tzset();
    snprintf(directory, sizeof(directory), "%s/libc_more.%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", getpid());
    mkdir(directory, 0755);

    char *args[] = {"prog", "-a", "-b", "value", "-cvalue2", "rest", NULL};
    int opt;
    optind = 1;
    printf("getopt:");
    while ((opt = getopt(6, args, "ab:c:")) != -1) printf(" %c=%s", opt, optarg ? optarg : "-");
    printf(" optind %d next %s\n", optind, args[optind]);
    char options[] = "ro,size=100,unknown";
    char *cursor = options, *value = NULL;
    char *tokens[] = {"ro", "size", NULL};
    printf("getsubopt:");
    while (*cursor) {
        int index = getsubopt(&cursor, tokens, &value);
        printf(" %d/%s", index, value ? value : "-");
    }
    printf("\n");

    setprogname("/some/where/libc_more_test");
    printf("getprogname: %s\n", getprogname());
    atexit_b(^{ printf("atexit_b ran\n"); });

    printf("runetype alpha %d digit %d\n", (runetype3('A') & _CTYPE_A) != 0, (runetype3('7') & _CTYPE_D) != 0);
    printf("tolower3 %c toupper3 %c\n", tolower3('Q'), toupper3('q'));
    printf("crypt: %s\n", crypt("password", "ab"));
    printf("getusershell: %d\n", getusershell() != NULL);
    endusershell();
    printf("l64a: %s\n", l64a(123456));

    time_t when = 1251462896;
    struct tm tm;
    gmtime_r(&when, &tm);
    char text[64];
    printf("asctime_r: %s", asctime_r(&tm, text));
    printf("ctime_r: %s", ctime_r(&when, text));
    tm.tm_mday += 40;
    printf("timelocal: %ld mon %d mday %d\n", (long)timelocal(&tm), tm.tm_mon, tm.tm_mday);
    struct tm parsed;
    memset(&parsed, 0, sizeof(parsed));
    char *end = strptime("2009-08-28 12:34:56 tail", "%Y-%m-%d %H:%M:%S", &parsed);
    printf("strptime: %d-%d-%d %d:%d:%d rest [%s]\n", parsed.tm_year + 1900, parsed.tm_mon + 1, parsed.tm_mday,
           parsed.tm_hour, parsed.tm_min, parsed.tm_sec, end);
    wchar_t wide[64];
    wcsftime(wide, 64, L"%Y/%m/%d", &parsed);
    printf("wcsftime: %ls\n", wide);
    FILE *templates = fopen(in_dir("datemsk"), "w");
    fprintf(templates, "%%Y-%%m-%%d\n");
    fclose(templates);
    setenv("DATEMSK", in_dir("datemsk"), 1);
    struct tm *got = getdate("2010-01-02");
    printf("getdate: %d %d-%d-%d\n", got != NULL, got ? got->tm_year + 1900 : 0, got ? got->tm_mon + 1 : 0,
           got ? got->tm_mday : 0);

    printf("imaxabs: %lld\n", (long long)imaxabs(-123456789012LL));
    lldiv_t d = lldiv(-100000000007LL, 10);
    printf("lldiv: %lld %lld\n", d.quot, d.rem);
    imaxdiv_t q = imaxdiv(1000000000123LL, 1000);
    printf("imaxdiv: %lld %lld\n", (long long)q.quot, (long long)q.rem);
    char target[32] = {0};
    char *after = memccpy(target, "copy;stop", ';', 9);
    printf("memccpy: %s offset %d\n", target, (int)(after - target));

    static char state[64];
    char *previous = initstate(7, state, sizeof(state));
    long r1 = random(), r2 = random();
    char *mine = setstate(previous);
    setstate(mine);
    srandom(7);
    printf("initstate: %d %d same %d\n", previous != NULL, mine == state, r1 != r2);
    unsigned short seed[3] = {1, 2, 3};
    seed48(seed);
    unsigned short *before = seed48(seed);
    printf("seed48: %d %d %d\n", before[0], before[1], before[2]);

    wchar_t buffer[32] = L"alpha";
    wcsncat(buffer, L"betagamma", 4);
    printf("wcsncat: %ls\n", buffer);
    printf("wcspbrk: %ls\n", wcspbrk(L"hello world", L"ow"));
    wchar_t sentence[] = L"one two  three";
    wchar_t *last = NULL;
    printf("wcstok:");
    for (wchar_t *token = wcstok(sentence, L" ", &last); token; token = wcstok(NULL, L" ", &last)) printf(" %ls", token);
    printf("\n");
    wchar_t *rest = NULL;
    printf("wcstoll: %lld rest %ls\n", wcstoll(L"-9000000000x", &rest, 10), rest);
    printf("wcstoull: %llu\n", wcstoull(L"18000000000000000000", NULL, 10));
    errno = 0;
    printf("wcstoul: %lu %lu", wcstoul(L"-1", NULL, 10), wcstoul(L"4294967295", NULL, 10));
    printf(" overflow %lu %d\n", wcstoul(L"4294967296", NULL, 10), errno == ERANGE);
    printf("wcstoimax: %lld wcstoumax %llu\n", (long long)wcstoimax(L"-77", NULL, 0), (unsigned long long)wcstoumax(L"0x10", NULL, 0));
    const char *source = "héllo";
    mbstate_t mbs;
    memset(&mbs, 0, sizeof(mbs));
    wchar_t converted[16];
    size_t n = mbsnrtowcs(converted, &source, 3, 16, &mbs);
    printf("mbsnrtowcs: %d next %c\n", (int)n, source ? *source : '?');
    const wchar_t *wsource = L"wide!";
    char narrow[16] = {0};
    memset(&mbs, 0, sizeof(mbs));
    n = wcsnrtombs(narrow, &wsource, 4, sizeof(narrow), &mbs);
    printf("wcsnrtombs: %d %s next %lc\n", (int)n, narrow, wsource ? *wsource : L'?');

    FILE *db = fopen(in_dir("caps"), "w");
    fprintf(db, "test|a test entry:num#42:str=hello\\tworld:flag:\nother|second:x#1:\n");
    fclose(db);
    char *dbs[] = {(char *)in_dir("caps"), NULL};
    char *record = NULL;
    printf("cgetent: %d\n", cgetent(&record, dbs, "test"));
    long number = 0;
    printf("cgetnum: %d %ld\n", cgetnum(record, "num", &number), number);
    char *string = NULL;
    printf("cgetstr: %d %s\n", cgetstr(record, "str", &string), string);
    free(string);
    printf("cgetustr: %d\n", cgetustr(record, "str", &string));
    free(string);
    printf("cgetcap flag: %d missing %d\n", cgetcap(record, "flag", ':') != NULL, cgetcap(record, "nope", ':') == NULL);
    free(record);
    char *walk = NULL;
    int names = 0;
    for (int r = cgetfirst(&walk, dbs); r > 0; r = cgetnext(&walk, dbs)) {
        ++names;
        free(walk);
    }
    printf("cgetfirst/next: %d\n", names);
    cgetclose();

    int mib[8];
    size_t mib_length = 8;
    printf("sysctlnametomib: %d length %d\n", sysctlnametomib("kern.ostype", mib, &mib_length), (int)mib_length);
    printf("dlopen_preflight: %d %d\n", dlopen_preflight("/usr/lib/libSystem.B.dylib"), dlopen_preflight("/nonexistent/lib.dylib"));
    fflush(stdout);
    printf("syscall: %d %d\n", (int)syscall(SYS_getpid) == getpid(), (int)syscall(SYS_write, 1, "syscall write\n", 14));

    int values[] = {5, 3, 9, 1, 7, 3};
    qsort_b(values, 6, sizeof(int), ^(const void *a, const void *b) { return *(const int *)b - *(const int *)a; });
    show("qsort_b", values, 6);
    mergesort_b(values, 6, sizeof(int), ^(const void *a, const void *b) { return *(const int *)a - *(const int *)b; });
    show("mergesort_b", values, 6);
    int more[] = {4, 8, 2, 6};
    heapsort_b(more, 4, sizeof(int), ^(const void *a, const void *b) { return *(const int *)b - *(const int *)a; });
    show("heapsort_b", more, 4);
    psort(more, 4, sizeof(int), ascending);
    show("psort", more, 4);
    int direction = -1;
    psort_r(more, 4, sizeof(int), &direction, with_thunk);
    show("psort_r", more, 4);
    psort_b(more, 4, sizeof(int), ^(const void *a, const void *b) { return *(const int *)a - *(const int *)b; });
    show("psort_b", more, 4);
    int key = 7;
    int *found = bsearch_b(&key, values, 6, sizeof(int), ^(const void *a, const void *b) { return *(const int *)a - *(const int *)b; });
    printf("bsearch_b: %d\n", found ? (int)(found - values) : -1);
    const unsigned char *words[] = {(const unsigned char *)"pear", (const unsigned char *)"apple",
                                    (const unsigned char *)"fig", (const unsigned char *)"banana"};
    radixsort(words, 4, NULL, 0);
    printf("radixsort: %s %s %s %s\n", words[0], words[1], words[2], words[3]);
    unsigned char reverse[256];
    for (int k = 0; k < 256; ++k) reverse[k] = (unsigned char)(255 - k);
    sradixsort(words, 4, reverse, 0);
    printf("sradixsort: %s %s %s %s\n", words[0], words[1], words[2], words[3]);

    FILE *f = fopen(in_dir("lines"), "w+");
    fputs("first line\nsecond\n", f);
    putw(0x12345678, f);
    rewind(f);
    size_t length = 0;
    char *line = fgetln(f, &length);
    printf("fgetln: %.*s length %d\n", (int)length - 1, line, (int)length);
    line = fgetln(f, &length);
    printf("fgetln: %.*s length %d\n", (int)length - 1, line, (int)length);
    printf("getw: %x\n", getw(f));
    flockfile(f);
    printf("ftrylockfile: %d\n", ftrylockfile(f));
    funlockfile(f);
    funlockfile(f);
    printf("fpurge: %d\n", fpurge(f));
    fclose(f);
    char custom[256];
    f = fopen(in_dir("buffered"), "w");
    setbuffer(f, custom, sizeof(custom));
    fputs("buffered text", f);
    printf("setbuffer holds: %d\n", memcmp(custom, "buffered text", 13) == 0);
    fclose(f);

    struct memory m;
    memset(&m, 0, sizeof(m));
    f = funopen(&m, memory_read, memory_write, memory_seek, memory_close);
    fprintf(f, "cookie %d", 99);
    fflush(f);
    fseek(f, 0, SEEK_SET);
    char back[32] = {0};
    fgets(back, sizeof(back), f);
    printf("funopen: [%s] stored %d\n", back, m.length);
    fclose(f);
    printf("closed with length %d\n", closed);

    f = fopen(in_dir("wide"), "w+");
    printf("fwide: %d\n", fwide(f, 1) > 0);
    printf("fwprintf: %d\n", fwprintf(f, L"%ls=%d %s\n", L"key", 42, "narrow"));
    fputwc(L'Z', f);
    putwc(L'\n', f);
    rewind(f);
    wchar_t wline[64];
    printf("fgetws: %ls", fgetws(wline, 64, f));
    wint_t ch = fgetwc(f);
    printf("fgetwc: %lc ungetwc %lc getwc %lc\n", (wchar_t)ch, (wchar_t)ungetwc(ch, f), (wchar_t)getwc(f));
    rewind(f);
    wchar_t word[16];
    int number2 = 0;
    printf("fwscanf: %d", fwscanf(f, L"key=%d", &number2));
    printf(" %d\n", number2);
    (void)word;
    fclose(f);

    char *temp = tempnam(directory, "abc");
    printf("tempnam: %d %d\n", temp && !strncmp(temp, directory, strlen(directory)), temp && strstr(temp, "/abc") != NULL);
    free(temp);
    char pattern[1200];
    snprintf(pattern, sizeof(pattern), "%s/tmp.XXXXXX", directory);
    printf("mktemp: %d\n", mktemp(pattern) == pattern && !strstr(pattern, "XXXXXX"));
    printf("ctermid: %s\n", ctermid(NULL));
    int fd = open(in_dir("lines"), O_RDONLY);
    printf("ttyname: %d %d\n", ttyname(fd) == NULL, errno == ENOTTY);
    printf("ptsname: %d\n", ptsname(fd) == NULL);
    printf("nl_langinfo: %s, %s, same pointer %d\n", nl_langinfo(CODESET), nl_langinfo(D_T_FMT),
           nl_langinfo(CODESET) == nl_langinfo(CODESET));
    close(fd);

    unlink(in_dir("datemsk"));
    unlink(in_dir("caps"));
    unlink(in_dir("lines"));
    unlink(in_dir("buffered"));
    unlink(in_dir("wide"));
    rmdir(directory);
    return 0;
}
