#include "security.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>

struct tracked {
    uint32_t guest;
    uint32_t kind;
    uint64_t extra;
};

static struct tracked *table;
static size_t capacity, used;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static size_t slot(uint32_t guest) { return (size_t)(guest * 2654435761u) & (capacity - 1); }

static void grow(void)
{
    size_t old = capacity;
    struct tracked *previous = table;
    capacity = capacity ? capacity * 2 : 256;
    table = calloc(capacity, sizeof(*table));
    used = 0;
    for (size_t k = 0; k < old; ++k) {
        if (!previous[k].guest) continue;
        size_t h = slot(previous[k].guest);
        while (table[h].guest) h = (h + 1) & (capacity - 1);
        table[h] = previous[k];
        ++used;
    }
    free(previous);
}

void sec_track(uint32_t guest, uint32_t kind, uint64_t extra)
{
    if (!guest) return;
    pthread_mutex_lock(&lock);
    if ((used + 1) * 2 > capacity) grow();
    size_t h = slot(guest);
    while (table[h].guest && table[h].guest != guest) h = (h + 1) & (capacity - 1);
    if (!table[h].guest) ++used;
    table[h] = (struct tracked){guest, kind, extra};
    pthread_mutex_unlock(&lock);
}

int sec_untrack(uint32_t guest, uint32_t kind, uint64_t *extra)
{
    if (!guest) return 0;
    pthread_mutex_lock(&lock);
    int found = 0;
    if (capacity) {
        size_t h = slot(guest);
        while (table[h].guest && table[h].guest != guest) h = (h + 1) & (capacity - 1);
        if (table[h].guest == guest && table[h].kind == kind) {
            found = 1;
            if (extra) *extra = table[h].extra;
            table[h].guest = 0;
            --used;
            for (size_t n = (h + 1) & (capacity - 1); table[n].guest; n = (n + 1) & (capacity - 1)) {
                struct tracked moved = table[n];
                table[n].guest = 0;
                size_t to = slot(moved.guest);
                while (table[to].guest) to = (to + 1) & (capacity - 1);
                table[to] = moved;
            }
        }
    }
    pthread_mutex_unlock(&lock);
    return found;
}

uint32_t sec_dup(const void *bytes, size_t size)
{
    if (!bytes) return 0;
    uint32_t g = gmalloc(size ? size : 1);
    if (g && size) memcpy(g2h(g), bytes, size);
    return g;
}

void *sec_symbol(const char *name)
{
    static void *image;
    if (!image) image = dlopen("/System/Library/Frameworks/Security.framework/Security", RTLD_LAZY | RTLD_GLOBAL);
    return image ? dlsym(image, name) : NULL;
}

void bridge_security_register(void)
{
    sec_cssm_register();
    sec_data_register();
    sec_asn1_register();
    sec_messages_register();
    sec_code_register();
    sec_objects_register();
    sec_auth_register();
    sec_keychain_register();
    sec_ssl_register();
}
