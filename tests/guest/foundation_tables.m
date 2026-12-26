// sdk: 10.6
#import <Foundation/Foundation.h>
#include <malloc/malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *S(id value) { return value ? [[value description] UTF8String] : "(null)"; }

/* which callbacks were called with this table since the last look */
static int hashed, compared, kept, dropped, told;
static const char *calls(void)
{
    static char ring[8][120];
    static int turn;
    char *out = ring[++turn & 7];
    snprintf(out, 120, "[%s%skept %d dropped %d%s]", hashed ? "hashed " : "", compared ? "compared " : "", kept, dropped, told ? " told" : "");
    hashed = compared = kept = dropped = told = 0;
    return out;
}

static NSUInteger tens(NSHashTable *t, const void *v) { ++hashed; return (NSUInteger)v / 10; }
static BOOL same_tens(NSHashTable *t, const void *a, const void *b) { ++compared; return (NSUInteger)a / 10 == (NSUInteger)b / 10; }
static void keep(NSHashTable *t, const void *v) { ++kept; }
static void drop(NSHashTable *t, void *v) { ++dropped; }
static NSString *tell(NSHashTable *t, const void *v) { ++told; return [NSString stringWithFormat:@"<%d>", (int)(long)v]; }

static int up(const void *a, const void *b) { return *(const long *)a < *(const long *)b ? -1 : *(const long *)a > *(const long *)b; }

static const char *items(NSHashTable *t)
{
    static char out[200];
    long all[50], n = 0;
    void *item;
    NSHashEnumerator e = NSEnumerateHashTable(t);
    while ((item = NSNextHashEnumeratorItem(&e))) all[n++] = (long)item;
    NSEndHashTableEnumeration(&e);
    qsort(all, n, sizeof(long), up);
    out[0] = 0;
    for (long k = 0; k < n; ++k) snprintf(out + strlen(out), 200 - strlen(out), " %ld", all[k]);
    return out;
}

static void own_hash(void)
{
    NSHashTableCallBacks own = {tens, same_tens, keep, drop, tell};
    NSHashTable *t = NSCreateHashTableWithZone(own, 0, NULL);
    NSHashInsert(t, (void *)11);
    printf("inserted %s\n", calls());
    NSHashInsertKnownAbsent(t, (void *)25);
    printf("known absent %s\n", calls());
    void *old = NSHashInsertIfAbsent(t, (void *)12), *fresh = NSHashInsertIfAbsent(t, (void *)39);
    printf("if absent %ld %ld%s %s\n", (long)old, (long)fresh, items(t), calls());
    printf("get %ld %ld %s\n", (long)NSHashGet(t, (void *)30), (long)NSHashGet(t, (void *)50), calls());
    NSHashInsert(t, (void *)14);
    printf("replaced%s %s\n", items(t), calls());
    @try {
        NSHashInsertKnownAbsent(t, (void *)26);
        printf("known absent count %d\n", (int)NSCountHashTable(t));
    } @catch (NSException *e) {
        printf("known absent %s\n", S([e name]));
    }
    calls();
    NSHashTable *copy = NSCopyHashTableWithZone(t, NULL);
    int copies = kept;
    printf("copy%s equal %d kept %d dropped %d\n", items(copy), NSCompareHashTables(t, copy), copies, dropped);
    calls();
    NSHashRemove(copy, (void *)20);
    NSHashRemove(copy, (void *)70);
    printf("removed%s equal %d %s\n", items(copy), NSCompareHashTables(t, copy), calls());
    NSResetHashTable(copy);
    printf("reset%s count %d %s\n", items(copy), (int)NSCountHashTable(copy), calls());
    NSHashInsert(copy, (void *)42);
    NSString *text = NSStringFromHashTable(copy);
    printf("description has it %d %s\n", [text rangeOfString:@"<42>"].length > 0, calls());
    NSFreeHashTable(copy);
    printf("freed %s\n", calls());
    NSHashTableCallBacks none = {NULL, NULL, NULL, NULL, NULL};
    t = NSCreateHashTable(none, 10);
    NSHashInsert(t, (void *)5);
    NSHashInsert(t, (void *)6);
    NSHashInsert(t, (void *)5);
    printf("no callbacks%s\n", items(t));
    NSFreeHashTable(t);
}

