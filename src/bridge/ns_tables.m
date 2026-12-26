#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <pthread.h>

#include "objc_internal.h"
#include "handles.h"
#include "../log.h"

enum kind { K_POINTER, K_OBJECT, K_WEAK_OBJECT, K_IDENTITY, K_OWNED_POINTER, K_STRUCT, K_CUSTOM };
enum { F_HASH, F_EQUAL, F_RETAIN, F_RELEASE, F_DESCRIBE, F_COUNT };

struct side {
    enum kind kind;
    uint32_t slot, marker;
};

struct table_info {
    int map;
    struct side key, value;
};

/* A plain value is held as SLOT << 32 | VALUE: never NULL, and it names the callbacks to use with it. */
struct callbacks {
    uint32_t functions[F_COUNT];
};

enum { SLOTS = 4096 };
static struct callbacks slots[SLOTS];
static uint32_t slot_count = 1;
static pthread_mutex_t slot_lock = PTHREAD_MUTEX_INITIALIZER;
static __thread uint32_t table_now;
static __thread int moving;

static const char info_key = 0;

static int is_object(const struct side *s) { return s->kind == K_OBJECT || s->kind == K_WEAK_OBJECT || s->kind == K_IDENTITY; }

static const void *to_host(const struct side *s, uint32_t value)
{
    if (is_object(s)) return objc_from_guest(value);
    return (const void *)(uintptr_t)((uint64_t)s->slot << 32 | value);
}

static uint32_t to_guest(const struct side *s, const void *p)
{
    if (!p) return 0;
    return is_object(s) ? objc_to_guest((id)p) : (uint32_t)(uintptr_t)p;
}

static uint32_t function_of(const void *item, int which) { return slots[(uintptr_t)item >> 32].functions[which]; }

static uint32_t call(uint32_t function, const void *a, const void *b, int count)
{
    const uint32_t args[] = {table_now, (uint32_t)(uintptr_t)a, (uint32_t)(uintptr_t)b};
    uint32_t table = table_now;
    uint32_t result = (uint32_t)cpu_call(function, args, count);
    table_now = table;
    return result;
}

static NSUInteger item_hash(const void *item, NSUInteger (*size)(const void *))
{
    uint32_t f = function_of(item, F_HASH);
    return f ? call(f, item, NULL, 2) : (uint32_t)(uintptr_t)item >> 2;
}

static BOOL item_equal(const void *a, const void *b, NSUInteger (*size)(const void *))
{
    uint32_t f = function_of(a, F_EQUAL);
    return a == b || (f && (call(f, a, b, 3) & 0xff));
}

static void *item_acquire(const void *item, NSUInteger (*size)(const void *), BOOL copy)
{
    uint32_t f = moving ? 0 : function_of(item, F_RETAIN);
    if (f) call(f, item, NULL, 2);
    return (void *)item;
}

static void item_relinquish(const void *item, NSUInteger (*size)(const void *))
{
    uint32_t f = item && !moving ? function_of(item, F_RELEASE) : 0;
    if (f) call(f, item, NULL, 2);
}

/* A newer macOS keeps the replaced item's reference, so replacing is done by hand: the new one is
   retained before the old one is released, as they may be the same. */
static void hold(const struct side *s, const void *old, const void *item)
{
    if (is_object(s)) [(id)item retain], [(id)old retain];
    else item_acquire(item, NULL, NO);
}

static void let_go(const struct side *s, const void *old, const void *item)
{
    if (is_object(s)) [(id)item release], [(id)old release];
    else item_relinquish(old, NULL);
}

static void refuse(NSString *why) { [NSException raise:NSInvalidArgumentException format:@"*** %@", why]; }

static void map_insert(NSMapTable *t, const struct table_info *info, const void *key, const void *value)
{
    void *old_key, *old_value;
    if (!NSMapMember(t, key, &old_key, &old_value)) {
        NSMapInsertKnownAbsent(t, key, value);
        return;
    }
    hold(&info->key, old_key, key);
    hold(&info->value, old_value, value);
    ++moving;
    NSMapRemove(t, old_key);
    NSMapInsertKnownAbsent(t, key, value);
    --moving;
    let_go(&info->key, old_key, key);
    let_go(&info->value, old_value, value);
}

