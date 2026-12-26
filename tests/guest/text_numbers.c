// sdk: 10.6
// Numbers in text: decimal records, format records, 80-bit numbers, C and Pascal strings.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wformat"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static void hex(const void *p, int n)
{
    for (int k = 0; k < n; ++k)
        printf("%02x", ((const unsigned char *)p)[k]);
}

static ConstStr255Param P(const char *s)
{
    static Str255 ring[64];
    static int next;
    unsigned char *p = ring[next++ % 64];
    p[0] = strlen(s);
    memcpy(p + 1, s, p[0]);
    return p;
}

static void put(const char *name, ConstStr255Param s) { printf("%s%d:%.*s", name, s[0], s[0], (const char *)s + 1); }

static void show_decimal(const decimal *d) { printf(" %d %d %d:%.*s", d->sgn, d->exp, d->sig.length, d->sig.length, d->sig.text); }

int main(void)
{
    static const double numbers[] = {0, 1, -1.5, 123.456, 1e20, -2.5e-7, 0.5, 99999.5, 1e300, 3.0e-310};
    for (unsigned k = 0; k < 10; ++k) {
        printf("number %g:", numbers[k]);
        for (int style = 0; style < 2; ++style) {
            decform form = {style ? FIXEDDECIMAL : FLOATDECIMAL, 0, 3};
            decimal d;
            char text[256];
            memset(&d, 0, sizeof(d));
            num2dec(&form, numbers[k], &d);
            show_decimal(&d);
            dec2str(&form, &d, text);
            printf(" '%s' %g", text, dec2num(&d));
            printf(" f %g s %d l %ld |", dec2f(&d), dec2s(&d), dec2l(&d));
        }
        printf("\n");
    }
    static const char *const texts[] = {"12.5", "  -3e4x", "abc", "+7", ".25", "1e", "INF", "NAN(17)", "", "123456789012345678901234567890"};
    for (unsigned k = 0; k < 10; ++k) {
        short at = 0, valid = -1;
        decimal d;
        memset(&d, 0, sizeof(d));
        str2dec(texts[k], &at, &d, &valid);
        printf("str2dec '%s' at %d valid %d", texts[k], at, valid);
        show_decimal(&d);
        printf("\n");
    }

    Float80 x80;
    static const double doubles[] = {0, 1, -2.5, 1e10, 1e-300, 3.14159265358979};
    for (unsigned k = 0; k < 6; ++k) {
        double back;
        memset(&x80, 0xAA, sizeof(x80));
        dtox80(&doubles[k], &x80);
        printf("x80 %g ", doubles[k]);
        hex(&x80, 10);
        back = x80tod(&x80);
        printf(" back %g same %d\n", back, back == doubles[k]);
    }

    NumFormatStringRec format;
    NumberParts *parts = NULL;
    Handle itl4 = GetIntlResource(4);
    if (itl4) {
        HLock(itl4);
        parts = (NumberParts *)(*itl4 + (*(Itl4Handle)itl4)->defPartsOffset);
        printf("parts version %d\n", parts->version);
    }
    ConstStr255Param formats[] = {P("###,###.00"), P("0.000;(0.000);'zero'"), P("#.##e+##"), P("$#,##0"), P("##%"), P("abc")};
    static const double given[] = {0, 1234.567, -0.75, 1000000};
    for (unsigned k = 0; k < 6 && parts; ++k) {
        memset(&format, 0, sizeof(format));
        int status = StringToFormatRec(formats[k], parts, &format);
        put("format ", formats[k]);
        printf(" status %d length %d version %d", status, format.fLength, format.fVersion);
        Str255 canonical = {1, '-'};
        TripleInt positions = {{-7, -7}, {-7, -7}, {-7, -7}};
        if (!(status & 0xFF)) {
            int err = FormatRecToString(&format, parts, canonical, positions);
            printf(" back %d", err);
            put(" ", canonical);
            for (unsigned n = 0; n < 4; ++n) {
                Str255 out = {1, '-'};
                dtox80(&given[n], &x80);
                err = ExtendedToString((extended80 *)&x80, &format, parts, out);
                printf(" %d", err);
                put("=", out);
                memset(&x80, 0, sizeof(x80));
                err = StringToExtended(out, &format, parts, (extended80 *)&x80);
                printf(">%d,%g", err, x80tod(&x80));
            }
        }
        printf("\n");
    }

    Str255 text;
    static const long longs[] = {0, 1, -1, 2147483647, (long)0x80000000, 1000};
    for (unsigned k = 0; k < 6; ++k) {
        char c[64];
        NumToString(longs[k], text);
        put("NumToString ", text);
        numtostring(longs[k], c);
        printf(" %s\n", c);
    }
    char buffer[300] = "hello";
    StringPtr p = c2pstr(buffer);
    printf("c2pstr %d %d:%.5s", (char *)p == buffer, buffer[0], buffer + 1);
    char *back = p2cstr((StringPtr)buffer);
    printf(" p2cstr %d %s\n", back == buffer, buffer);
    memset(buffer, 'a', 299);
    c2pstr(buffer);
    printf("c2pstr long %d %c%c\n", (unsigned char)buffer[0], buffer[1], buffer[255]);
    buffer[0] = 0;
    printf("c2pstr empty %d", c2pstr(buffer)[0]);
    printf(" p2cstr empty '%s'\n", p2cstr((StringPtr)buffer));

    ConstStr255Param first[] = {P("abcabc"), P(""), P("Zebra"), P("aab")};
    for (unsigned k = 0; k < 4; ++k) {
        put("PL ", first[k]);
        printf(" pos %d %d spn %d %d", PLpos(first[k], P("ca")), PLpos(first[k], P("")), PLstrspn(first[k], P("ab")), PLstrspn(first[k], P("")));
        printf(" ncmp %d %d %d\n", PLstrncmp(first[k], P("abcxyz"), 3), PLstrncmp(first[k], P("abcxyz"), 5), PLstrncmp(first[k], P("abc"), 0));
    }
    return 0;
}
