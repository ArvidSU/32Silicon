// sdk: 10.6
// The malloc zone API of malloc/malloc.h: the default and purgeable zones, created and
// registered zones, the malloc family routed through the default zone's function pointers
// (as programs that patch them to watch allocations expect), and free, realloc and
// malloc_size finding the zone that owns a block. Expected output is the same program run
// natively (clang -arch arm64), except that malloc_zone_malloc on the default zone calls its
// patched malloc pointer, as Mac OS X 10.6 does and current macOS no longer does.
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static malloc_zone_t *def;
static void *(*real_malloc)(malloc_zone_t *, size_t);
static void (*real_free)(malloc_zone_t *, void *);
static int mallocs, frees;

static void *count_malloc(malloc_zone_t *zone, size_t size)
{
    ++mallocs;
    return real_malloc(zone, size);
}

static void count_free(malloc_zone_t *zone, void *p)
{
    ++frees;
    real_free(zone, p);
}

static void zone_writable(malloc_zone_t *zone, int on)
{
    uintptr_t page = (uintptr_t)zone & ~(uintptr_t)(getpagesize() - 1);
    mprotect((void *)page, (uintptr_t)zone - page + sizeof(*zone), on ? PROT_READ | PROT_WRITE : PROT_READ);
}

static char arena[4096] __attribute__((aligned(16)));
static size_t arena_used;
static int arena_frees;

static int in_arena(const void *p)
{
    return (const char *)p >= arena && (const char *)p < arena + sizeof(arena);
}

static size_t arena_size(malloc_zone_t *zone, const void *p)
{
    return in_arena(p) ? 64 : 0;
}

static void *arena_malloc(malloc_zone_t *zone, size_t size)
{
    if (size > 64 || arena_used + 64 > sizeof(arena)) return NULL;
    void *p = arena + arena_used;
    arena_used += 64;
    return p;
}

static void arena_free(malloc_zone_t *zone, void *p)
{
    if (in_arena(p)) ++arena_frees;
}

static int zone_listed(malloc_zone_t *zone)
{
    vm_address_t *zones = NULL;
    unsigned count = 0;
    if (malloc_get_all_zones(mach_task_self(), NULL, &zones, &count) != KERN_SUCCESS) return -1;
    for (unsigned k = 0; k < count; ++k)
        if (zones[k] == (vm_address_t)zone) return 1;
    return 0;
}

int main(void)
{
    def = malloc_default_zone();
    printf("default %s version %s\n", malloc_get_zone_name(def), def->version >= 6 ? "6 or later" : "old");
    void *p = malloc(40);
    printf("malloc in default %d size ok %d\n", malloc_zone_from_ptr(p) == def, malloc_size(p) >= 40);
    int local;
    printf("stack in no zone %d\n", malloc_zone_from_ptr(&local) == NULL);

    zone_writable(def, 1);
    real_malloc = def->malloc;
    real_free = def->free;
    def->malloc = count_malloc;
    def->free = count_free;
    zone_writable(def, 0);
    void *q = malloc_zone_malloc(def, 24);
    printf("hooked zone malloc %d free %d\n", mallocs > 0, frees);
    malloc_zone_free(def, q);
    printf("hooked zone free %d\n", frees > 0);
    zone_writable(def, 1);
    def->malloc = real_malloc;
    def->free = real_free;
    zone_writable(def, 0);
    free(p);

    malloc_zone_t *purge = malloc_default_purgeable_zone();
    printf("purgeable %s distinct %d\n", malloc_get_zone_name(purge), purge != def);
    void *pp = malloc_zone_malloc(purge, 100);
    printf("purgeable owns %d\n", malloc_zone_from_ptr(pp) == purge);
    malloc_make_purgeable(pp);
    printf("nonpurgeable %d\n", malloc_make_nonpurgeable(pp));
    free(pp);

    malloc_zone_t *made = malloc_create_zone(0, 0);
    printf("created name null %d listed %d\n", malloc_get_zone_name(made) == NULL, zone_listed(made));
    malloc_set_zone_name(made, "guest zone");
    printf("created name %s\n", malloc_get_zone_name(made));
    char *m = malloc_zone_malloc(made, 100);
    strcpy(m, "kept");
    printf("created owns %d size ok %d\n", malloc_zone_from_ptr(m) == made, malloc_size(m) >= 100);
    m = realloc(m, 5000);
    printf("realloc stays %d text %s\n", malloc_zone_from_ptr(m) == made, m);
    free(m);
    void *batch[4] = {0};
    unsigned got = malloc_zone_batch_malloc(made, 32, batch, 4);
    int batch_ok = got > 0;
    for (unsigned k = 0; k < got; ++k) batch_ok &= malloc_zone_from_ptr(batch[k]) == made;
    printf("batch ok %d\n", batch_ok);
    malloc_zone_batch_free(made, batch, got);
    void *aligned = malloc_zone_memalign(made, 256, 10);
    printf("memalign %d\n", ((uintptr_t)aligned & 255) == 0);
    malloc_zone_free(made, aligned);
    malloc_destroy_zone(made);
    printf("destroyed listed %d\n", zone_listed(made));

    static malloc_zone_t mine;
    memset(&mine, 0, sizeof(mine));
    mine.size = arena_size;
    mine.malloc = arena_malloc;
    mine.free = arena_free;
    mine.zone_name = "arena";
    mine.version = 0;
    malloc_zone_register(&mine);
    void *a = malloc_zone_malloc(&mine, 16);
    printf("arena block %d from_ptr %d size %d\n", in_arena(a), malloc_zone_from_ptr(a) == &mine, (int)malloc_size(a));
    free(a);
    printf("arena frees %d\n", arena_frees);
    malloc_zone_unregister(&mine);
    printf("arena listed %d\n", zone_listed(&mine));

    void *z = calloc(10, 10);
    int zero = 1;
    for (int k = 0; k < 100; ++k) zero &= ((char *)z)[k] == 0;
    printf("calloc zero %d\n", zero);
    free(z);
    void *pm = NULL;
    printf("posix_memalign %d aligned %d\n", posix_memalign(&pm, 128, 77), ((uintptr_t)pm & 127) == 0);
    free(pm);
    printf("check %d\n", (int)malloc_zone_check(NULL));
    malloc_statistics_t stats;
    malloc_zone_statistics(NULL, &stats);
    printf("done\n");
    return 0;
}