static NSUInteger text_hash(NSMapTable *t, const void *v)
{
    NSUInteger h = 5381;
    for (const char *p = v; *p; ++p) h = h * 33 + *p;
    ++hashed;
    return h;
}
static BOOL text_same(NSMapTable *t, const void *a, const void *b) { ++compared; return !strcmp(a, b); }
static void text_free(NSMapTable *t, void *v) { ++dropped; free(v); }
static void count_keep(NSMapTable *t, const void *v) { ++kept; }
static void count_drop(NSMapTable *t, void *v) { ++dropped; }

static void own_maps(void)
{
    NSMapTableKeyCallBacks words = {text_hash, text_same, NULL, text_free, NULL, NULL};
    NSMapTableValueCallBacks counted = {count_keep, count_drop, NULL};
    NSMapTable *t = NSCreateMapTable(words, counted, 0);
    NSMapInsert(t, strdup("score"), (void *)100);
    NSMapInsert(t, strdup("lives"), (void *)3);
    printf("score %ld lives %ld none %ld %s\n", (long)NSMapGet(t, "score"), (long)NSMapGet(t, "lives"), (long)NSMapGet(t, "none"), calls());
    NSMapInsert(t, strdup("lives"), (void *)2);
    printf("replaced %ld count %d %s\n", (long)NSMapGet(t, "lives"), (int)NSCountMapTable(t), calls());
    char *again = strdup("score");
    void *old = NSMapInsertIfAbsent(t, again, (void *)7);
    printf("if absent %ld %s\n", (long)old, calls());
    old = NSMapInsertIfAbsent(t, strdup("time"), (void *)60);
    printf("absent %ld now %ld\n", (long)old, (long)NSMapGet(t, "time"));
    NSMapRemove(t, "time");
    calls();
    void *key = NULL, *value = NULL;
    printf("member %d", NSMapMember(t, "score", &key, &value));
    printf(" '%s' %ld", key ? (char *)key : "", (long)value);
    key = value = (void *)-1;
    printf(" absent %d %ld %ld\n", NSMapMember(t, "nothing", &key, &value), (long)key, (long)value);
    NSMapEnumerator e = NSEnumerateMapTable(t);
    int seen = 0;
    while (NSNextMapEnumeratorPair(&e, &key, &value)) seen += (int)(strlen(key) * (long)value);
    NSEndMapTableEnumeration(&e);
    calls();
    NSMapRemove(t, "score");
    printf("walked %d removed %ld %s\n", seen, (long)NSMapGet(t, "score"), calls());
    NSFreeMapTable(t);
    printf("freed %s\n", calls());
    NSMapTableKeyCallBacks marked = {NULL, NULL, NULL, NULL, NULL, (void *)-5};
    t = NSCreateMapTable(marked, NSObjectMapValueCallBacks, 0);
    NSMapInsert(t, (void *)0, @"zero");
    NSMapInsert(t, (void *)1, @"one");
    printf("zero key %s", S((id)NSMapGet(t, (void *)0)));
    @try {
        NSMapInsert(t, (void *)-5, @"marker");
        printf(" marker %s\n", S((id)NSMapGet(t, (void *)-5)));
    } @catch (NSException *x) {
        printf(" marker %s\n", S([x name]));
    }
    NSMapTableKeyCallBacks mixed = NSObjectMapKeyCallBacks;
    mixed.retain = NSNonRetainedObjectMapKeyCallBacks.retain;
    mixed.release = NSNonRetainedObjectMapKeyCallBacks.release;
    t = NSCreateMapTable(mixed, NSIntMapValueCallBacks, 0);
    NSMutableString *name = [NSMutableString stringWithString:@"name"];
    NSMapInsert(t, name, (void *)8);
    printf("mixed finds %ld retained %d\n", (long)NSMapGet(t, [NSMutableString stringWithString:@"name"]), (int)[name retainCount] - 1);
}

