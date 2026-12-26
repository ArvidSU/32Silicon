// sdk: 10.6
// link: -libsystem_version 125.2.11
// Linked for 10.6: malloc hands a freed large block out as it was, calloc and smaller blocks still come back empty.
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

enum { BIG = 200000 };

/* through pointers, so that the compiler makes no assumptions about them */
static void *(*volatile get)(size_t) = malloc;
static void (*volatile give)(void *) = free;
static void *(*volatile set)(void *, int, size_t) = memset;

static int all(const unsigned char *p, size_t n, int value)
{
    for (size_t k = 0; k < n; ++k)
        if (p[k] != value) return 0;
    return 1;
}

static unsigned char *used(size_t n, int value)
{
    unsigned char *p = get(n);
    set(p, value, n);
    give(p);
    return p;
}

static int mapped(const void *p)
{
    vm_address_t at = (vm_address_t)p;
    vm_size_t size;
    vm_region_basic_info_data_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT;
    mach_port_t object;
    return !vm_region(mach_task_self(), &at, &size, VM_REGION_BASIC_INFO, (vm_region_info_t)&info, &count, &object) &&
           at <= (vm_address_t)p;
}

static volatile int stop;

static void *worker(void *seed)
{
    unsigned s = (unsigned)(size_t)seed;
    int mark = (int)(size_t)seed;
    long wrong = 0;
    for (int k = 0; k < 1500; ++k) {
        s = s * 1103515245 + 12345;
        size_t n = 131000 + (s >> 8) % 300000;
        unsigned char *p = s & 64 ? calloc(1, n) : malloc(n);
        if (s & 64) wrong += p[0] || p[n / 3] || p[n - 1];
        p[0] = p[n / 3] = p[n - 1] = (unsigned char)mark;
        if (s & 128) {
            p = realloc(p, n + 70000);
            wrong += p[0] != mark || p[n / 3] != mark;
            p[n - 1] = (unsigned char)mark;
        }
        wrong += malloc_size(p) < n || p[0] != mark || p[n / 3] != mark || p[n - 1] != mark;
        free(p);
    }
    return (void *)wrong;
}

static void *mapper(void *unused)
{
    long wrong = 0;
    while (!stop) {
        vm_address_t at = 0;
        if (vm_allocate(mach_task_self(), &at, 65536, VM_FLAGS_ANYWHERE)) ++wrong;
        wrong += !all((unsigned char *)at, 65536, 0);
        memset((void *)at, 0xee, 65536);
        mprotect((void *)(at + 4096), 4096, PROT_READ);
        wrong += !all((unsigned char *)at, 65536, 0xee);
        vm_deallocate(mach_task_self(), at, 65536);
    }
    return (void *)wrong;
}

int main(void)
{
    unsigned char *p = used(BIG, 0x5a), *q = get(BIG);
    printf("as it was: %d %d\n", q == p, all(q, BIG, 0x5a));
    free(q);
    q = valloc(BIG);
    printf("valloc too: %d %d\n", q == p, all(q, BIG, 0x5a));
    free(q);
    q = calloc(1, BIG);
    printf("calloc is empty: %d %d\n", q == p, all(q, malloc_size(q), 0));
    free(q);

    int empty = 1;
    for (int k = 0; k < 20; ++k) {
        used(100000, 0x77);
        q = get(100000);
        empty &= all(q, 100000, 0);
        free(q);
    }
    printf("smaller blocks are empty: %d\n", empty);

    /* 31 pages: malloc takes a small block, but valloc needs room for the alignment, and that makes it a large one */
    p = valloc(126976);
    set(p, 0x33, malloc_size(p));
    give(p);
    q = valloc(126976);
    printf("valloc of 124 KB: %lu bytes, as it was: %d %d\n", (unsigned long)malloc_size(q), q == p, all(q, 126976, 0x33));
    free(q);
    q = get(126976);
    printf("malloc of 124 KB: %lu bytes, empty: %d\n", (unsigned long)malloc_size(q), all(q, 126976, 0));
    free(q);

    p = used(BIG, 1);
    printf("freed is not mapped: %d\n", !mapped(p) && !mapped(p + BIG / 2) && !mapped(p + BIG - 1));
    q = get(BIG);
    printf("in use it is: %d\n", q == p && mapped(p) && mapped(p + BIG / 2) && mapped(p + BIG - 1));
    free(q);

    vm_address_t at = ((vm_address_t)p + 65535) & ~(vm_address_t)65535;
    kern_return_t r = vm_allocate(mach_task_self(), &at, 65536, VM_FLAGS_FIXED);
    printf("allocated over it: %d, empty: %d\n", r, all((unsigned char *)at, 65536, 0));
    memset((void *)at, 9, 65536);
    void *others[8];
    for (int k = 0; k < 8; ++k) memset(others[k] = malloc(BIG), k, BIG);
    printf("left alone: %d\n", all((unsigned char *)at, 65536, 9));
    int kept = 1;
    for (int k = 0; k < 8; ++k) {
        kept &= all(others[k], BIG, k);
        free(others[k]);
    }
    printf("and the blocks too: %d\n", kept);
    vm_deallocate(mach_task_self(), at, 65536);

    int writable = 1;
    for (int k = 0; k < 10; ++k) {
        p = malloc(BIG);
        mprotect((void *)(((size_t)p + 4095 + 4096 * (size_t)(4 * k)) & ~(size_t)4095), 4096, PROT_READ);
        free(p);
        p = get(BIG);
        set(p, k, BIG);
        writable &= all(p, BIG, k);
        free(p);
    }
    printf("writable after mprotect: %d\n", writable);

    unsigned char *a = malloc(BIG), *b = malloc(BIG), *c = malloc(300000);
    memset(a, 1, BIG);
    memset(b, 2, BIG);
    memset(c, 3, 300000);
    a = realloc(a, 260000);
    c = realloc(c, 150000);
    b = realloc(b, 2000000);
    printf("realloc: %d %d %d\n", all(a, BIG, 1), all(b, BIG, 2), all(c, 150000, 3));
    free(a);
    free(b);
    free(c);

    malloc_statistics_t before, during, after;
    malloc_zone_statistics(malloc_default_zone(), &before);
    a = get(5000000);
    b = get(BIG);
    malloc_zone_statistics(malloc_default_zone(), &during);
    give(a);
    give(b);
    malloc_zone_statistics(malloc_default_zone(), &after);
    printf("statistics: %u blocks, %d, back: %d\n", during.blocks_in_use - before.blocks_in_use,
           during.size_in_use - before.size_in_use >= 5000000 + BIG && during.max_size_in_use >= during.size_in_use,
           after.blocks_in_use == before.blocks_in_use && after.size_in_use == before.size_in_use);

    pthread_t t[4], m;
    long wrong = 0;
    void *result;
    pthread_create(&m, NULL, mapper, NULL);
    for (size_t k = 0; k < 4; ++k) pthread_create(&t[k], NULL, worker, (void *)(k + 1));
    for (int k = 0; k < 4; ++k) {
        pthread_join(t[k], &result);
        wrong += (long)result;
    }
    stop = 1;
    pthread_join(m, &result);
    printf("wrong in five threads: %ld\n", wrong + (long)result);
    return 0;
}
