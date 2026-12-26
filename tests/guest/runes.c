// sdk: 10.6
#include <errno.h>
#include <locale.h>
#include <rune.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <util.h>
#include <wchar.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void parse(const char *text, const char *delimiters, int flags)
{
    FILE *f = tmpfile();
    fputs(text, f);
    rewind(f);
    size_t length = 99, line = 0;
    printf("parse %d", flags);
    for (char *s; (s = fparseln(f, &length, &line, delimiters, flags)); free(s)) printf(" %d:%d[%s]", (int)line, (int)length, s);
    printf(" end line %d length %d\n", (int)line, (int)length);
    fclose(f);
}

static void walk(const char *what)
{
    const char *text = "a\xc3\xa9z\xe2\x82\xac" "a\xc3\xa9";
    char *at;
    printf("%s:", what);
    at = mbrune(text, 0xe9);
    printf(" first %d", at ? (int)(at - text) : -1);
    at = mbrrune(text, 0xe9);
    printf(" last %d", at ? (int)(at - text) : -1);
    at = mbrune(text, 0x20ac);
    printf(" euro %d", at ? (int)(at - text) : -1);
    at = mbrune(text, 'q');
    printf(" none %d", at ? (int)(at - text) : -1);
    at = mbrrune(text, 'q');
    printf(" %d", at ? (int)(at - text) : -1);
    at = mbmb("ab abc abd", "abd");
    printf(" plain text %d", at != 0);
    at = mbmb(text, (char *)"\xe2\x82\xac" "a");
    printf(" text %d", at ? (int)(at - text) : -1);
    at = mbmb(text, (char *)"nothing");
    printf(" %d", at ? (int)(at - text) : -1);
    at = mbmb(text, (char *)"");
    printf(" empty %d\n", at ? (int)(at - text) : -1);
    FILE *f = tmpfile();
    int put = fputrune('a', f);
    int more = fputrune(0xe9, f);
    printf("  put %d %d", put, more);
    put = MB_CUR_MAX > 1 ? fputrune(0x20ac, f) : 0;
    printf(" %d size %d", put, (int)ftell(f));
    rewind(f);
    printf(" get");
    for (long r; (r = fgetrune(f)) != EOF;) printf(" %lx", r);
    rewind(f);
    fgetrune(f);
    int back = fungetrune('b', f);
    long again = fgetrune(f), next = fgetrune(f);
    printf(" back %d %lx %lx\n", back, again, next);
    fclose(f);
}

int main(void)
{
    walk("plain");
    printf("%s\n", setlocale(LC_CTYPE, "en_US.UTF-8"));
    walk("utf8");
    printf("invalid %x", _INVALID_RUNE);
    setinvalidrune('?');
    printf(" %x functions %d %d\n", _INVALID_RUNE, __sgetrune != 0, __sputrune != 0);
    setlocale(LC_CTYPE, "C");

    const char *text = "first line\n# a comment\nsecond \\\n  goes on # and ends\n\nescaped \\# and \\\\ and \\n\nlast without an end";
    parse(text, 0, 0);
    parse(text, 0, FPARSELN_UNESCALL);
    parse(text, 0, FPARSELN_UNESCESC);
    parse(text, 0, FPARSELN_UNESCREST);
    parse(text, "!+;", 0);
    parse("a!+\nb+\nc;d\n!;e\n", "!+;", FPARSELN_UNESCALL);
    parse("a\\\n", 0, 0);
    parse("no # comments\nor \\\ncontinued\n", "\0\0\0", 0);
    parse("", 0, 0);
    FILE *f = tmpfile();
    fputs("x\n", f);
    rewind(f);
    char *s = fparseln(f, 0, 0, 0, 0);
    printf("no counts %s\n", s);
    return 0;
}