static void standard(void)
{
    const NSHashTableCallBacks *hashes[] = {&NSIntHashCallBacks, &NSIntegerHashCallBacks, &NSNonOwnedPointerHashCallBacks, &NSNonRetainedObjectHashCallBacks, &NSObjectHashCallBacks,
        &NSOwnedObjectIdentityHashCallBacks, &NSOwnedPointerHashCallBacks, &NSPointerToStructHashCallBacks};
    const char *names[] = {"int", "integer", "pointer", "unretained", "object", "identity", "owned", "struct"};
    for (int k = 0; k < 8; ++k) {
        NSMutableString *first = [NSMutableString stringWithString:@"same"], *second = [NSMutableString stringWithString:@"same"];
        long *ints[2] = {malloc(8), malloc(8)};
        *ints[0] = *ints[1] = 7;
        BOOL objects = k >= 3 && k <= 5;
        NSHashTable *h = NSCreateHashTable(*hashes[k], 4);
        void *p = k < 2 ? (void *)4 : objects ? (void *)first : (void *)ints[0], *q = k < 2 ? (void *)5 : objects ? (void *)second : (void *)ints[1];
        NSHashInsert(h, p);
        NSHashInsert(h, q);
        NSHashInsert(h, q);
        printf("%s%s: hash %d equal %d retain %d release %d describe %d count %d retained %d %d", k ? "; " : "", names[k], hashes[k]->hash != NULL, hashes[k]->isEqual != NULL, hashes[k]->retain != NULL,
               hashes[k]->release != NULL, hashes[k]->describe != NULL, (int)NSCountHashTable(h), objects ? (int)[first retainCount] - 1 : 0, objects ? (int)[second retainCount] - 1 : 0);
        NSFreeHashTable(h);
        printf(" freed %d", objects ? (int)[first retainCount] - 1 : 0);
    }
    printf("\n");
    const NSMapTableKeyCallBacks *keys[] = {&NSIntMapKeyCallBacks, &NSIntegerMapKeyCallBacks, &NSNonOwnedPointerMapKeyCallBacks, &NSNonOwnedPointerOrNullMapKeyCallBacks,
        &NSNonRetainedObjectMapKeyCallBacks, &NSObjectMapKeyCallBacks, &NSOwnedPointerMapKeyCallBacks};
    for (int k = 0; k < 7; ++k) {
        BOOL objects = k == 4 || k == 5;
        NSMutableString *first = [NSMutableString stringWithString:@"same"], *second = [NSMutableString stringWithString:@"same"];
        NSMapTable *m = NSCreateMapTable(*keys[k], NSIntegerMapValueCallBacks, 0);
        void *p = objects ? (void *)first : k == 6 ? malloc(8) : k < 2 || k == 3 ? (void *)0 : (void *)&first, *q = objects ? (void *)second : k == 6 ? malloc(8) : (void *)&second;
        NSMapInsert(m, p, (void *)1);
        NSMapInsert(m, q, (void *)2);
        printf("%skey %d not a key %ld hash %d equal %d retain %d release %d describe %d count %d kept %d finds %ld", k ? "; " : "", k, (long)keys[k]->notAKeyMarker, keys[k]->hash != NULL, keys[k]->isEqual != NULL,
               keys[k]->retain != NULL, keys[k]->release != NULL, keys[k]->describe != NULL, (int)NSCountMapTable(m), (int)[first retainCount] - 1, (long)NSMapGet(m, p));
        NSFreeMapTable(m);
    }
    printf("\n");
    const NSMapTableValueCallBacks *kinds[] = {&NSIntMapValueCallBacks, &NSIntegerMapValueCallBacks, &NSNonOwnedPointerMapValueCallBacks, &NSNonRetainedObjectMapValueCallBacks,
        &NSObjectMapValueCallBacks, &NSOwnedPointerMapValueCallBacks};
    for (int k = 0; k < 6; ++k) {
        NSMutableString *first = [NSMutableString stringWithString:@"value"];
        NSMapTable *m = NSCreateMapTable(NSIntMapKeyCallBacks, *kinds[k], 0);
        NSMapInsert(m, (void *)3, k == 5 ? malloc(4) : (void *)first);
        printf("%svalue %d retain %d release %d describe %d kept %d", k ? "; " : "", k, kinds[k]->retain != NULL, kinds[k]->release != NULL, kinds[k]->describe != NULL, (int)[first retainCount] - 1);
        NSFreeMapTable(m);
        printf(" freed %d", (int)[first retainCount] - 1);
    }
    printf("\n");
}

