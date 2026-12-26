#include <cache.h>
#include <cache_callbacks.h>
#include <errno.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct cached {
    void *value;
    unsigned uses, keys;
    struct cached *next;
} cached;

typedef struct entry {
    void *key;
    uintptr_t hash;
    cached *value;
    struct entry *next, *before, *after;
} entry;

struct cache_s {
    pthread_mutex_t lock;
    cache_attributes_t attributes;
    entry **entries, *first, *last;
    cached **values;
    unsigned buckets, entry_count, value_count, used_count;
};

int malloc_make_nonpurgeable(void *);
void malloc_make_purgeable(void *);

uintptr_t cache_hash_byte_string(const char *data, size_t size)
{
    uintptr_t hash = 5381;
    while (size--) hash = hash * 33 ^ (unsigned char)*data++;
    return hash;
}

uintptr_t cache_key_hash_cb_cstring(void *key, void *user) { return cache_hash_byte_string(key, strlen(key)); }
uintptr_t cache_key_hash_cb_integer(void *key, void *user) { return (uintptr_t)key * 2654435761u >> 7; }
bool cache_key_is_equal_cb_cstring(void *a, void *b, void *user) { return a == b || !strcmp(a, b); }
bool cache_key_is_equal_cb_integer(void *a, void *b, void *user) { return a == b; }
void cache_release_cb_free(void *p, void *user) { free(p); }
void cache_value_make_purgeable_cb(void *value, void *user) { malloc_make_purgeable(value); }
bool cache_value_make_nonpurgeable_cb(void *value, void *user) { return !malloc_make_nonpurgeable(value); }

int cache_create(const char *name, const cache_attributes_t *attributes, cache_t **out)
{
    if (!name || !attributes || !out) return EINVAL;
    cache_t *cache = calloc(1, sizeof(*cache));
    if (!cache) return ENOMEM;
    memcpy(&cache->attributes, attributes, attributes->version < CACHE_ATTRIBUTES_VERSION_2 ? offsetof(cache_attributes_t, value_retain_cb) : sizeof(*attributes));
    if (!cache->attributes.key_release_cb) cache->attributes.key_release_cb = cache_release_cb_free;
    if (!cache->attributes.value_release_cb) cache->attributes.value_release_cb = cache_release_cb_free;
    cache->buckets = 64;
    cache->entries = calloc(cache->buckets, sizeof(entry *));
    cache->values = calloc(cache->buckets, sizeof(cached *));
    if (!cache->entries || !cache->values) {
        free(cache->entries);
        free(cache->values);
        free(cache);
        return ENOMEM;
    }
    pthread_mutexattr_t recursive;
    pthread_mutexattr_init(&recursive);
    pthread_mutexattr_settype(&recursive, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&cache->lock, &recursive);
    pthread_mutexattr_destroy(&recursive);
    *out = cache;
    return 0;
}

static unsigned value_bucket(const cache_t *cache, void *value) { return cache_key_hash_cb_integer(value, 0) & (cache->buckets - 1); }

static void grow(cache_t *cache)
{
    unsigned old = cache->buckets, more = old * 2;
    entry **entries = calloc(more, sizeof(entry *));
    cached **values = calloc(more, sizeof(cached *)), **before = cache->values;
    if (!entries || !values) {
        free(entries);
        free(values);
        return;
    }
    cache->buckets = more;
    for (entry *e = cache->first; e; e = e->after) {
        e->next = entries[e->hash & (more - 1)];
        entries[e->hash & (more - 1)] = e;
    }
    for (unsigned k = 0; k < old; ++k)
        for (cached *v = before[k], *next; v; v = next) {
            next = v->next;
            unsigned bucket = value_bucket(cache, v->value);
            v->next = values[bucket];
            values[bucket] = v;
        }
    free(cache->entries);
    free(before);
    cache->entries = entries;
    cache->values = values;
}

static entry *entry_find(cache_t *cache, void *key, uintptr_t *hash)
{
    const cache_attributes_t *a = &cache->attributes;
    *hash = a->key_hash_cb ? a->key_hash_cb(key, a->user_data) : cache_key_hash_cb_integer(key, 0);
    for (entry *e = cache->entries[*hash & (cache->buckets - 1)]; e; e = e->next)
        if (e->hash == *hash && (a->key_is_equal_cb ? a->key_is_equal_cb(e->key, key, a->user_data) : e->key == key)) return e;
    return 0;
}

static cached *value_find(cache_t *cache, void *value)
{
    cached *v = cache->values[value_bucket(cache, value)];
    while (v && v->value != value) v = v->next;
    return v;
}

static void value_drop(cache_t *cache, cached *v)
{
    if (v->uses || v->keys) return;
    cached **link = &cache->values[value_bucket(cache, v->value)];
    while (*link != v) link = &(*link)->next;
    *link = v->next;
    --cache->value_count;
    cache->attributes.value_release_cb(v->value, cache->attributes.user_data);
    free(v);
}

