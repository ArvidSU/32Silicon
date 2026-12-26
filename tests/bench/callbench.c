#include <ctype.h>
#include <malloc/malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void report(const char *name, clock_t start, unsigned calls)
{
    double ns = (double)(clock() - start) / CLOCKS_PER_SEC * 1e9 / calls;
    printf("%s: %.1f ns/call\n", name, ns);
}

int main(int argc, char **argv)
{
    unsigned scale = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    unsigned n = 1000000 * scale;
    static char text[] = "Hello, Bridge! 0123456789 abcdefghijklmnopqrstuvwxyz";
    char *volatile vtext = text;
    char buffer[64];
    volatile size_t length = 24;
    char *volatile kept;
    unsigned long sum = 0;

    clock_t t = clock();
    for (unsigned i = 0; i < n; ++i) sum += (unsigned)toupper(vtext[i % 52]);
    report("toupper", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += (unsigned)tolower(vtext[i % 52]);
    report("tolower", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += strlen(vtext + (i & 15));
    report("strlen 37-52", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) {
        memcpy(buffer, vtext + (i & 7), length);
        sum += (unsigned char)buffer[i & 15];
    }
    report("memcpy 24", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += (unsigned)memcmp(vtext, text + (i & 1), 16) & 3;
    report("memcmp 16", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += (unsigned)strcmp(vtext, text + (i & 1)) & 3;
    report("strcmp", t, n);

    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += malloc_good_size(i & 255);
    report("malloc_good_size", t, n);

    t = clock();
    for (unsigned i = 0; i < n / 4; ++i) {
        kept = malloc(16 + (i & 63));
        free(kept);
    }
    report("malloc+free", t, n / 4);

    volatile double x = 2.5;
    double fsum = 0;
    t = clock();
    for (unsigned i = 0; i < n; ++i) fsum += floor(x + (double)(i & 7));
    report("floor", t, n);

    printf("sum %lu %.0f\n", sum, fsum);
    return 0;
}
