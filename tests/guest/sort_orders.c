// Sorting and searching with every width, with many equal keys, and with a comparison that leaves by longjmp.
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t width;
static unsigned calls;
static jmp_buf out;

static int bytes(const void *a, const void *b)
{
    ++calls;
    return memcmp(a, b, width < 2 ? width : 2);
}

static int thunked(void *thunk, const void *a, const void *b)
{
    ++*(unsigned *)thunk;
    return -memcmp(a, b, width);
}

static int leaves(const void *a, const void *b)
{
    if (++calls == 50) longjmp(out, 7);
    return *(const int *)a - *(const int *)b;
}

static int ints(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    return x < y ? -1 : x > y;
}

static unsigned sum(const unsigned char *p, size_t n)
{
    unsigned h = 2166136261u;
    while (n--) h = (h ^ *p++) * 16777619u;
    return h;
}

static unsigned seed = 1;
static unsigned next(void) { return (seed = seed * 1103515245u + 12345u) >> 16; }

int main(void)
{
    static unsigned char data[1000 * 24];
    static const size_t counts[] = {0, 1, 2, 6, 7, 40, 41, 1000};
    for (width = 1; width <= 24; width += width < 9 ? 1 : 5)
        for (unsigned k = 0; k < sizeof(counts) / sizeof(counts[0]); ++k) {
            size_t n = counts[k];
            unsigned thunks = 0, wrong = 0;
            for (size_t i = 0; i < n * width; ++i) data[i] = (unsigned char)(next() % 5);
            qsort(data, n, width, bytes);
            for (size_t i = 1; i < n; ++i) wrong += bytes(data + (i - 1) * width, data + i * width) > 0;
            qsort_r(data, n, width, &thunks, thunked);
            for (size_t i = 1; i < n; ++i) wrong += memcmp(data + (i - 1) * width, data + i * width, width) < 0;
            printf("%2lu x %4lu: %08x wrong %u thunk %d\n", (unsigned long)width, (unsigned long)n, sum(data, n * width), wrong, thunks > 0);
        }
    static int list[500];
    for (int i = 0; i < 500; ++i) list[i] = 2 * i;
    unsigned found = 0, missed = 0;
    for (int i = -1; i <= 1000; ++i) {
        int *p = bsearch(&i, list, 500, sizeof(int), ints);
        if (p && *p == i) ++found;
        else if (!p) ++missed;
    }
    printf("found %u missed %u empty %d\n", found, missed, bsearch(list, list, 0, sizeof(int), ints) == NULL);
    calls = 0;
    int back = setjmp(out);
    if (!back) qsort(list, 500, sizeof(int), leaves);
    printf("left with %d after %u\n", back, calls);
    return 0;
}
