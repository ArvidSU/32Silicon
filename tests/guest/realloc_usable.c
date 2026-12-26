#include <malloc/malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int filled(const unsigned char *p, size_t n, unsigned char seed)
{
    for (size_t k = 0; k < n; ++k)
        if (p[k] != (unsigned char)(seed + k)) return 0;
    return 1;
}

static void fill(unsigned char *p, size_t n, unsigned char seed)
{
    for (size_t k = 0; k < n; ++k) p[k] = (unsigned char)(seed + k);
}

int main(void)
{
    int moved_ok = 1, grown_ok = 1, usable = 1, zero_ok = 1;
    for (size_t size = 1; size < 3000; size += 7) {
        unsigned char *p = malloc(size);
        size_t n = malloc_size(p);
        usable &= n >= size;
        fill(p, n, (unsigned char)size);
        p = realloc(p, n);
        grown_ok &= filled(p, n, (unsigned char)size);
        p = realloc(p, n * 3 + 100);
        moved_ok &= filled(p, n, (unsigned char)size);
        free(p);
    }
    for (int round = 0; round < 50; ++round) {
        unsigned char *p = malloc(200);
        memset(p, 0xa5, malloc_size(p));
        free(p);
        unsigned char *q = calloc(1, 200);
        for (size_t k = 0; k < 200; ++k) zero_ok &= q[k] == 0;
        free(q);
    }
    printf("usable size at least requested %d\n", usable);
    printf("realloc to the usable size keeps it %d\n", grown_ok);
    printf("realloc that moves keeps the usable bytes %d\n", moved_ok);
    printf("calloc after a dirty free is zero %d\n", zero_ok);
    return 0;
}
