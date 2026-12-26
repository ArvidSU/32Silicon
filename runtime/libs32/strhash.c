#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strhash.h>

static unsigned bucket_for(const hash_table *table, const char *key)
{
    unsigned hash = 0;
    while (*key) hash ^= hash << 1 ^ (unsigned char)*key++;
    return hash % (unsigned)table->size;
}

hash_table *hash_create(int size)
{
    hash_table *table = malloc(sizeof(*table));
    if (!table) return 0;
    table->size = size;
    table->buckets = calloc((size_t)size, sizeof(hash_node *));
    if (table->buckets) return table;
    free(table);
    return 0;
}

void *hash_search(hash_table *table, char *key, void *datum, void (*replace)(void *))
{
    hash_node **bucket = &table->buckets[bucket_for(table, key)];
    for (hash_node *node = *bucket; node; node = node->next) {
        if (strcmp(node->key, key)) continue;
        if (!replace) return node->data;
        replace(node->data);
        node->data = datum;
        return 0;
    }
    if (!datum) return 0;
    hash_node *node = malloc(sizeof(*node));
    if (!node) return 0;
    node->key = strdup(key);
    node->data = datum;
    node->next = *bucket;
    return *bucket = node;
}

void hash_destroy(hash_table *table, char *key, void (*nuke)(char *, void *))
{
    hash_node **link = &table->buckets[bucket_for(table, key)];
    while (*link && strcmp((*link)->key, key)) link = &(*link)->next;
    hash_node *node = *link;
    if (!node) return;
    *link = node->next;
    if (nuke) nuke(node->key, node->data);
    free(node->key);
    free(node);
}

void hash_traverse(hash_table *table, int (*visit)(char *, void *, void *), void *arg)
{
    for (int k = 0; k < table->size; ++k)
        for (hash_node *node = table->buckets[k], *next; node; node = next) {
            next = node->next;
            if (!visit(node->key, node->data, arg)) return;
        }
}

void hash_purge(hash_table *table, void (*purge)(char *, void *))
{
    for (int k = 0; k < table->size; ++k)
        for (hash_node *node = table->buckets[k], *next; node; node = next) {
            next = node->next;
            if (purge) purge(node->key, node->data);
            free(node->key);
            free(node);
        }
    free(table->buckets);
    free(table);
}

void hash_stats(hash_table *table, int verbose)
{
    int all = 0, used = 0, longest = 0, times = 0;
    for (int k = 0; k < table->size; ++k) {
        int count = 0;
        if (verbose && table->buckets[k]) printf("bucket %2d: ", k);
        for (hash_node *node = table->buckets[k]; node; node = node->next, ++count)
            if (verbose) printf(" %s", node->key);
        if (verbose && count) printf(" (%d)\n", count);
        if (count > longest) longest = count, times = 0;
        times += count == longest;
        used += count > 0;
        all += count;
    }
    printf("\n%d elements in storage.\n", all);
    if (!all) return;
    printf("%d of %d (%.2f%%) buckets are in use\n", used, table->size, 100.0 * used / table->size);
    printf("the maximum number of elements in a bucket is %d (%d times)\n", longest, times);
    printf("average per bucket is %f\n", (double)all / used);
    printf("optimal would be %f\n", all > table->size ? (double)all / table->size : 1.0);
}
