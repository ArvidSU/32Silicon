#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

/* The loops first run while the program has one thread and nothing to share, and again, the same code, once a second
   thread or another process watches their stores: x86's order between them must hold from the first shared access. */

#define SLOTS 256

struct line { volatile uint32_t v; uint32_t pad[31]; };
struct area { struct line data[SLOTS], ready[SLOTS], tail; };

static struct area own __attribute__((aligned(4096)));

static __attribute__((noinline)) void writer(struct area *a, uint32_t from, uint32_t to, uint32_t room)
{
    for (uint32_t i = from; i <= to; ++i) {
        while (i - a->tail.v > room) {}
        a->data[i * 37 % SLOTS].v = i;
        a->ready[i % SLOTS].v = i;
    }
}

static __attribute__((noinline)) uint32_t reader(struct area *a, uint32_t from, uint32_t to)
{
    uint32_t bad = 0;
    for (uint32_t i = from; i <= to; ++i) {
        while (a->ready[i % SLOTS].v != i) {}
        if (a->data[i * 37 % SLOTS].v != i) ++bad;
        a->tail.v = i;
    }
    return bad;
}

/* loops of one block, with tables: each word is written before its flag, so one read after the flag is as new */
static uint32_t words[SLOTS] __attribute__((aligned(128))), flags[SLOTS] __attribute__((aligned(128)));

static __attribute__((noinline)) void stream(uint32_t *w, uint32_t *f, uint32_t from, uint32_t count)
{
    __asm__ volatile("1: movl %0, %%eax; andl $255, %%eax; imull $37, %%eax, %%edx; andl $255, %%edx;"
                     "movl %0, (%2,%%edx,4); movl %0, (%3,%%eax,4); incl %0; decl %1; jnz 1b"
                     : "+r"(from), "+r"(count) : "r"(w), "r"(f) : "eax", "edx", "memory", "cc");
}

static __attribute__((noinline)) uint32_t watch(volatile uint32_t *w, volatile uint32_t *f, uint32_t count)
{
    uint32_t bad = 0;
    do {
        uint32_t seen = f[count & 255];
        bad += (int32_t)(w[seen * 37 & 255] - seen) < 0;
    } while (--count);
    return bad;
}

static uint32_t alone(struct area *a)
{
    uint32_t bad = 0;
    for (uint32_t k = 0; k < 40; ++k) {
        writer(a, k * 200 + 1, k * 200 + 200, SLOTS - 1);
        bad += reader(a, k * 200 + 1, k * 200 + 200);
        stream(words, flags, k * SLOTS, SLOTS);
        bad += watch(words, flags, SLOTS);
    }
    return bad;
}

enum { ALONE = 8000, ROUNDS = 1500000 };

static void *read_all(void *p)
{
    return (void *)(uintptr_t)reader(p, ALONE + 1, ALONE + ROUNDS);
}

static void *watch_all(void *p)
{
    return (void *)(uintptr_t)watch(words, flags, 30000000);
}

static void *write_all(void *p)
{
    writer(p, ALONE + ROUNDS + 1, ALONE + 2 * ROUNDS, SLOTS - 1);
    return p;
}

static void with_thread(void)
{
    pthread_t thread;
    void *result;
    printf("alone: %u stale\n", alone(&own));
    if (pthread_create(&thread, NULL, read_all, &own)) exit(1);
    writer(&own, ALONE + 1, ALONE + ROUNDS, SLOTS - 1);
    pthread_join(thread, &result);
    printf("read by a thread: %u stale\n", (unsigned)(uintptr_t)result);
    if (pthread_create(&thread, NULL, write_all, &own)) exit(1);
    printf("written by a thread: %u stale\n", reader(&own, ALONE + ROUNDS + 1, ALONE + 2 * ROUNDS));
    pthread_join(thread, NULL);
}

static void with_watcher(void)
{
    pthread_t thread;
    void *result;
    uint32_t bad = alone(&own);
    if (pthread_create(&thread, NULL, watch_all, NULL)) exit(1);
    stream(words, flags, 40 * SLOTS, 30000000);
    pthread_join(thread, &result);
    printf("alone: %u stale\ntables read by a thread: %u stale\n", bad, (unsigned)(uintptr_t)result);
}

static void with_process(void)
{
    uint32_t bad = alone(&own);
    char path[] = "/tmp/solo_orderXXXXXX";
    int fd = mkstemp(path);
    if (fd < 0 || unlink(path) || ftruncate(fd, sizeof(struct area))) exit(1);
    struct area *a = mmap(NULL, sizeof(*a), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (a == MAP_FAILED) exit(1);
    a->tail.v = ALONE;
    fflush(stdout);
    pid_t child = fork();
    if (!child) {
        uint32_t stale = reader(a, ALONE + 1, ALONE + ROUNDS);
        printf("alone: %u stale\nread by a process: %u stale\n", bad, stale);
        fflush(stdout);
        _exit(0);
    }
    writer(a, ALONE + 1, ALONE + ROUNDS, SLOTS - 1);
    waitpid(child, NULL, 0);
}

int main(void)
{
    pid_t child = fork();
    if (!child) {
        with_process();
        return 0;
    }
    waitpid(child, NULL, 0);
    child = fork();
    if (!child) {
        with_watcher();
        return 0;
    }
    waitpid(child, NULL, 0);
    with_thread();
    return 0;
}