static void released(void)
{
    int *p = malloc(4096 * 5);
    *p = 77;
    NSHashTable *t = NSCreateHashTable(NSOwnedPointerHashCallBacks, 0);
    NSHashInsert(t, p);
    printf("owned pointer held %d", malloc_size(p) != 0);
    NSHashRemove(t, p);
    printf(" removed %d", malloc_size(p) != 0);
    t = NSCreateHashTable(NSPointerToStructHashCallBacks, 0);
    int *q = malloc(4096 * 7), key = 78;
    q[0] = 78, q[1] = 5;
    NSHashInsert(t, q);
    int *found = NSHashGet(t, &key);
    printf(" struct found by its first field %d", found == q);
    NSFreeHashTable(t);
    printf(" table freed %d\n", malloc_size(q) != 0);
    const NSMapTableKeyCallBacks *keys[] = {&NSIntMapKeyCallBacks, &NSNonOwnedPointerMapKeyCallBacks, &NSNonOwnedPointerOrNullMapKeyCallBacks, &NSNonRetainedObjectMapKeyCallBacks, &NSOwnedPointerMapKeyCallBacks};
    const long odd[] = {0, -1, 0x80000000};
    for (int k = 0; k < 5; ++k) {
        NSMapTable *m = NSCreateMapTable(*keys[k], NSIntMapValueCallBacks, 0);
        printf("%skeys %d:", k ? "; " : "", k);
        for (int j = 0; j < (k < 3 ? 3 : 1); ++j)
            @try {
                NSMapInsert(m, (void *)odd[j], (void *)9);
                printf(" %ld", (long)NSMapGet(m, (void *)odd[j]));
            } @catch (NSException *e) {
                printf(" raises %s", [[e name] isEqualToString:NSInvalidArgumentException] ? "" : S([e name]));
            }
        if (k < 3) NSMapRemove(m, (void *)5);
        printf(" get marker %ld", (long)NSMapGet(m, keys[k]->notAKeyMarker));
    }
    printf("\n");
    const NSHashTableCallBacks *hashes[] = {&NSIntHashCallBacks, &NSNonOwnedPointerHashCallBacks, &NSObjectHashCallBacks};
    for (int k = 0; k < 3; ++k) {
        NSHashTable *h = NSCreateHashTable(*hashes[k], 0);
        @try {
            NSHashInsert(h, NULL);
            printf("%sNULL item count %d", k ? "; " : "", (int)NSCountHashTable(h));
        } @catch (NSException *e) {
            printf("%sNULL item %s", k ? "; " : "", S([e name]));
        }
    }
    NSMutableString *item = [[NSMutableString alloc] initWithString:@"x"];
    printf("\nshould retain %d %d %d constant %d\n", NSShouldRetainWithZone(item, NULL), NSShouldRetainWithZone(item, NSDefaultMallocZone()), NSShouldRetainWithZone(item, NSCreateZone(4096, 4096, YES)),
           NSShouldRetainWithZone(@"x", NULL));
    printf("no table: count %d %d", (int)NSCountMapTable(nil), (int)NSCountHashTable(nil));
    printf("\n");
}