static void hash_insert(NSHashTable *t, const struct table_info *info, const void *item)
{
    void *old = NSHashGet(t, item);
    if (!old) {
        NSHashInsertKnownAbsent(t, item);
        return;
    }
    hold(&info->key, old, item);
    ++moving;
    NSHashRemove(t, old);
    NSHashInsertKnownAbsent(t, item);
    --moving;
    let_go(&info->key, old, item);
}

static NSString *item_describe(const void *item)
{
    uint32_t f = function_of(item, F_DESCRIBE);
    NSString *text = f ? objc_from_guest(call(f, item, NULL, 2)) : nil;
    return text ? text : [NSString stringWithFormat:@"0x%x", (uint32_t)(uintptr_t)item];
}

static NSPointerFunctions *functions_for(const struct side *s)
{
    switch (s->kind) {
    case K_OBJECT: return [NSPointerFunctions pointerFunctionsWithOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPersonality];
    case K_WEAK_OBJECT: return [NSPointerFunctions pointerFunctionsWithOptions:NSPointerFunctionsOpaqueMemory | NSPointerFunctionsObjectPersonality];
    case K_IDENTITY: return [NSPointerFunctions pointerFunctionsWithOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPointerPersonality];
    default: break;
    }
    NSPointerFunctions *f = [NSPointerFunctions pointerFunctionsWithOptions:NSPointerFunctionsOpaqueMemory | NSPointerFunctionsOpaquePersonality];
    f.hashFunction = item_hash;
    f.isEqualFunction = item_equal;
    f.acquireFunction = item_acquire;
    f.relinquishFunction = item_relinquish;
    f.descriptionFunction = item_describe;
    return f;
}

static uint32_t standard[K_CUSTOM][F_COUNT];

static uint32_t slot_for(const uint32_t functions[F_COUNT])
{
    pthread_mutex_lock(&slot_lock);
    uint32_t k = 1;
    while (k < slot_count && memcmp(slots[k].functions, functions, sizeof(slots[k].functions))) ++k;
    if (k == slot_count) {
        if (k == SLOTS) s32_fatal("too many distinct callbacks for hash and map tables");
        memcpy(slots[k].functions, functions, sizeof(slots[k].functions));
        ++slot_count;
    }
    pthread_mutex_unlock(&slot_lock);
    return k;
}

static struct side side_of(const uint32_t functions[F_COUNT], int value, uint32_t marker)
{
    struct side s = {K_CUSTOM, 0, marker};
    for (int k = K_OBJECT; k <= K_IDENTITY; ++k)
        if (standard[k][F_RETAIN] == functions[F_RETAIN] && standard[k][F_DESCRIBE] == functions[F_DESCRIBE] &&
            standard[k][F_RELEASE] == functions[F_RELEASE] && functions[F_DESCRIBE] &&
            (value ? k != K_IDENTITY : standard[k][F_HASH] == functions[F_HASH] && standard[k][F_EQUAL] == functions[F_EQUAL])) {
            s.kind = k;
            return s;
        }
    s.slot = slot_for(functions);
    return s;
}

static uint32_t adopt(id table, const struct table_info *info)
{
    struct table_info *copy = malloc(sizeof(*copy));
    *copy = *info;
    objc_setAssociatedObject(table, &info_key, [NSData dataWithBytesNoCopy:copy length:sizeof(*copy) freeWhenDone:YES], OBJC_ASSOCIATION_RETAIN);
    return objc_to_guest(table);
}

static uint32_t new_map(const struct table_info *info)
{
    return adopt([[NSMapTable alloc] initWithKeyPointerFunctions:functions_for(&info->key) valuePointerFunctions:functions_for(&info->value) capacity:0], info);
}

static uint32_t new_hash(const struct table_info *info)
{
    return adopt([[NSHashTable alloc] initWithPointerFunctions:functions_for(&info->key) capacity:0], info);
}

/* tables the program made as objects hold objects */
static id table_at(uint32_t guest, int map, const struct table_info **info)
{
    static const struct table_info objects[2] = {{0, {K_OBJECT, 0, 0}, {K_OBJECT, 0, 0}}, {1, {K_OBJECT, 0, 0}, {K_OBJECT, 0, 0}}};
    id table = guest ? objc_from_guest(guest) : nil;
    if (![table isKindOfClass:map ? [NSMapTable class] : [NSHashTable class]]) return nil;
    NSData *data = objc_getAssociatedObject(table, &info_key);
    *info = data ? [data bytes] : &objects[map];
    table_now = guest;
    return table;
}

