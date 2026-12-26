// sdk: 10.6
#include <cache.h>
#include <cache_callbacks.h>
#include <db.h>
#include <errno.h>
#include <fcntl.h>
#include <mpool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strhash.h>
#include <unistd.h>

void hash_stats(hash_table *, int);

static void replaced(void *d) { printf("  replaced %s\n", (char *)d); }
static void nuked(char *k, void *d) { printf("  nuked %s %s\n", k, (char *)d); }
static int visit(char *k, void *d, void *arg)
{
    printf("  %s %s %s\n", k, (char *)d, (char *)arg);
    return strcmp(k, "stop") != 0;
}

static uintptr_t own_hash(void *key, void *user) { return *(unsigned char *)key % 3 + (user != 0); }
static bool own_equal(void *a, void *b, void *user) { return !strcmp(a, b); }
static void own_key(void *in, void **out, void *user)
{
    *out = strdup(in);
    printf("  keep key %s %s\n", (char *)in, (char *)user);
}
static void own_key_gone(void *key, void *user)
{
    printf("  key gone %s\n", (char *)key);
    free(key);
}
static void own_value(void *value, void *user) { printf("  keep value %s\n", (char *)value); }
static void own_value_gone(void *value, void *user) { printf("  value gone %s\n", (char *)value); }
static int purged;
static bool own_wanted(void *value, void *user)
{
    if (purged) {
        printf("  purged %s\n", (char *)value);
        return false;
    }
    printf("  wanted %s\n", (char *)value);
    return true;
}
static void own_idle(void *value, void *user) { printf("  idle %s\n", (char *)value); }

static void page_in(void *cookie, pgno_t number, void *page) { printf("  in %s %d %c\n", (char *)cookie, (int)number, *(char *)page); }
static void page_out(void *cookie, pgno_t number, void *page) { printf("  out %s %d %c\n", (char *)cookie, (int)number, *(char *)page); }

