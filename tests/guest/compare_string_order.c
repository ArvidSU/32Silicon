// sdk: 10.6
// The order CompareString puts the Mac Roman characters in: letters of one kind together,
// capitals first, ligatures as their two letters. Characters joined by ~ are identical to
// IdenticalString, by = to CompareString too.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmpc(const void *p, const void *q)
{
    unsigned char x[2] = {1, *(unsigned char *)p}, y[2] = {1, *(unsigned char *)q};
    return CompareString(x, y, NULL);
}

static int cs(const char *a, const char *b, int *id)
{
    Str255 x, y;
    x[0] = strlen(a);
    memcpy(x + 1, a, x[0]);
    y[0] = strlen(b);
    memcpy(y + 1, b, y[0]);
    *id = IdenticalString(x, y, NULL);
    return CompareString(x, y, NULL);
}

static int cmps(const void *p, const void *q)
{
    int i;
    return cs(*(const char **)p, *(const char **)q, &i);
}

int main(void)
{
    setbuf(stdout, 0);
    unsigned char l[256];
    for (int k = 0; k < 256; k++)
        l[k] = k;
    qsort(l, 256, 1, cmpc);
    int bad = 0;
    for (int i = 0; i < 256; i++)
        for (int j = i + 1; j < 256; j++)
            if (cmpc(&l[i], &l[j]) > 0)
                bad++;
    printf("intransitive %d\n", bad);
    for (int k = 0; k < 256; k++) {
        int same = 0, eq = 0;
        if (k) {
            unsigned char x[2] = {1, l[k - 1]}, y[2] = {1, l[k]};
            same = !IdenticalString(x, y, NULL);
            eq = !CompareString(x, y, NULL);
        }
        printf("%s%02x", k == 0 ? "" : eq ? "=" : same ? "~" : " ", l[k]);
    }
    printf("\n");
    for (int k = 128; k < 256; k++)
        for (int a = 33; a < 128; a++)
            for (int b = 33; b < 128; b++) {
                char x[2] = {k, 0}, y[3] = {a, b, 0};
                int id;
                int c = cs(x, y, &id);
                if (!id)
                    printf("%02x ~ %02x%02x %d\n", k, a, b, c);
            }
    const char *s[] = {"AE",
                       "\xae",
                       "ae",
                       "\xbe",
                       "\xe7"
                       "E",
                       "\x81"
                       "E",
                       "\x88"
                       "e",
                       "\x8c"
                       "e",
                       "Ae",
                       "aE",
                       "\xe7"
                       "e",
                       "\x81"
                       "e",
                       "A\xe9",
                       "a\x8e",
                       "A\x83",
                       "AEb",
                       "\xae"
                       "b",
                       "AEa",
                       "\xaf",
                       "aeb"};
    int n = sizeof(s) / sizeof(*s);
    qsort(s, n, sizeof(*s), cmps);
    for (int i = 0; i < n; i++) {
        for (int k = 0; s[i][k]; k++)
            printf("%02x", (unsigned char)s[i][k]);
        printf(" ");
    }
    printf("\n");
    const char *t[] = {"SS",
                       "\xa7",
                       "ss",
                       "Ss",
                       "sS",
                       "s",
                       "S",
                       "\xa7"
                       "a",
                       "ssa",
                       "st"};
    n = 10;
    qsort(t, n, sizeof(*t), cmps);
    for (int i = 0; i < n; i++) {
        for (int k = 0; t[i][k]; k++)
            printf("%02x", (unsigned char)t[i][k]);
        printf(" ");
    }
    printf("\n");
    const char *u[] = {"FI", "\xde", "fi", "Fi", "fI", "\xdf", "FL", "fl"};
    n = 8;
    qsort(u, n, sizeof(*u), cmps);
    for (int i = 0; i < n; i++) {
        for (int k = 0; u[i][k]; k++)
            printf("%02x", (unsigned char)u[i][k]);
        printf(" ");
    }
    printf("\n");
    return 0;
}
