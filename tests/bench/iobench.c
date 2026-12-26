#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

struct worker {
    pthread_mutex_t mutex;
    unsigned calls;
    unsigned long sum;
};

static void *lock_loop(void *opaque)
{
    struct worker *w = opaque;
    for (unsigned i = 0; i < w->calls; ++i) {
        pthread_mutex_lock(&w->mutex);
        w->sum += i;
        pthread_mutex_unlock(&w->mutex);
    }
    return NULL;
}

static void report(const char *name, clock_t start, unsigned calls)
{
    double ns = (double)(clock() - start) / CLOCKS_PER_SEC * 1e9 / calls;
    printf("%s: %.1f ns/call\n", name, ns);
}

int main(int argc, char **argv)
{
    unsigned scale = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    unsigned n = 200000 * scale;
    unsigned long sum = 0;
    void *volatile keep[64];

    clock_t t = clock();
    for (unsigned i = 0; i < n; ++i) {
        void *p = malloc(32 + (i & 7) * 16);
        keep[i & 63] = p;
        free(p);
    }
    report("malloc and free small", t, n);

    for (unsigned k = 0; k < 64; ++k) keep[k] = malloc(48);
    t = clock();
    for (unsigned i = 0; i < n; ++i) {
        free(keep[i & 63]);
        keep[i & 63] = malloc(48);
    }
    report("malloc and free interleaved", t, n);
    for (unsigned k = 0; k < 64; ++k) free(keep[k]);

    t = clock();
    for (unsigned i = 0; i < n / 20; ++i) {
        void *p = malloc(200000);
        keep[0] = p;
        free(p);
    }
    report("malloc and free large", t, n / 20);

    t = clock();
    for (unsigned i = 0; i < n / 200; ++i) {
        void *p = malloc(200000);
        memset(p, (int)i, 200000);
        keep[0] = p;
        free(p);
    }
    report("malloc, fill and free large", t, n / 200);

    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    t = clock();
    for (unsigned i = 0; i < n; ++i) {
        pthread_mutex_lock(&mutex);
        sum += i;
        pthread_mutex_unlock(&mutex);
    }
    report("pthread mutex lock and unlock", t, n);

    struct worker workers[4];
    pthread_t threads[4];
    t = clock();
    for (int k = 0; k < 4; ++k) {
        pthread_mutex_init(&workers[k].mutex, NULL);
        workers[k].calls = n / 4;
        workers[k].sum = 0;
        pthread_create(&threads[k], NULL, lock_loop, &workers[k]);
    }
    for (int k = 0; k < 4; ++k) {
        pthread_join(threads[k], NULL);
        sum += workers[k].sum;
    }
    report("pthread mutex lock and unlock, 4 threads", t, n);

    pthread_key_t key;
    pthread_key_create(&key, NULL);
    pthread_setspecific(key, &sum);
    t = clock();
    for (unsigned i = 0; i < n; ++i) sum += pthread_getspecific(key) != NULL;
    report("pthread getspecific", t, n);

    char path[256], directory[256];
    const char *tmp = getenv("TMPDIR");
    snprintf(directory, sizeof(directory), "%s/s32iobench.%d", tmp && *tmp ? tmp : "/tmp", (int)getpid());
    mkdir(directory, 0755);
    snprintf(path, sizeof(path), "%s/missing.png", directory);
    t = clock();
    for (unsigned i = 0; i < n / 20; ++i) {
        FILE *f = fopen(path, "rb");
        if (f) fclose(f);
        else ++sum;
    }
    report("fopen missing file", t, n / 20);

    struct stat st;
    t = clock();
    for (unsigned i = 0; i < n / 20; ++i) sum += stat(path, &st) != 0;
    report("stat missing file", t, n / 20);

    snprintf(path, sizeof(path), "%s/data.bin", directory);
    FILE *out = fopen(path, "wb");
    static unsigned char block[65536];
    for (unsigned k = 0; k < sizeof(block); ++k) block[k] = (unsigned char)(k * 7);
    for (int k = 0; k < 16; ++k) fwrite(block, 1, sizeof(block), out);
    fclose(out);

    FILE *f = fopen(path, "rb");
    t = clock();
    for (unsigned i = 0; i < n; ++i) {
        int ch = fgetc(f);
        if (ch == EOF) rewind(f);
        else sum += (unsigned)ch;
    }
    report("fgetc", t, n);

    rewind(f);
    t = clock();
    for (unsigned i = 0; i < n; ++i) {
        unsigned char b;
        if (feof(f) || fread(&b, 1, 1, f) != 1) rewind(f);
        else sum += b;
    }
    report("feof and fread one byte", t, n);
    fclose(f);

    t = clock();
    for (unsigned i = 0; i < n / 20; ++i) {
        f = fopen(path, "rb");
        sum += (unsigned)fgetc(f);
        fclose(f);
    }
    report("fopen and fclose existing file", t, n / 20);

    t = clock();
    for (unsigned i = 0; i < n / 50; ++i) {
        DIR *d = opendir(directory);
        struct dirent *e;
        while (d && (e = readdir(d))) sum += e->d_name[0];
        if (d) closedir(d);
    }
    report("opendir and readdir", t, n / 50);

    t = clock();
    for (unsigned i = 0; i < n / 20; ++i) {
        memcpy(block + 32768, block, 32768);
        sum += block[32768 + (i & 1023)];
    }
    report("memcpy 32 KB", t, n / 20);

    t = clock();
    for (unsigned i = 0; i < n / 20; ++i) {
        memset(block, (int)i, 32768);
        sum += block[i & 1023];
    }
    report("memset 32 KB", t, n / 20);

    for (unsigned k = 0; k < sizeof(block); ++k) block[k] = (unsigned char)((k / 37) ^ (k >> 9));
    static unsigned char packed[80000], unpacked[65536];
    uLongf packed_size = sizeof(packed);
    compress(packed, &packed_size, block, sizeof(block));
    t = clock();
    for (unsigned i = 0; i < n / 1000; ++i) {
        uLongf size = sizeof(unpacked);
        uncompress(unpacked, &size, packed, packed_size);
        sum += size;
    }
    report("zlib uncompress 64 KB", t, n / 1000);

    unlink(path);
    rmdir(directory);
    printf("sum %lu\n", sum);
    return 0;
}
