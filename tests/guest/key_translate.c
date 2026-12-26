// sdk: 10.6
// KeyTranslate with the current keyboard's 'KCHR' data (the Script Manager's smKCHRCache) and
// with a table of the program's own: characters, dead keys, their completions and the state
// between calls, as Mac OS X 10.7 answers.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static const void *T;
static UInt32 S;

static void t(const char *n, int code)
{
    UInt32 b = S;
    UInt32 r = KeyTranslate(T, code, &S);
    printf("%s code %x state %x -> %x state %x\n", n, code, (unsigned)b, (unsigned)r, (unsigned)S);
}

static void t2(const char *n, int code)
{
    UInt32 r = KeyTranslate(T, code, &S);
    printf("%s code %x -> %x dead %d\n", n, code, (unsigned)r, S != 0);
}

int main(void)
{
    setbuf(stdout, 0);
    KeyboardLayoutRef u = 0;
    KLGetKeyboardLayoutWithIdentifier(0, &u);
    KLSetCurrentKeyboardLayout(u);
    KLGetKeyboardLayoutProperty(u, kKLKCHRData, &T);
    if (T) {
        S = 0;
        t("dead", 14 | optionKey);
        t("dead up", 14 | optionKey | 128);
        t("e up", 14 | 128);
        t("shift down", 56 | shiftKey);
        t("e", 14);
        t2("dead `", 50 | optionKey);
        t2("dead i", 34 | optionKey);
        {
            UInt32 r = KeyTranslate(T, 49, &S);
            printf("space -> %x state %x\n", (unsigned)r, (unsigned)S);
        }
        S = 0;
        t("fresh dead up", 14 | optionKey | 128);
        t("dead", 14 | optionKey);
        t("A", 0 | shiftKey);
        t("dead", 14 | optionKey);
        t("return", 36);
        t("dead", 14 | optionKey);
        t("f1", 122);
        t("dead", 14 | optionKey);
        t("1", 18);
    }
    int sz = 260 + 2 * 128 + 2 + 2 * (4 + 2 * 2 + 2);
    UInt8 *k = calloc(1, sz);
    UInt16 *w = (void *)k;
    w[0] = 3;
    k[2 + 2] = 1;
    w[129] = 2;
    for (int i = 0; i < 128; i++) {
        k[260 + i] = 'A' + i % 26;
        k[388 + i] = 'a' + i % 26;
    }
    k[260 + 5] = 0;
    k[388 + 6] = 0;
    UInt8 *d = k + 516;
    *(UInt16 *)d = 2;
    d += 2;
    d[0] = 0;
    d[1] = 5;
    *(UInt16 *)(d + 2) = 2;
    d[4] = 'A';
    d[5] = '1';
    d[6] = 'b';
    d[7] = '2';
    d[8] = '#';
    d[9] = 0;
    d += 10;
    d[0] = 1;
    d[1] = 6;
    *(UInt16 *)(d + 2) = 1;
    d[4] = 'C';
    d[5] = '3';
    d[6] = '$';
    d[7] = '%';
    T = k;
    S = 0;
    t("own a", 0);
    t("own shift", 0 | shiftKey);
    t("own caps", 0 | alphaLock);
    t("own dead", 5);
    t("own A", 0);
    t("own dead", 5);
    t("own C", 2);
    t("own dead", 5);
    t("own shift b", 1 | shiftKey);
    t("own dead2", 6 | shiftKey);
    t("own C", 2);
    t("own dead2", 6 | shiftKey);
    t("own D", 3);
    t("own dead2", 6 | shiftKey);
    t("own dead1", 5);
    t("own A", 0);
    S = 0;
    t("own dead up", 5 | 128);
    S = 0;
    t("own zero not dead", 6);
    T = NULL;
    S = 0;
    t("null a", 0);
    t("null dead", 14 | optionKey);
    t("null e", 14);
    S = 0;
    T = k;
    UInt32 v = KeyTranslate(T, 0, &S);
    printf("%x\n", (unsigned)v);
    const UInt8 *c = (const UInt8 *)GetScriptManagerVariable(smKCHRCache);
    const UInt16 *table = (const UInt16 *)c;
    printf("cache set %d tables %d plain %c%c%c shift %c%c%c dead keys %d\n", c != NULL, table[129], c[260], c[261],
           c[260 + 18], c[260 + c[2 + 2] * 128], c[260 + c[2 + 2] * 128 + 1], c[260 + c[2 + 2] * 128 + 18],
           *(const UInt16 *)(c + 260 + 128 * table[129]));
    unsigned sums[8];
    for (int m = 0; m < 8; m++) {
        static const int mods[] = {0, 1, 2, 4, 8, 10, 12, 16};
        const UInt8 *row = c + 260 + c[2 + mods[m]] * 128;
        sums[m] = 0;
        for (int i = 0; i < 128; i++)
            sums[m] = sums[m] * 31 + row[i];
        printf("%s%08x", m ? " " : "rows ", sums[m]);
    }
    printf("\n");
    for (int m = 0; m < 6; m++) {
        static const int mods[] = {0, cmdKey, shiftKey, alphaLock, optionKey, controlKey};
        printf("modifiers %x:", mods[m]);
        for (int i = 0; i < 52; i++) {
            S = 0;
            printf(" %x", (unsigned)KeyTranslate(NULL, i | mods[m], &S));
        }
        printf("\n");
    }
    return 0;
}
