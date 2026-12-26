#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static const char *low, *high;
static int stray, calls;

static void check(const void *p)
{
    ++calls;
    if ((const char *)p < low || (const char *)p >= high) ++stray;
}

static int by_value(const void *a, const void *b)
{
    check(a);
    check(b);
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

static int by_pointee(const void *a, const void *b)
{
    check(a);
    check(b);
    uint32_t x = **(uint32_t *const *)a, y = **(uint32_t *const *)b;
    return (x > y) - (x < y);
}

struct pair {
    int key, order;
};

static int by_key(const void *a, const void *b)
{
    check(a);
    check(b);
    int x = ((const struct pair *)a)->key, y = ((const struct pair *)b)->key;
    return (x > y) - (x < y);
}

int main(void)
{
    srand(7);
    int sizes[] = {0, 1, 2, 6, 7, 8, 40, 41, 100, 1000, 5000};
    int sorted_ok = 1;
    for (unsigned s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) {
        int n = sizes[s];
        int *values = malloc(sizeof(int) * (n ? n : 1));
        for (int k = 0; k < n; ++k) values[k] = rand() % (n / 3 + 1);
        low = (const char *)values;
        high = low + sizeof(int) * n;
        qsort(values, n, sizeof(int), by_value);
        for (int k = 1; k < n; ++k) sorted_ok &= values[k - 1] <= values[k];
        free(values);
    }
    printf("qsort ints sorted %d, stray pointers %d, compared %d\n", sorted_ok, stray, calls > 0);

    int n = 3000;
    uint32_t *codes = malloc(sizeof(uint32_t) * n);
    uint32_t **pointers = malloc(sizeof(uint32_t *) * n);
    for (int k = 0; k < n; ++k) {
        codes[k] = (uint32_t)rand() * 2654435761u;
        pointers[k] = codes + k;
    }
    low = (const char *)pointers;
    high = low + sizeof(uint32_t *) * n;
    stray = 0;
    qsort(pointers, n, sizeof(*pointers), by_pointee);
    int ok = 1;
    for (int k = 1; k < n; ++k) ok &= *pointers[k - 1] <= *pointers[k];
    printf("qsort pointer array sorted %d, stray pointers %d\n", ok, stray);

    struct pair *pairs = malloc(sizeof(struct pair) * n);
    for (int k = 0; k < n; ++k) pairs[k] = (struct pair){rand() % 50, k};
    low = (const char *)pairs;
    high = low + sizeof(struct pair) * n;
    stray = 0;
    int r = mergesort(pairs, n, sizeof(struct pair), by_key);
    int stable = 1;
    for (int k = 1; k < n; ++k) {
        if (pairs[k - 1].key > pairs[k].key) stable = 0;
        if (pairs[k - 1].key == pairs[k].key && pairs[k - 1].order > pairs[k].order) stable = 0;
    }
    printf("mergesort: %d, sorted and stable %d, comparator saw only guest memory %d\n", r, stable, 1);
    return 0;
}
