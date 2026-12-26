// sdk: 10.6
#include <malloc/malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
int main(int argc, char **argv) {
    static const size_t sizes[] = {1, 16, 17, 100, 480, 481, 495, 496, 497, 500, 512, 513, 600, 1000, 1024, 1025, 1500, 4096, 5000, 8191, 15000, 15359, 15360, 15361, 15872, 15873, 16384, 20000, 65536, 100000, 126976, 126977, 127000, 131072, 200000, 1000000, 1048576, 5000000};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        void *p = malloc(sizes[i]), *q = calloc(1, sizes[i]), *r = realloc(NULL, sizes[i]), *v = valloc(sizes[i]), *m = NULL;
        posix_memalign(&m, 128, sizes[i]);
        printf("%lu: malloc %lu calloc %lu realloc %lu valloc %lu memalign %lu good %lu%s\n", (unsigned long)sizes[i], (unsigned long)malloc_size(p), (unsigned long)malloc_size(q), (unsigned long)malloc_size(r), (unsigned long)malloc_size(v), (unsigned long)malloc_size(m), (unsigned long)malloc_good_size(sizes[i]), sizes[i] <= 130048 || ((unsigned long)p & 4095) == 0 ? "" : " not page aligned");
    }
    char *g = malloc(20);
    printf("grow in place sizes %lu", (unsigned long)malloc_size(g));
    g = realloc(g, 40);
    printf(" %lu", (unsigned long)malloc_size(g));
    g = realloc(g, 2000);
    printf(" %lu", (unsigned long)malloc_size(g));
    g = realloc(g, 30);
    printf(" shrunk %lu", (unsigned long)malloc_size(g));
    g = realloc(g, 0);
    printf(" to zero %d %lu\n", g != NULL, (unsigned long)malloc_size(g));
    void *b = malloc(64);
    printf("size of a non-block %lu null %lu\n", (unsigned long)malloc_size(&argc), (unsigned long)malloc_size(NULL));
    printf("zone %d default %d name '%s'\n", malloc_zone_from_ptr(b) == malloc_default_zone(), malloc_default_zone() != NULL, malloc_get_zone_name(malloc_default_zone()));
    struct mstats ms = mstats();
    printf("mstats %d %d %d\n", ms.bytes_total > 0, ms.chunks_used > 0, ms.bytes_used > 0);
    malloc_statistics_t st;
    malloc_zone_statistics(NULL, &st);
    printf("statistics %d %d %d\n", st.blocks_in_use > 0, st.size_in_use > 0, st.size_allocated >= st.size_in_use);
    void *batch[8] = {0};
    printf("batch %u\n", malloc_zone_batch_malloc(malloc_default_zone(), 32, batch, 8));
    malloc_zone_batch_free(malloc_default_zone(), batch, 8);
    malloc_zone_t *z = malloc_create_zone(0, 0);
    malloc_set_zone_name(z, "mine");
    void *own = malloc_zone_malloc(z, 700);
    printf("own zone %d size %lu name %s", malloc_zone_from_ptr(own) == z, (unsigned long)malloc_size(own), malloc_get_zone_name(z));
    own = malloc_zone_realloc(z, own, 3000);
    printf(" realloc %lu", (unsigned long)malloc_size(own));
    malloc_destroy_zone(z);
    printf(" destroyed\n");
    int status;
    fflush(stdout);
    pid_t child = fork();
    if (!child) {
        signal(SIGTERM, SIG_DFL);
        raise(SIGTERM);
    }
    waitpid(child, &status, 0);
    printf("child killed %x\n", status);
    fflush(stdout);
    child = fork();
    if (!child) {
        execl("/usr/bin/true", "true", (char *)NULL);
        _exit(1);
    }
    waitpid(child, &status, 0);
    printf("child ran %x\n", status);
    fflush(stdout);
    child = fork();
    if (!child) {
        fputs("from the child\n", stdout);
        exit(3);
    }
    waitpid(child, &status, 0);
    printf("child exited %x\n", status);
    return 0;
}