static void entry_remove(cache_t *cache, entry *e)
{
    entry **link = &cache->entries[e->hash & (cache->buckets - 1)];
    while (*link != e) link = &(*link)->next;
    *link = e->next;
    *(e->before ? &e->before->after : &cache->first) = e->after;
    *(e->after ? &e->after->before : &cache->last) = e->before;
    --cache->entry_count;
    --e->value->keys;
    value_drop(cache, e->value);
    cache->attributes.key_release_cb(e->key, cache->attributes.user_data);
    free(e);
}

static void value_use(cache_t *cache, cached *v)
{
    if (!v->uses++) ++cache->used_count;
}

int cache_set_and_retain(cache_t *cache, void *key, void *value, cache_cost_t cost)
{
    if (!cache || !key) return EINVAL;
    const cache_attributes_t *a = &cache->attributes;
    pthread_mutex_lock(&cache->lock);
    void *kept = key;
    if (a->key_retain_cb) {
        kept = 0;
        a->key_retain_cb(key, &kept, a->user_data);
    }
    if (!kept) {
        pthread_mutex_unlock(&cache->lock);
        return EINVAL;
    }
    if (cache->entry_count >= cache->buckets) grow(cache);
    uintptr_t hash;
    entry *e = entry_find(cache, kept, &hash);
    cached *v = value_find(cache, value), *old = e ? e->value : 0;
    int fresh = !v;
    if (fresh) v = calloc(1, sizeof(*v));
    entry *added = e ? 0 : calloc(1, sizeof(*added));
    if (!v || (!e && !added)) {
        if (fresh) free(v);
        free(added);
        a->key_release_cb(kept, a->user_data);
        pthread_mutex_unlock(&cache->lock);
        return ENOMEM;
    }
    if (fresh) {
        cached **bucket = &cache->values[value_bucket(cache, value)];
        v->value = value;
        v->next = *bucket;
        *bucket = v;
        ++cache->value_count;
    }
    value_use(cache, v);
    ++v->keys;
    if (e) {
        a->key_release_cb(e->key, a->user_data);
        --old->keys;
        value_drop(cache, old);
    } else {
        entry **bucket = &cache->entries[hash & (cache->buckets - 1)];
        e = added;
        e->hash = hash;
        e->next = *bucket;
        *bucket = e;
        e->before = cache->last;
        *(cache->last ? &cache->last->after : &cache->first) = e;
        cache->last = e;
        ++cache->entry_count;
    }
    e->key = kept;
    e->value = v;
    if (fresh && a->value_retain_cb) a->value_retain_cb(value, a->user_data);
    pthread_mutex_unlock(&cache->lock);
    return 0;
}

int cache_get_and_retain(cache_t *cache, void *key, void **out)
{
    if (!cache || !key || !out) return EINVAL;
    const cache_attributes_t *a = &cache->attributes;
    pthread_mutex_lock(&cache->lock);
    uintptr_t hash;
    entry *e = entry_find(cache, key, &hash);
    if (e && !e->value->uses && a->value_make_nonpurgeable_cb && !a->value_make_nonpurgeable_cb(e->value->value, a->user_data)) {
        entry_remove(cache, e);
        e = 0;
    }
    if (e) {
        value_use(cache, e->value);
        *out = e->value->value;
    }
    pthread_mutex_unlock(&cache->lock);
    return e ? 0 : ENOENT;
}

int cache_release_value(cache_t *cache, void *value)
{
    if (!cache) return EINVAL;
    const cache_attributes_t *a = &cache->attributes;
    pthread_mutex_lock(&cache->lock);
    cached *v = value_find(cache, value);
    if (v && v->uses && !--v->uses) {
        --cache->used_count;
        if (!v->keys) value_drop(cache, v);
        else if (a->value_make_purgeable_cb) a->value_make_purgeable_cb(value, a->user_data);
    }
    pthread_mutex_unlock(&cache->lock);
    return v ? 0 : ENOENT;
}

int cache_remove(cache_t *cache, void *key)
{
    if (!cache || !key) return EINVAL;
    pthread_mutex_lock(&cache->lock);
    uintptr_t hash;
    entry *e = entry_find(cache, key, &hash);
    if (e) entry_remove(cache, e);
    pthread_mutex_unlock(&cache->lock);
    return e ? 0 : ENOENT;
}

int cache_remove_all(cache_t *cache)
{
    if (!cache) return EINVAL;
    pthread_mutex_lock(&cache->lock);
    while (cache->first) entry_remove(cache, cache->first);
    pthread_mutex_unlock(&cache->lock);
    return 0;
}

int cache_destroy(cache_t *cache)
{
    int result = cache_remove_all(cache);
    if (result) return result;
    if (cache->used_count) return EAGAIN;
    pthread_mutex_destroy(&cache->lock);
    free(cache->entries);
    free(cache->values);
    free(cache);
    return 0;
}
