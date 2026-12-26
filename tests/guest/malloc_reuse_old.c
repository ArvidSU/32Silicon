// link: -libsystem_version 111.1.4
// Linked for 10.5, where a large block always came straight from the system: it is empty however it was used before.
#include <malloc/malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* through pointers, so that the compiler makes no assumptions about them */
static void *(*volatile get)(size_t) = malloc;
static void (*volatile give)(void *) = free;
static void *(*volatile set)(void *, int, size_t) = memset;

static int empty(const unsigned char *p, size_t from, size_t to)
{
    for (size_t k = from; k < to; ++k)
        if (p[k]) return 0;
    return 1;
}

int main(void)
{
    static const size_t sizes[] = {20000, 100000, 131000, 200000, 1000000, 4000000, 6000000};
    int malloced = 1, valloced = 1, grown = 1, kept = 1;
    for (int round = 0; round < 4; ++round)
        for (int k = 0; k < 7; ++k) {
            size_t n = sizes[k];
            unsigned char *p = get(n);
            malloced &= empty(p, 0, malloc_size(p));
            set(p, 0xaa, malloc_size(p));
            give(p);
            p = valloc(n);
            valloced &= empty(p, 0, malloc_size(p));
            set(p, 0xbb, malloc_size(p));
            give(p);
            unsigned char *small = get(n / 2);
            size_t had = malloc_size(small);
            set(small, 0xcc, had);
            p = realloc(small, n);
            kept &= p[0] == 0xcc && p[had - 1] == 0xcc;
            grown &= empty(p, had, malloc_size(p));
            set(p, 0xdd, malloc_size(p));
            give(p);
        }
    printf("malloc: %d\nvalloc: %d\nrealloc keeps: %d, the rest is empty: %d\n", malloced, valloced, kept, grown);
    return 0;
}