#define MAP(i) const struct table_info *info = NULL; NSMapTable *t = table_at(A(c, i), 1, &info)
#define HASH(i) const struct table_info *info = NULL; NSHashTable *t = table_at(A(c, i), 0, &info)

static void guarded(struct gcall *c, void (^body)(void))
{
    id exception = nil;
    @try {
        body();
    } @catch (id e) {
        exception = e;
    }
    if (exception) objc_throw_to_guest(c, exception);
}

BRIDGE(b_NSCreateMapTable)
{
    const uint32_t key[] = {A(c, 0), A(c, 1), A(c, 2), A(c, 3), A(c, 4)}, value[] = {0, 0, A(c, 6), A(c, 7), A(c, 8)};
    struct table_info info = {1, side_of(key, 0, A(c, 5)), side_of(value, 1, 0)};
    R32(c, new_map(&info));
}

BRIDGE(b_NSCreateHashTable)
{
    const uint32_t functions[] = {A(c, 0), A(c, 1), A(c, 2), A(c, 3), A(c, 4)};
    struct table_info info = {0, side_of(functions, 0, 0), {0}};
    R32(c, new_hash(&info));
}

BRIDGE(b_NSFreeMapTable)
{
    MAP(0);
    [t release];
}

BRIDGE(b_NSFreeHashTable)
{
    HASH(0);
    [t release];
}

BRIDGE(b_NSResetMapTable)
{
    MAP(0);
    [t removeAllObjects];
}

BRIDGE(b_NSResetHashTable)
{
    HASH(0);
    [t removeAllObjects];
}

BRIDGE(b_NSCountMapTable)
{
    MAP(0);
    R32(c, (uint32_t)[t count]);
}

BRIDGE(b_NSCountHashTable)
{
    HASH(0);
    R32(c, (uint32_t)[t count]);
}

static const void *checked_key(const struct side *key, uint32_t value)
{
    const void *host = to_host(key, value);
    if (!host || (!is_object(key) && value == key->marker)) refuse(@"NSMapInsert(): attempt to insert notAKeyMarker");
    return host;
}

BRIDGE(b_NSMapGet)
{
    MAP(0);
    const void *key = t ? to_host(&info->key, A(c, 1)) : NULL;
    R32(c, key ? to_guest(&info->value, NSMapGet(t, key)) : 0);
}

BRIDGE(b_NSMapMember)
{
    MAP(0);
    const void *key = t ? to_host(&info->key, A(c, 1)) : NULL;
    void *original = NULL, *value = NULL;
    BOOL found = key && NSMapMember(t, key, &original, &value);
    if (found && A(c, 2)) gw32(A(c, 2), to_guest(&info->key, original));
    if (found && A(c, 3)) gw32(A(c, 3), to_guest(&info->value, value));
    R32(c, found);
}

BRIDGE(b_NSMapInsert)
{
    MAP(0);
    if (!t) return;
    guarded(c, ^{
        map_insert(t, info, checked_key(&info->key, A(c, 1)), to_host(&info->value, A(c, 2)));
    });
}

BRIDGE(b_NSMapInsertKnownAbsent)
{
    MAP(0);
    if (!t) return;
    guarded(c, ^{
        const void *key = checked_key(&info->key, A(c, 1));
        if (NSMapMember(t, key, NULL, NULL)) refuse(@"NSMapInsertKnownAbsent(): item already in table");
        NSMapInsertKnownAbsent(t, key, to_host(&info->value, A(c, 2)));
    });
}

BRIDGE(b_NSMapInsertIfAbsent)
{
    MAP(0);
    R32(c, 0);
    if (!t) return;
    guarded(c, ^{
        const void *key = checked_key(&info->key, A(c, 1));
        void *old = NULL;
        if (NSMapMember(t, key, NULL, &old)) R32(c, to_guest(&info->value, old));
        else NSMapInsertKnownAbsent(t, key, to_host(&info->value, A(c, 2)));
    });
}

BRIDGE(b_NSMapRemove)
{
    MAP(0);
    const void *key = t ? to_host(&info->key, A(c, 1)) : NULL;
    if (key) NSMapRemove(t, key);
}

