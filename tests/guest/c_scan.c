#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* what each scan stores: i int, h short, b char, q long long, f float, d double, L long double, s text, w wide text, c three characters, n nothing stored */
static const struct { const char *input, *format, *kinds; } cases[] = {
    {"12 -7 +5", "%d %d %d", "iii"}, {"12abc", "%d%s", "is"}, {"abc", "%d", "i"}, {"", "%d", "i"}, {"   ", "%d", "i"}, {"-", "%d", "i"}, {"-x", "%d%c", "ic"},
    {"99999999999", "%d", "i"}, {"-99999999999", "%d", "i"}, {"99999999999", "%lld", "q"}, {"4294967295", "%u", "i"}, {"-1", "%u", "i"}, {"99999999999", "%lu", "i"},
    {"300 70000", "%hhd %hd", "bh"}, {"12345678", "%3d%2d%d", "iii"}, {"0x1F 0X1f 1f", "%x %x %x", "iii"}, {"0x1F 017 19", "%i %i %i", "iii"}, {"08", "%i%n", "ii"},
    {"0xg", "%x%s", "is"}, {"0xg", "%i%s", "is"}, {"0x", "%i%n", "ii"}, {"0x12", "%2x%s", "is"}, {"0x12", "%1x%s", "is"}, {"-0x12", "%i", "i"}, {"777 8", "%o %o", "ii"},
    {"0x1234 bffff", "%p %p", "ii"}, {"1,2,3", "%d,%d,%d", "iii"}, {"1, 2 ,3", "%d,%d,%d", "iii"}, {"1 , 2", "%d , %d", "ii"}, {"a:1", "a:%d", "i"}, {"b:1", "a:%d", "i"},
    {"50%", "%d%%%n", "ii"}, {"50 %", "%d%%%n", "ii"}, {"50 x", "%d%%%n", "ii"}, {"%7", "%%%d", "i"}, {"  %7", "%%%d", "i"},
    {"1.5 2.5e3 -3", "%f %f %f", "fff"}, {".5 5. .", "%f %f %f", "fff"}, {"1e5 1e 7", "%f %f %f", "fff"}, {"1e+ 7", "%f%s", "fs"}, {"1e-3x", "%lf%c", "dc"}, {"1.2.3", "%f%f", "ff"},
    {"inf -infinity nan", "%f %f %f", "fff"}, {"infx nanx", "%f%s %f%s", "fsfs"}, {"in", "%f%s", "fs"}, {"nan(12)x", "%f%s", "fs"}, {"0x1.8p3 0x10", "%lf %lf", "dd"},
    {"1234.5678", "%4f%f", "ff"}, {"1.5e10", "%4f%s", "fs"}, {"1.25", "%Lf", "L"}, {"3f 4d", "%f%c %f%c", "fcfc"}, {"1-2", "%f%f", "ff"}, {"--1", "%f", "f"}, {"+.e1", "%f%s", "fs"},
    {"1.7976931348623157e309 1e-400", "%lf %lf", "dd"}, {"123456789012345678901234567890", "%lf", "d"}, {"0.1", "%lg", "d"}, {"1f", "%a", "f"},
    {"hello world", "%s %s", "ss"}, {"hello", "%3s%s", "ss"}, {"", "%s", "s"}, {"  ", "%s", "s"}, {"a b", "%c%c%c", "ccc"}, {"abcdef", "%2c%2c", "cc"}, {"a", "%3c", "c"}, {"", "%c", "c"},
    {"key = value", "%[a-z] = %[a-z]", "ss"}, {"key=", "%[a-z]=%[a-z]", "ss"}, {"KEY", "%[a-z]", "s"}, {"123abc", "%[0-9]%[^\n]", "ss"}, {"]x]", "%[]x]", "s"}, {"a]b", "%[^]]%c", "sc"},
    {"a-b", "%[a-]%s", "ss"}, {"abcXYZ", "%2[a-z]%[a-zA-Z]", "ss"}, {"\"quoted text\" 5", "\"%[^\"]\" %d", "si"}, {" lead", "%[ ]%s", "ss"}, {"z", "%[^a-y]", "s"}, {"zyx", "%[z-x]", "s"},
    {"1 2 3", "%*d %d %*d", "i"}, {"one 2", "%*s %d", "i"}, {"one", "%*s", ""}, {"", "%*s", ""}, {"abc", "%*d", ""}, {"5", "%d %d", "ii"}, {"5 x", "%d %d", "ii"}, {"5", "%dx", "i"}, {"5", "x%d", "i"}, {"", "x", ""}, {"", " ", ""},
    {"12 34", "%d%n %d%n", "iiii"}, {"abc", "%n", "i"}, {"abc", "ab%n", "i"}, {"abc def", "%*s%n", "i"}, {"  7", " %n%d", "ii"}, {"12", "%hn%d", "hi"},
    {"wide word", "%ls %S", "ww"}, {"\xc3\xa9t\xc3\xa9 x", "%ls", "w"}, {"wide", "%l[a-z]", "w"}, {"xyz", "%2lc", "w"}, {"xyz", "%C", "w"}, {"wide", "%2ls%s", "ws"},
    {"5 6 7", "%D %U %O", "iii"}, {"5 6", "%zd %td", "ii"}, {"5", "%jd", "q"}, {"5", "%qd", "q"}, {"7", "%Ld", "q"}, {"1 2", "%2$d %1$d", "ii"},
    {"2008-09-15T10:20:30Z", "%4d-%2d-%2dT%2d", "iiii"}, {"#ff8000", "#%2x%2x%2x", "iii"}, {"v 1.0/2.0", "v %f/%f", "ff"}, {"f 1/2/3 4//5", "f %d/%d/%d %d", "iiii"},
    {"tab\tnext\r\n", "%s%s", "ss"}, {"line\nnext", "%[^\n]\n%s", "ss"}, {"a\0b", "%s", "s"}, {"10 20", "%d\n%d", "ii"}, {"10;", "%d;%n", "ii"}, {"5 6", "%5d", "i"}, {"-12", "%2d%d", "ii"}, {"+12", "%1d%s", "is"}, {"(1, 2)", "(%d, %d)", "ii"},
};