int main(void)
{
    char *more[] = {"beta", "gamma", "delta", "stop", "epsilon", "z", "a", "longer than the others", "\xe9t\xe9", "one that is so long that nothing of its beginning can be left in thirty-two bits", "alpha"};
    hash_table *t = hash_create(97);
    printf("size %d\n", t->size);
    char *first = hash_search(t, "alpha", "one", 0);
    printf("added %s\n", !first ? "nothing" : first == (char *)t->buckets[46]->data ? "its data" : first == (char *)t->buckets[46] ? "its node" : "another thing");
    char *kept = hash_search(t, "alpha", "two", 0);
    printf("kept %s\n", kept);
    kept = hash_search(t, "alpha", "three", replaced);
    printf("now %d\n", kept != 0);
    kept = hash_search(t, "alpha", 0, 0);
    printf("found %s\n", kept);
    kept = hash_search(t, "alpha", 0, replaced);
    printf("no new data %d %d\n", kept != 0, t->buckets[46]->data != 0);
    kept = hash_search(t, "alpha", "three", replaced);
    printf("own copy of the key %d\n", t->buckets[46]->key != more[10]);
    kept = hash_search(t, "beta", 0, 0);
    printf("missing %d\n", kept != 0);
    for (int k = 0; k < 10; ++k) hash_search(t, more[k], "x", 0);
    for (int k = 0; k < t->size; ++k)
        for (hash_node *n = t->buckets[k]; n; n = n->next) printf(" %d:%s", k, n->key);
    printf("\n");
    hash_traverse(t, visit, "passed");
    hash_stats(t, 0);
    hash_stats(t, 1);
    hash_destroy(t, "beta", nuked);
    hash_destroy(t, "beta", nuked);
    hash_purge(t, nuked);
    t = hash_create(1);
    for (int k = 0; k < 4; ++k) hash_search(t, more[k], "y", 0);
    hash_traverse(t, visit, "chain");
    hash_stats(t, 1);
    t = hash_create(3);
    hash_stats(t, 1);
    for (int k = 0; k < 7; ++k) hash_search(t, more[k], "y", 0);
    hash_stats(t, 1);
    t = hash_create(120);
    for (int k = 0; k < 130; ++k) {
        char name[8];
        snprintf(name, sizeof(name), "%c%d", 'a' + k % 5, k);
        hash_search(t, name, "y", 0);
    }
    hash_stats(t, 0);

    cache_attributes_t attributes;
    memset(&attributes, 0, sizeof(attributes));
    attributes.version = CACHE_ATTRIBUTES_VERSION_2;
    attributes.key_hash_cb = own_hash;
    attributes.key_is_equal_cb = own_equal;
    attributes.key_retain_cb = own_key;
    attributes.key_release_cb = own_key_gone;
    attributes.value_retain_cb = own_value;
    attributes.value_release_cb = own_value_gone;
    attributes.value_make_nonpurgeable_cb = own_wanted;
    attributes.value_make_purgeable_cb = own_idle;
    attributes.user_data = "user";
    cache_t *cache = 0;
    int r = cache_create("com.example.cache", &attributes, &cache);
    printf("create %d %d\n", r, cache != 0);
    r = cache_set_and_retain(cache, "one", "1", 10);
    printf("set %d\n", r);
    void *value = 0;
    r = cache_get_and_retain(cache, "one", &value);
    printf("get %d %s\n", r, (char *)value);
    r = cache_release_value(cache, value);
    printf("release %d\n", r);
    r = cache_release_value(cache, value);
    printf("release %d\n", r);
    r = cache_get_and_retain(cache, "one", &value);
    printf("get %d %s\n", r, (char *)value);
    r = cache_set_and_retain(cache, "one", "uno", 10);
    printf("set again %d\n", r);
    r = cache_release_value(cache, value);
    printf("release the old one %d\n", r);
    char *both = "both";
    r = cache_set_and_retain(cache, "two", both, 1);
    printf("set %d\n", r);
    r = cache_set_and_retain(cache, "four", both, 1);
    printf("the same value %d\n", r);
    r = cache_get_and_retain(cache, "three", &value);
    printf("missing %d\n", r);
    r = cache_remove(cache, "three");
    printf("remove missing %d\n", r);
    r = cache_remove(cache, "two");
    printf("remove %d\n", r);
    r = cache_release_value(cache, both);
    printf("release %d\n", r);
    r = cache_release_value(cache, both);
    printf("release %d\n", r);
    r = cache_destroy(cache);
    printf("destroy in use %d\n", r);
    r = cache_get_and_retain(cache, "one", &value);
    printf("after %d\n", r);
    r = cache_create("com.example.second", &attributes, &cache);
    char *ones = "ones", *twos = "twos";
    cache_set_and_retain(cache, "a", ones, 1);
    cache_set_and_retain(cache, "b", twos, 1);
    cache_release_value(cache, ones);
    cache_release_value(cache, twos);
    r = cache_set_and_retain(cache, "a", ones, 1);
    printf("the same again %d\n", r);
    cache_release_value(cache, ones);
    r = cache_set_and_retain(cache, "a", twos, 1);
    printf("another key's value %d\n", r);
    cache_release_value(cache, twos);
    r = cache_remove(cache, "a");
    purged = 1;
    r = cache_get_and_retain(cache, "b", &value);
    printf("purged %d\n", r);
    r = cache_get_and_retain(cache, "b", &value);
    printf("again %d\n", r);
    purged = 0;
    r = cache_release_value(cache, "unknown");
    printf("release unknown %d\n", r);
    r = cache_remove_all(cache);
    printf("remove all %d\n", r);
    r = cache_set_and_retain(cache, "none", 0, 1);
    printf("null value %d\n", r);
    value = "?";
    r = cache_get_and_retain(cache, "none", &value);
    printf("get null %d %d\n", r, value == 0);
    r = cache_destroy(cache);
    printf("destroy %d\n", r);
    attributes.version = 7;
    r = cache_create("com.example.wrong", &attributes, &cache);
    printf("wrong version %d\n", r);
    attributes.version = CACHE_ATTRIBUTES_VERSION_1;
    r = cache_create("com.example.first", &attributes, &cache);
    r = cache_set_and_retain(cache, "k", ones, 1);
    r = cache_release_value(cache, ones);
    r = cache_destroy(cache);
    printf("version 1 %d\n", r);
    memset(&attributes, 0, sizeof(attributes));
    attributes.version = CACHE_ATTRIBUTES_VERSION_1;
    attributes.key_hash_cb = cache_key_hash_cb_cstring;
    attributes.key_is_equal_cb = cache_key_is_equal_cb_cstring;
    r = cache_create("com.example.plain", &attributes, &cache);
    r = cache_set_and_retain(cache, strdup("word"), malloc(100), 100);
    r = cache_get_and_retain(cache, "word", &value);
    printf("plain %d", r);
    cache_release_value(cache, value);
    cache_release_value(cache, value);
    r = cache_remove_all(cache);
    printf(" remove all %d", r);
    r = cache_destroy(cache);
    printf(" destroy %d\n", r);
    char copy[] = "word";
    printf("text keys %d %d %d\n", cache_key_is_equal_cb_cstring("word", copy, 0), cache_key_is_equal_cb_cstring("word", "work", 0),
           cache_key_hash_cb_cstring("word", 0) == cache_key_hash_cb_cstring(copy, 0));
    printf("integer keys %d %d %d\n", cache_key_is_equal_cb_integer((void *)5, (void *)5, 0), cache_key_is_equal_cb_integer((void *)5, (void *)6, 0),
           cache_key_hash_cb_integer((void *)5, 0) == cache_key_hash_cb_integer((void *)5, 0));
    printf("bytes %d\n", cache_hash_byte_string("words", 4) == cache_hash_byte_string("word!", 4));
    cache_release_cb_free(malloc(10), 0);
    void *block = valloc(8192);
    memset(block, 7, 8192);
    cache_value_make_purgeable_cb(block, 0);
    printf("purgeable %d", cache_value_make_nonpurgeable_cb(block, 0));
    printf(" %d\n", *(char *)block);

    char folder[1024];
    snprintf(folder, sizeof(folder), "%s/s32-pages-XXXXXX", getenv("TMPDIR"));
    if (!mkdtemp(folder) || chdir(folder)) return 1;
    int fd = open("pages", O_CREAT | O_RDWR, 0644);
    char page[512];
    for (int k = 0; k < 4; ++k) memset(page, 'a' + k, sizeof(page)), write(fd, page, sizeof(page));
    MPOOL *pool = mpool_open(0, fd, 512, 2);
    printf("pool %d pages %d of %d most %d fd %d\n", pool != 0, (int)pool->npages, (int)pool->pagesize, (int)pool->maxcache, pool->fd == fd);
    mpool_filter(pool, page_in, page_out, "cookie");
    char *p = mpool_get(pool, 2, 0);
    printf("page %c\n", p[511]);
    p[0] = 'X';
    r = mpool_put(pool, p, MPOOL_DIRTY);
    printf("put %d\n", r);
    char *again = mpool_get(pool, 2, 0);
    printf("cached %c %d\n", again[0], again == p);
    mpool_put(pool, again, 0);
    char *held[4];
    for (int k = 0; k < 4; ++k) held[k] = mpool_get(pool, (pgno_t)k, 0);
    printf("held pages %d\n", (int)pool->curcache);
    for (int k = 0; k < 4; ++k) mpool_put(pool, held[k], 0);
    for (int k = 0; k < 4; ++k) {
        p = mpool_get(pool, (pgno_t)k, 0);
        mpool_put(pool, p, 0);
    }
    printf("cached pages %d\n", (int)pool->curcache);
    pgno_t number = 0;
    p = mpool_new(pool, &number);
    memset(p, 'n', 512);
    printf("new %d pages %d\n", (int)number, (int)pool->npages);
    mpool_put(pool, p, MPOOL_DIRTY);
    errno = 0;
    p = mpool_get(pool, 40, 0);
    printf("beyond %d %d\n", p != 0, errno);
    r = mpool_sync(pool);
    printf("sync %d\n", r);
    r = mpool_close(pool);
    printf("close %d\n", r);
    char all[4096];
    int n = (int)pread(fd, all, sizeof(all), 0);
    printf("file %d %c%c%c %c\n", n, all[0], all[1024], all[1025], all[2048]);
    int ends[2];
    pipe(ends);
    errno = 0;
    pool = mpool_open(0, ends[0], 512, 2);
    printf("pipe %d %d\n", pool != 0, errno);
    return 0;
}