BRIDGE(b_NSCopyMapTableWithZone)
{
    MAP(0);
    R32(c, 0);
    if (!t) return;
    uint32_t copy = new_map(info);
    NSMapTable *n = objc_from_guest(copy);
    NSMapEnumerator e = NSEnumerateMapTable(t);
    void *key, *value;
    table_now = copy;
    while (NSNextMapEnumeratorPair(&e, &key, &value)) NSMapInsertKnownAbsent(n, key, value);
    NSEndMapTableEnumeration(&e);
    R32(c, copy);
}

BRIDGE(b_NSCopyHashTableWithZone)
{
    HASH(0);
    R32(c, 0);
    if (!t) return;
    uint32_t copy = new_hash(info);
    NSHashTable *n = objc_from_guest(copy);
    NSHashEnumerator e = NSEnumerateHashTable(t);
    void *item;
    table_now = copy;
    while ((item = NSNextHashEnumeratorItem(&e))) NSHashInsertKnownAbsent(n, item);
    NSEndHashTableEnumeration(&e);
    R32(c, copy);
}

BRIDGE(b_NSAllMapTableKeys)
{
    MAP(0);
    R32(c, objc_to_guest(t && is_object(&info->key) ? NSAllMapTableKeys(t) : [NSArray array]));
}

BRIDGE(b_NSAllMapTableValues)
{
    MAP(0);
    R32(c, objc_to_guest(t && is_object(&info->value) ? NSAllMapTableValues(t) : [NSArray array]));
}

BRIDGE(b_NSAllHashTableObjects)
{
    HASH(0);
    R32(c, objc_to_guest(t && is_object(&info->key) ? [t allObjects] : [NSArray array]));
}

BRIDGE(b_NSStringFromMapTable)
{
    MAP(0);
    R32(c, objc_to_guest(t ? NSStringFromMapTable(t) : @""));
}

BRIDGE(b_NSStringFromHashTable)
{
    HASH(0);
    R32(c, objc_to_guest(t ? NSStringFromHashTable(t) : @""));
}

struct snapshot {
    uint32_t count;
    uint32_t items[];
};

static NSMutableDictionary *snapshots;

static void begin(struct gcall *c, NSUInteger count, int width, void (^fill)(uint32_t *items))
{
    static uint32_t last;
    struct snapshot *s = calloc(1, sizeof(*s) + count * width * sizeof(uint32_t));
    s->count = (uint32_t)count;
    fill(s->items);
    uint32_t out = A(c, 0), number;
    @synchronized([NSMapTable class]) {
        if (!snapshots) snapshots = [[NSMutableDictionary alloc] init];
        number = ++last;
        [snapshots setObject:[NSData dataWithBytesNoCopy:s length:sizeof(*s) freeWhenDone:YES] forKey:[NSNumber numberWithUnsignedInt:number]];
    }
    gw32(out, A(c, 1));
    gw32(out + 4, 0);
    gw32(out + 8, number);
    R32(c, out);
    c->pop = 4;
}

static const uint32_t *next(uint32_t enumerator, int width)
{
    static __thread uint32_t items[2];
    if (!enumerator) return NULL;
    @synchronized([NSMapTable class]) {
        NSNumber *number = [NSNumber numberWithUnsignedInt:gr32(enumerator + 8)];
        const struct snapshot *s = [[snapshots objectForKey:number] bytes];
        uint32_t at = gr32(enumerator + 4);
        if (s && at < s->count) {
            memcpy(items, s->items + at * width, width * sizeof(uint32_t));
            gw32(enumerator + 4, at + 1);
            return items;
        }
        [snapshots removeObjectForKey:number];
    }
    return NULL;
}

BRIDGE(b_NSEnumerateMapTable)
{
    MAP(1);
    begin(c, [t count], 2, ^(uint32_t *items) {
        if (!t) return;
        NSMapEnumerator e = NSEnumerateMapTable(t);
        void *key, *value;
        for (uint32_t *p = items; NSNextMapEnumeratorPair(&e, &key, &value); p += 2) {
            p[0] = to_guest(&info->key, key);
            p[1] = to_guest(&info->value, value);
        }
        NSEndMapTableEnumeration(&e);
    });
}

