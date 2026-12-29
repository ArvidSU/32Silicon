/* The comparison is the program's, so sorting and searching here spare a call into the host and back for each. */
#include <stddef.h>
#include <stdlib.h>

typedef unsigned char byte;

struct order {
    int (*plain)(const void *, const void *);
    int (*with)(void *, const void *, const void *);
    void *thunk;
};

static inline int compare(const struct order *o, const byte *a, const byte *b)
{
    return o->plain ? o->plain(a, b) : o->with(o->thunk, a, b);
}

static inline void swap(byte *a, byte *b, size_t n)
{
    if (a == b) return;
    for (; n >= 4; n -= 4, a += 4, b += 4) {
        unsigned t = *(unsigned *)a;
        *(unsigned *)a = *(unsigned *)b;
        *(unsigned *)b = t;
    }
    for (; n; --n, ++a, ++b) {
        byte t = *a;
        *a = *b;
        *b = t;
    }
}

static byte *middle(const struct order *o, byte *a, byte *b, byte *c)
{
    if (compare(o, a, b) < 0) {
        if (compare(o, b, c) < 0) return b;
        return compare(o, a, c) < 0 ? c : a;
    }
    if (compare(o, b, c) > 0) return b;
    return compare(o, a, c) < 0 ? a : c;
}

static size_t least(size_t a, size_t b) { return a < b ? a : b; }

static void sort(byte *a, size_t n, size_t size, const struct order *o)
{
    while (n >= 7) {
        byte *end = a + n * size, *last = end - size, *pivot = a + n / 2 * size;
        byte *low = a, *high = last;
        if (n > 40) {
            size_t d = n / 8 * size;
            low = middle(o, low, low + d, low + 2 * d);
            pivot = middle(o, pivot - d, pivot, pivot + d);
            high = middle(o, high - 2 * d, high - d, high);
        }
        swap(a, middle(o, low, pivot, high), size);
        byte *equal_low = a + size, *up = a + size, *down = last, *equal_high = last;
        for (;;) {
            int r;
            while (up <= down && (r = compare(o, up, a)) <= 0) {
                if (!r) {
                    swap(equal_low, up, size);
                    equal_low += size;
                }
                up += size;
            }
            while (up <= down && (r = compare(o, down, a)) >= 0) {
                if (!r) {
                    swap(down, equal_high, size);
                    equal_high -= size;
                }
                down -= size;
            }
            if (up > down) break;
            swap(up, down, size);
            up += size;
            down -= size;
        }
        size_t less = (size_t)(up - equal_low), more = (size_t)(equal_high - down), k;
        k = least((size_t)(equal_low - a), less);
        if (k) swap(a, up - k, k);
        k = least(more, (size_t)(last - equal_high));
        if (k) swap(up, end - k, k);
        if (less > size) sort(a, less / size, size, o);
        a = end - more;
        n = more / size;
    }
    for (byte *m = a + size, *end = a + n * size; m < end; m += size)
        for (byte *l = m; l > a && compare(o, l - size, l) > 0; l -= size) swap(l, l - size, size);
}

void qsort(void *base, size_t count, size_t size, int (*comparison)(const void *, const void *))
{
    struct order o = {comparison, 0, 0};
    if (count > 1 && size) sort(base, count, size, &o);
}

void qsort_r(void *base, size_t count, size_t size, void *thunk, int (*comparison)(void *, const void *, const void *))
{
    struct order o = {0, comparison, thunk};
    if (count > 1 && size) sort(base, count, size, &o);
}

void *bsearch(const void *key, const void *base, size_t count, size_t size, int (*comparison)(const void *, const void *))
{
    const byte *a = base;
    while (count) {
        const byte *at = a + count / 2 * size;
        int r = comparison(key, at);
        if (!r) return (void *)at;
        if (r > 0) {
            a = at + size;
            --count;
        }
        count /= 2;
    }
    return NULL;
}