static void objects(void)
{
    NSMapTable *t = NSCreateMapTableWithZone(NSIntegerMapKeyCallBacks, NSObjectMapValueCallBacks, 0, NULL);
    NSMapInsert(t, (void *)1, @"one");
    NSMapInsertKnownAbsent(t, (void *)2, @"two");
    void *old = NSMapInsertIfAbsent(t, (void *)2, @"deux");
    printf("map count %d old %s", (int)NSCountMapTable(t), S((id)old));
    @try {
        NSMapInsertKnownAbsent(t, (void *)1, @"again");
        printf(" known absent %s", S((id)NSMapGet(t, (void *)1)));
    } @catch (NSException *e) {
        printf(" known absent %s", S([e name]));
    }
    printf(" values %s\n", S([[NSAllMapTableValues(t) sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]));
    NSMapTable *copy = NSCopyMapTableWithZone(t, NULL);
    printf("copy %d equal %d", (int)NSCountMapTable(copy), NSCompareMapTables(t, copy));
    NSMapInsert(copy, (void *)1, @"uno");
    printf(" other value %d", NSCompareMapTables(t, copy));
    NSMapRemove(copy, (void *)1);
    printf(" removed %d equal %d", (int)NSCountMapTable(copy), NSCompareMapTables(t, copy));
    NSResetMapTable(copy);
    printf(" reset %d\n", (int)NSCountMapTable(copy));
    NSMapTable *words = NSCreateMapTable(NSObjectMapKeyCallBacks, NSIntMapValueCallBacks, 0);
    NSMapInsert(words, @"b", (void *)2);
    NSMapInsert(words, @"a", (void *)0);
    printf("keys %s", S([[NSAllMapTableKeys(words) sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]));
    void *key = NULL, *value = (void *)9;
    BOOL member = NSMapMember(words, [NSString stringWithFormat:@"%c", 'a'], &key, &value);
    printf(" member %d %s %ld", member, S((id)key), (long)value);
    printf(" absent %d\n", NSMapMember(words, @"z", &key, &value));
    NSString *text = NSStringFromMapTable(words);
    printf("description names a key %d\n", [text rangeOfString:@"a"].length > 0);
    @try {
        NSMapInsert(words, nil, (void *)1);
        printf("nil key count %d\n", (int)NSCountMapTable(words));
    } @catch (NSException *e) {
        printf("nil key %s\n", S([e name]));
    }
    NSHashTable *set = NSCreateHashTable(NSObjectHashCallBacks, 0);
    NSHashInsert(set, @"x");
    NSHashInsert(set, @"y");
    printf("objects %s as an object: count %d has x %d", S([[NSAllHashTableObjects(set) sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]), (int)[set count],
           [set containsObject:[NSString stringWithFormat:@"%c", 'x']]);
    [set addObject:@"z"];
    printf(" added %d %d\n", (int)NSCountHashTable(set), NSHashGet(set, @"z") != NULL);
    NSMapTable *strong = [NSMapTable mapTableWithStrongToStrongObjects], *weak = [NSMapTable mapTableWithWeakToStrongObjects];
    NSMapInsert(strong, @"k", @"v");
    [strong setObject:@"w" forKey:@"l"];
    [weak setObject:@"q" forKey:strong];
    printf("made as objects: count %d get %s %s message %s weak %s\n", (int)NSCountMapTable(strong), S((id)NSMapGet(strong, @"k")), S((id)NSMapGet(strong, @"l")), S([strong objectForKey:@"k"]),
           S((id)NSMapGet(weak, strong)));
    NSMapEnumerator e = NSEnumerateMapTable(strong);
    int pairs = 0;
    while (NSNextMapEnumeratorPair(&e, &key, &value)) pairs += [(id)key length] + [(id)value length];
    NSEndMapTableEnumeration(&e);
    NSHashTable *made = [NSHashTable hashTableWithOptions:0];
    NSHashInsert(made, @"m");
    printf("walked %d hash %d\n", pairs, (int)NSCountHashTable(made));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    own_hash();
    own_maps();
    standard();
    released();
    objects();
    [pool release];
    return 0;
}
