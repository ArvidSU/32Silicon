// sdk: 10.6
// CompareString and IdenticalString over every pair of Mac Roman characters, and over ligatures.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    setbuf(stdout, 0);
    int bad = 0, badi = 0;
    unsigned long h = 0;
    for (int a = 0; a < 256; a++)
        for (int b = 0; b < 256; b++) {
            unsigned char x[2] = {1, a}, y[2] = {1, b};
            int c = CompareString(x, y, NULL), r = RelString(x, y, 0, 0), r1 = RelString(x, y, 1, 1),
                i = IdenticalString(x, y, NULL);
            h = h * 31 + c + 2;
            bad += c != (r ? r : r1);
            badi += i != (r != 0);
        }
    printf("pairs unlike RelString %d %d, hash of all %lx\n", bad, badi, h);
    const char *l[] = {"\xae",
                       "AE",
                       "ae",
                       "\xbe",
                       "\xa7",
                       "ss",
                       "s",
                       "Mac OS X",
                       "mac os x",
                       "\xcf",
                       "OE",
                       "Straw",
                       "Stra\xa7"
                       "e",
                       "Strasse"};
    int n = 14;
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            Str255 x, y;
            x[0] = strlen(l[i]);
            memcpy(x + 1, l[i], x[0]);
            y[0] = strlen(l[j]);
            memcpy(y + 1, l[j], y[0]);
            printf(" %2d/%d", CompareString(x, y, NULL), IdenticalString(x, y, NULL));
        }
        printf("\n");
    }
    return 0;
}