BRIDGE(b_NSEnumerateHashTable)
{
    HASH(1);
    begin(c, [t count], 1, ^(uint32_t *items) {
        if (!t) return;
        NSHashEnumerator e = NSEnumerateHashTable(t);
        void *item;
        for (uint32_t *p = items; (item = NSNextHashEnumeratorItem(&e)); ++p) *p = to_guest(&info->key, item);
        NSEndHashTableEnumeration(&e);
    });
}

BRIDGE(b_NSNextMapEnumeratorPair)
{
    const uint32_t *pair = next(A(c, 0), 2);
    if (pair && A(c, 1)) gw32(A(c, 1), pair[0]);
    if (pair && A(c, 2)) gw32(A(c, 2), pair[1]);
    R32(c, pair != NULL);
}

BRIDGE(b_NSNextHashEnumeratorItem)
{
    const uint32_t *item = next(A(c, 0), 1);
    R32(c, item ? *item : 0);
}

BRIDGE(b_NSEndTableEnumeration)
{
    if (!A(c, 0)) return;
    @synchronized([NSMapTable class]) {
        [snapshots removeObjectForKey:[NSNumber numberWithUnsignedInt:gr32(A(c, 0) + 8)]];
    }
}

BRIDGE(b_NSCompareMapTables)
{
    const struct table_info *ia, *ib;
    NSMapTable *a = table_at(A(c, 0), 1, &ia), *b = table_at(A(c, 1), 1, &ib);
    BOOL same = a && b && [a count] == [b count];
    if (same) {
        NSMapEnumerator e = NSEnumerateMapTable(a);
        void *key, *value, *found, *other;
        while (same && NSNextMapEnumeratorPair(&e, &key, &value))
            same = NSMapMember(b, key, &found, &other) &&
                   (value == other || (is_object(&ia->value) && is_object(&ib->value) && [(id)value isEqual:(id)other]));
        NSEndMapTableEnumeration(&e);
    }
    R32(c, same);
}

BRIDGE(b_NSCompareHashTables)
{
    const struct table_info *ia, *ib;
    NSHashTable *a = table_at(A(c, 0), 0, &ia), *b = table_at(A(c, 1), 0, &ib);
    R32(c, a && b && NSCompareHashTables(a, b));
}

BRIDGE(b_NSHashGet)
{
    HASH(0);
    const void *item = t ? to_host(&info->key, A(c, 1)) : NULL;
    R32(c, item ? to_guest(&info->key, NSHashGet(t, item)) : 0);
}

static const void *checked_item(const struct side *side, uint32_t value)
{
    const void *host = value ? to_host(side, value) : NULL;
    if (!host) refuse(@"NSHashInsert(): attempt to insert NULL");
    return host;
}

BRIDGE(b_NSHashInsert)
{
    HASH(0);
    if (!t) return;
    guarded(c, ^{
        hash_insert(t, info, checked_item(&info->key, A(c, 1)));
    });
}

BRIDGE(b_NSHashInsertKnownAbsent)
{
    HASH(0);
    if (!t) return;
    guarded(c, ^{
        const void *item = checked_item(&info->key, A(c, 1));
        if (NSHashGet(t, item)) refuse(@"NSHashInsertKnownAbsent(): item already in table");
        NSHashInsertKnownAbsent(t, item);
    });
}

BRIDGE(b_NSHashInsertIfAbsent)
{
    HASH(0);
    R32(c, 0);
    if (!t) return;
    guarded(c, ^{
        const void *item = checked_item(&info->key, A(c, 1));
        void *old = NSHashGet(t, item);
        if (old) R32(c, to_guest(&info->key, old));
        else NSHashInsertKnownAbsent(t, item);
    });
}

BRIDGE(b_NSHashRemove)
{
    HASH(0);
    const void *item = t ? to_host(&info->key, A(c, 1)) : NULL;
    if (item) NSHashRemove(t, item);
}

