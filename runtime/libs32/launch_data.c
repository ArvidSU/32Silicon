#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { DICTIONARY = 1, ARRAY, DESCRIPTOR, INTEGER, REAL, BOOLEAN, STRING, OPAQUE, ERROR, PORT };

/* src/bridge/launch.c reads and writes the same layout; a dictionary holds its keys and values in turn */
typedef struct launch_data {
    uint32_t type;
    uint32_t count;
    union {
        struct launch_data **items;
        char *bytes;
        long long integer;
        double real;
        int number;
    };
} *launch_data_t;

launch_data_t launch_data_alloc(int type)
{
    launch_data_t d = calloc(1, sizeof(*d));
    if (d) d->type = (uint32_t)type;
    return d;
}

int launch_data_get_type(launch_data_t d) { return (int)d->type; }

void launch_data_free(launch_data_t d)
{
    if (!d) return;
    if (d->type == DICTIONARY || d->type == ARRAY) {
        for (uint32_t k = 0; k < d->count; ++k) launch_data_free(d->items[k]);
        free(d->items);
    }
    if (d->type == STRING || d->type == OPAQUE) free(d->bytes);
    free(d);
}

#define SIMPLE(name, kind, ctype, field)                                    \
    bool launch_data_set_##name(launch_data_t d, ctype value)               \
    {                                                                       \
        d->field = value;                                                   \
        return true;                                                        \
    }                                                                       \
    ctype launch_data_get_##name(launch_data_t d) { return (ctype)d->field; } \
    launch_data_t launch_data_new_##name(ctype value)                       \
    {                                                                       \
        launch_data_t d = launch_data_alloc(kind);                          \
        if (d) d->field = value;                                            \
        return d;                                                           \
    }

SIMPLE(fd, DESCRIPTOR, int, number)
SIMPLE(machport, PORT, uint32_t, number)
SIMPLE(errno, ERROR, int, number)
SIMPLE(integer, INTEGER, long long, integer)
SIMPLE(real, REAL, double, real)
SIMPLE(bool, BOOLEAN, bool, number)

bool launch_data_set_opaque(launch_data_t d, const void *bytes, size_t size)
{
    char *copy = malloc(size + 1);
    if (!copy) return false;
    memcpy(copy, bytes, size);
    copy[size] = 0;
    free(d->bytes);
    d->bytes = copy;
    d->count = (uint32_t)size;
    return true;
}

static launch_data_t with_bytes(int type, const void *bytes, size_t size)
{
    launch_data_t d = launch_data_alloc(type);
    if (!d || launch_data_set_opaque(d, bytes, size)) return d;
    free(d);
    return 0;
}

bool launch_data_set_string(launch_data_t d, const char *text) { return launch_data_set_opaque(d, text, strlen(text)); }
launch_data_t launch_data_new_string(const char *text) { return with_bytes(STRING, text, strlen(text)); }
launch_data_t launch_data_new_opaque(const void *bytes, size_t size) { return with_bytes(OPAQUE, bytes, size); }
const char *launch_data_get_string(launch_data_t d) { return d->type == STRING ? d->bytes : 0; }
void *launch_data_get_opaque(launch_data_t d) { return d->type == OPAQUE ? d->bytes : 0; }
size_t launch_data_get_opaque_size(launch_data_t d) { return d->type == OPAQUE ? d->count : 0; }

static bool resize(launch_data_t d, uint32_t count)
{
    launch_data_t *items = realloc(d->items, (count + 1) * sizeof(*items));
    if (!items) return false;
    for (uint32_t k = d->count; k < count; ++k) items[k] = 0;
    d->items = items;
    d->count = count;
    return true;
}

size_t launch_data_array_get_count(launch_data_t d) { return d->type == ARRAY ? d->count : 0; }
launch_data_t launch_data_array_get_index(launch_data_t d, size_t index) { return d->type == ARRAY && index < d->count ? d->items[index] : 0; }

bool launch_data_array_set_index(launch_data_t d, launch_data_t item, size_t index)
{
    if (index >= d->count && !resize(d, (uint32_t)index + 1)) return false;
    if (d->items[index] != item) launch_data_free(d->items[index]);
    d->items[index] = item;
    return true;
}

size_t launch_data_dict_get_count(launch_data_t d) { return d->type == DICTIONARY ? d->count / 2 : 0; }

static uint32_t key_at(launch_data_t d, const char *key)
{
    uint32_t k = 0;
    while (d->type == DICTIONARY && k < d->count && strcasecmp(d->items[k]->bytes, key)) k += 2;
    return d->type == DICTIONARY ? k : d->count;
}

launch_data_t launch_data_dict_lookup(launch_data_t d, const char *key)
{
    uint32_t at = key_at(d, key);
    return at < d->count ? d->items[at + 1] : 0;
}

bool launch_data_dict_insert(launch_data_t d, launch_data_t item, const char *key)
{
    uint32_t at = key_at(d, key);
    launch_data_t name = launch_data_new_string(key);
    if (!name || (at == d->count && !resize(d, at + 2))) {
        launch_data_free(name);
        return false;
    }
    launch_data_free(d->items[at]);
    if (d->items[at + 1] != item) launch_data_free(d->items[at + 1]);
    d->items[at] = name;
    d->items[at + 1] = item;
    return true;
}

bool launch_data_dict_remove(launch_data_t d, const char *key)
{
    uint32_t at = key_at(d, key);
    if (at >= d->count) return false;
    launch_data_free(d->items[at]);
    launch_data_free(d->items[at + 1]);
    d->count -= 2;
    memmove(d->items + at, d->items + at + 2, (d->count - at) * sizeof(*d->items));
    return true;
}

void launch_data_dict_iterate(launch_data_t d, void (*visit)(launch_data_t, const char *, void *), void *context)
{
    if (d->type != DICTIONARY) return;
    for (uint32_t k = 0; k < d->count; k += 2) visit(d->items[k + 1], d->items[k]->bytes, context);
}

launch_data_t launch_data_copy(launch_data_t d)
{
    if (!d) return 0;
    if (d->type == STRING || d->type == OPAQUE) return d->bytes ? with_bytes((int)d->type, d->bytes, d->count) : launch_data_alloc((int)d->type);
    launch_data_t copy = launch_data_alloc((int)d->type);
    if (!copy) return 0;
    if (d->type != DICTIONARY && d->type != ARRAY) {
        *copy = *d;
        return copy;
    }
    if (resize(copy, d->count))
        for (uint32_t k = 0; k < d->count; ++k) copy->items[k] = launch_data_copy(d->items[k]);
    return copy;
}