static void show(int result, const char *kinds, unsigned char (*got)[128])
{
    printf("%d", result);
    for (int k = 0; kinds[k]; ++k) {
        unsigned char *p = got[k], untouched[16];
        long double extended = 0;
        memset(untouched, 0xaa, 16);
        if (!memcmp(p, untouched, kinds[k] == 'b' || kinds[k] == 'c' || kinds[k] == 's' ? 1 : kinds[k] == 'h' ? 2 : 4)) { printf(" -"); continue; }
        switch (kinds[k]) {
        case 'i': printf(" %d", *(int *)p); break;
        case 'h': printf(" %d%s", *(short *)p, p[2] == 0xaa ? "" : "!"); break;
        case 'b': printf(" %d%s", *(signed char *)p, p[1] == 0xaa ? "" : "!"); break;
        case 'q': printf(" %lld", *(long long *)p); break;
        case 'f': printf(" %g%s", *(float *)p, p[4] == 0xaa ? "" : "!"); break;
        case 'd': printf(" %.17g", *(double *)p); break;
        case 'L': memcpy(&extended, p, 10); printf(" %Lg", extended); break;
        case 's': printf(" '%s'", p); break;
        case 'c': printf(" "); for (int j = 0; j < 3; ++j) printf(p[j] == 0xaa ? "." : "%c", p[j]); break;
        case 'w': printf(" "); for (int j = 0; j < 8; ++j) { unsigned w = ((unsigned *)p)[j]; if (w == 0xaaaaaaaa) { printf("."); break; } if (!w) { printf("|"); break; } printf(w < 127 ? "%c" : "{%x}", w); } break;
        }
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int pass = 0; pass < 3; ++pass) {
        if (pass == 1) setlocale(LC_ALL, "en_US.UTF-8");
        printf(pass == 0 ? "sscanf\n" : pass == 1 ? "\nfscanf in a utf-8 locale\n" : "\nswscanf\n");
        for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k) {
            unsigned char got[4][128];
            char rest[32] = "";
            memset(got, 0xaa, sizeof(got));
            errno = 0;
            int result;
            if (pass == 0) result = sscanf(cases[k].input, cases[k].format, got[0], got[1], got[2], got[3]);
            else if (pass == 1) {
                FILE *f = tmpfile();
                fputs(cases[k].input, f);
                rewind(f);
                result = fscanf(f, cases[k].format, got[0], got[1], got[2], got[3]);
                int n = (int)fread(rest, 1, sizeof(rest) - 1, f);
                rest[n] = 0;
                fclose(f);
            } else {
                wchar_t input[64], format[64];
                mbstowcs(input, cases[k].input, 64), mbstowcs(format, cases[k].format, 64);
                result = swscanf(input, format, got[0], got[1], got[2], got[3]);
            }
            for (const char *p = cases[k].input; *p; ++p) printf(*p == '\n' ? "\\n" : *p == '\t' ? "\\t" : *p == '\r' ? "\\r" : "%c", *p);
            printf(" | ");
            for (const char *p = cases[k].format; *p; ++p) printf(*p == '\n' ? "\\n" : "%c", *p);
            printf(" | ");
            show(result, cases[k].kinds, got);
            if (errno) printf(" errno %d", errno);
            if (pass == 1) {
                printf(" left '");
                for (const char *p = rest; *p; ++p) printf(*p == '\n' ? "\\n" : *p == '\t' ? "\\t" : *p == '\r' ? "\\r" : "%c", *p);
                printf("'");
            }
            printf("\n");
        }
    }
    double d = 0;
    if (setlocale(LC_ALL, "fr_FR.UTF-8")) {
        printf("\nfrench: narrow %d", sscanf("1,5", "%lf", &d));
        printf(" %g", d);
        printf(" %d", sscanf("1.5", "%lf", &d));
        printf(" %g wide %d", d, swscanf(L"1,5", L"%lf", &d));
        printf(" %g", d);
        printf(" %d", swscanf(L"1.5", L"%lf", &d));
        printf(" %g\n", d);
    }
    return 0;
}