BRIDGE(b_object_hash) { R32(c, (uint32_t)[objc_from_guest(A(c, 1)) hash]); }
BRIDGE(b_object_equal) { R32(c, A(c, 1) == A(c, 2) || [objc_from_guest(A(c, 1)) isEqual:objc_from_guest(A(c, 2))]); }
BRIDGE(b_object_retain) { [objc_from_guest(A(c, 1)) retain]; }
BRIDGE(b_object_release) { [objc_from_guest(A(c, 1)) release]; }
BRIDGE(b_object_describe) { R32(c, objc_to_guest([objc_from_guest(A(c, 1)) description])); }
BRIDGE(b_pointer_release) { gfree(A(c, 1)); }
BRIDGE(b_struct_hash) { R32(c, gr32(A(c, 1))); }
BRIDGE(b_struct_equal) { R32(c, gr32(A(c, 1)) == gr32(A(c, 2))); }

static void create_standard(void)
{
    uint32_t hash = bridge_callback(b_object_hash, "NSObject callbacks hash"), equal = bridge_callback(b_object_equal, "NSObject callbacks isEqual");
    uint32_t retain = bridge_callback(b_object_retain, "NSObject callbacks retain"), release = bridge_callback(b_object_release, "NSObject callbacks release");
    uint32_t describe = bridge_callback(b_object_describe, "NSObject callbacks describe"), gone = bridge_callback(b_pointer_release, "NSOwnedPointer callbacks release");
    const uint32_t all[K_CUSTOM][F_COUNT] = {
        [K_OBJECT] = {hash, equal, retain, release, describe},
        [K_WEAK_OBJECT] = {hash, equal, 0, 0, describe},
        [K_IDENTITY] = {0, 0, retain, release, describe},
        [K_OWNED_POINTER] = {0, 0, 0, gone, 0},
        [K_STRUCT] = {bridge_callback(b_struct_hash, "NSPointerToStruct callbacks hash"), bridge_callback(b_struct_equal, "NSPointerToStruct callbacks isEqual"), 0, gone, 0},
    };
    memcpy(standard, all, sizeof(standard));
}

static void write_callbacks(uint32_t a, int kind, int first)
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, create_standard);
    for (int k = first; k < F_COUNT; ++k) gw32(a + 4 * (uint32_t)(k - first), standard[kind][k]);
}

static void write_key(uint32_t a, int kind, uint32_t marker)
{
    write_callbacks(a, kind, 0);
    gw32(a + 20, marker);
}

static void init_key_pointer(uint32_t a) { write_key(a, K_POINTER, 0); }
static void init_key_pointer_or_null(uint32_t a) { write_key(a, K_POINTER, 0xffffffffu); }
static void init_key_object(uint32_t a) { write_key(a, K_OBJECT, 0); }
static void init_key_weak_object(uint32_t a) { write_key(a, K_WEAK_OBJECT, 0); }
static void init_key_owned(uint32_t a) { write_key(a, K_OWNED_POINTER, 0); }
static void init_key_integer(uint32_t a) { write_key(a, K_POINTER, 0x80000000u); }
static void init_value_pointer(uint32_t a) { write_callbacks(a, K_POINTER, F_RETAIN); }
static void init_value_object(uint32_t a) { write_callbacks(a, K_OBJECT, F_RETAIN); }
static void init_value_weak_object(uint32_t a) { write_callbacks(a, K_WEAK_OBJECT, F_RETAIN); }
static void init_value_owned(uint32_t a) { write_callbacks(a, K_OWNED_POINTER, F_RETAIN); }
static void init_hash_pointer(uint32_t a) { write_callbacks(a, K_POINTER, 0); }
static void init_hash_object(uint32_t a) { write_callbacks(a, K_OBJECT, 0); }
static void init_hash_weak_object(uint32_t a) { write_callbacks(a, K_WEAK_OBJECT, 0); }
static void init_hash_identity(uint32_t a) { write_callbacks(a, K_IDENTITY, 0); }
static void init_hash_owned(uint32_t a) { write_callbacks(a, K_OWNED_POINTER, 0); }
static void init_hash_struct(uint32_t a) { write_callbacks(a, K_STRUCT, 0); }

