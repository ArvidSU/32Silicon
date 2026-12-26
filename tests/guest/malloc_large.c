// sdk: 10.6
// Large blocks come back empty after being freed, and memory mapped over a freed one is left alone.
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

static int dirty(const unsigned char *p, size_t n)
{
    for (size_t k = 0; k < n; ++k)
        if (p[k]) return 1;
    return 0;
}

static void *worker(void *seed)
{
    unsigned s = (unsigned)(size_t)seed;
    long wrong = 0;
    for (int k = 0; k < 400; ++k) {
        s = s * 1103515245 + 12345;
        size_t n = 70000 + (s >> 8) % 600000;
        unsigned char *p = calloc(1, n);
        if (!p || p[0] || p[n / 2] || p[n - 1]) ++wrong;
        memset(p, (int)(size_t)seed, n);
        unsigned char *q = realloc(p, n + n / 3);
        if (!q || q[0] != (unsigned char)(size_t)seed || q[n - 1] != q[0]) ++wrong;
        free(q);
    }
    return (void *)wrong;
}

int main(void)
{
    static const size_t sizes[] = {70000, 130000, 200000, 210000, 1000000, 3000000, 6000000};
    int bad = 0;
    for (int round = 0; round < 6; ++round)
        for (int k = 0; k < 7; ++k) {
            unsigned char *p = calloc(1, sizes[k]);
            bad += !p || dirty(p, sizes[k]);
            memset(p, 0xaa, malloc_size(p));
            free(p);
        }
    printf("dirty blocks from calloc: %d\n", bad);

    unsigned char *all[40];
    for (int k = 0; k < 40; ++k) memset(all[k] = malloc(300000), k + 1, 300000);
    for (int k = 0; k < 40; k += 2) free(all[k]);
    for (int k = 0; k < 40; k += 2) memset(all[k] = malloc(290000), k + 1, 290000);
    bad = 0;
    for (int k = 0; k < 40; ++k) bad += all[k][0] != k + 1 || all[k][289999] != k + 1;
    for (int k = 0; k < 40; ++k) free(all[k]);
    printf("blocks that ran into another: %d\n", bad);

    unsigned char *p = malloc(400000);
    memset(p, 1, 400000);
    free(p);
    unsigned char *mapped = mmap(p, 65536, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
    printf("mapped over it: %d, empty: %d\n", mapped == p, !dirty(mapped, 65536));
    memset(mapped, 7, 65536);
    bad = 0;
    for (int k = 0; k < 20; ++k) {
        unsigned char *q = malloc(400000);
        memset(q, 9, 400000);
        bad += q < mapped + 65536 && q + 400000 > mapped;
        all[k] = q;
    }
    for (int k = 0; k < 65536; ++k) bad += mapped[k] != 7;
    for (int k = 0; k < 20; ++k) free(all[k]);
    printf("trouble with it: %d\n", bad);
    munmap(mapped, 65536);

    p = malloc(200000);
    mprotect((void *)(((size_t)p + 8191) & ~(size_t)4095), 4096, PROT_READ);
    free(p);
    p = malloc(200000);
    memset(p, 3, 200000);
    printf("writable again: %d\n", p[199999] == 3);
    free(p);

    pthread_t t[4];
    long wrong = 0;
    for (size_t k = 0; k < 4; ++k) pthread_create(&t[k], NULL, worker, (void *)(k + 1));
    for (int k = 0; k < 4; ++k) {
        void *r;
        pthread_join(t[k], &r);
        wrong += (long)r;
    }
    printf("wrong in four threads: %ld\n", wrong);

    unsigned count = 0;
    static void *many[4096];
    for (int k = 0; k < 16; ++k) free(malloc(2000000));
    while (count < 4096 && (many[count] = malloc(64 << 20))) ++count;
    unsigned fit = 0;
    void *small = malloc(3000000);
    fit = small != NULL;
    free(small);
    while (count) free(many[--count]);
    printf("still works when memory runs out: %d\n", fit || malloc(3000000) != NULL);
    return 0;
}