static const struct bridge_def defs[] = {
    BFN("_NSCreateMapTable", b_NSCreateMapTable),
    BFN("_NSCreateMapTableWithZone", b_NSCreateMapTable),
    BFN("_NSFreeMapTable", b_NSFreeMapTable),
    BFN("_NSResetMapTable", b_NSResetMapTable),
    BFN("_NSCountMapTable", b_NSCountMapTable),
    BFN("_NSMapGet", b_NSMapGet),
    BFN("_NSMapMember", b_NSMapMember),
    BFN("_NSMapInsert", b_NSMapInsert),
    BFN("_NSMapInsertKnownAbsent", b_NSMapInsertKnownAbsent),
    BFN("_NSMapInsertIfAbsent", b_NSMapInsertIfAbsent),
    BFN("_NSMapRemove", b_NSMapRemove),
    BFN("_NSCopyMapTableWithZone", b_NSCopyMapTableWithZone),
    BFN("_NSAllMapTableKeys", b_NSAllMapTableKeys),
    BFN("_NSAllMapTableValues", b_NSAllMapTableValues),
    BFN("_NSStringFromMapTable", b_NSStringFromMapTable),
    BFN("_NSEnumerateMapTable", b_NSEnumerateMapTable),
    BFN("_NSNextMapEnumeratorPair", b_NSNextMapEnumeratorPair),
    BFN("_NSEndMapTableEnumeration", b_NSEndTableEnumeration),
    BFN("_NSCompareMapTables", b_NSCompareMapTables),
    BFN("_NSCreateHashTable", b_NSCreateHashTable),
    BFN("_NSCreateHashTableWithZone", b_NSCreateHashTable),
    BFN("_NSFreeHashTable", b_NSFreeHashTable),
    BFN("_NSResetHashTable", b_NSResetHashTable),
    BFN("_NSCountHashTable", b_NSCountHashTable),
    BFN("_NSHashGet", b_NSHashGet),
    BFN("_NSHashInsert", b_NSHashInsert),
    BFN("_NSHashInsertKnownAbsent", b_NSHashInsertKnownAbsent),
    BFN("_NSHashInsertIfAbsent", b_NSHashInsertIfAbsent),
    BFN("_NSHashRemove", b_NSHashRemove),
    BFN("_NSCopyHashTableWithZone", b_NSCopyHashTableWithZone),
    BFN("_NSAllHashTableObjects", b_NSAllHashTableObjects),
    BFN("_NSStringFromHashTable", b_NSStringFromHashTable),
    BFN("_NSEnumerateHashTable", b_NSEnumerateHashTable),
    BFN("_NSNextHashEnumeratorItem", b_NSNextHashEnumeratorItem),
    BFN("_NSEndHashTableEnumeration", b_NSEndTableEnumeration),
    BFN("_NSCompareHashTables", b_NSCompareHashTables),
    BDATA("_NSNonOwnedPointerMapKeyCallBacks", 24, init_key_pointer),
    BDATA("_NSNonOwnedPointerOrNullMapKeyCallBacks", 24, init_key_pointer_or_null),
    BDATA("_NSNonRetainedObjectMapKeyCallBacks", 24, init_key_weak_object),
    BDATA("_NSObjectMapKeyCallBacks", 24, init_key_object),
    BDATA("_NSOwnedPointerMapKeyCallBacks", 24, init_key_owned),
    BDATA("_NSIntMapKeyCallBacks", 24, init_key_integer),
    BDATA("_NSIntegerMapKeyCallBacks", 24, init_key_integer),
    BDATA("_NSNonOwnedPointerMapValueCallBacks", 12, init_value_pointer),
    BDATA("_NSObjectMapValueCallBacks", 12, init_value_object),
    BDATA("_NSNonRetainedObjectMapValueCallBacks", 12, init_value_weak_object),
    BDATA("_NSOwnedPointerMapValueCallBacks", 12, init_value_owned),
    BDATA("_NSIntMapValueCallBacks", 12, init_value_pointer),
    BDATA("_NSIntegerMapValueCallBacks", 12, init_value_pointer),
    BDATA("_NSNonOwnedPointerHashCallBacks", 20, init_hash_pointer),
    BDATA("_NSNonRetainedObjectHashCallBacks", 20, init_hash_weak_object),
    BDATA("_NSObjectHashCallBacks", 20, init_hash_object),
    BDATA("_NSOwnedObjectIdentityHashCallBacks", 20, init_hash_identity),
    BDATA("_NSOwnedPointerHashCallBacks", 20, init_hash_owned),
    BDATA("_NSPointerToStructHashCallBacks", 20, init_hash_struct),
    BDATA("_NSIntHashCallBacks", 20, init_hash_pointer),
    BDATA("_NSIntegerHashCallBacks", 20, init_hash_pointer),
};

void bridge_ns_tables_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
