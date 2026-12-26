#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void show(const char *label, CFStringRef s)
{
    char buffer[256];
    if (!s) {
        printf("%s: (null)\n", label);
        return;
    }
    CFStringGetCString(s, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    printf("%s: [%s]\n", label, buffer);
}

struct item {
    int value;
    int references;
};

static int retains, releases, equals, hashes, describes;

static const void *item_retain(CFAllocatorRef allocator, const void *value)
{
    ((struct item *)value)->references++;
    retains++;
    return value;
}

static void item_release(CFAllocatorRef allocator, const void *value)
{
    ((struct item *)value)->references--;
    releases++;
}

static CFStringRef item_describe(const void *value)
{
    describes++;
    return CFStringCreateWithFormat(NULL, NULL, CFSTR("item(%d)"), ((const struct item *)value)->value);
}

static Boolean item_equal(const void *a, const void *b)
{
    equals++;
    return ((const struct item *)a)->value == ((const struct item *)b)->value;
}

static CFHashCode item_hash(const void *value)
{
    hashes++;
    return (CFHashCode)((const struct item *)value)->value;
}

static void sum_applier(const void *value, void *context)
{
    *(int *)context += ((const struct item *)value)->value;
}

static void length_applier(const void *value, void *context)
{
    *(long *)context += (long)CFStringGetLength((CFStringRef)value);
}

static CFComparisonResult compare_items(const void *a, const void *b, void *context)
{
    int x = ((const struct item *)a)->value, y = ((const struct item *)b)->value;
    if (*(int *)context) {
        int t = x;
        x = y;
        y = t;
    }
    return x < y ? kCFCompareLessThan : x > y ? kCFCompareGreaterThan : kCFCompareEqualTo;
}

static void cf_arrays(void)
{
    CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFStringRef pear = CFStringCreateWithCString(NULL, "pear, a long and juicy one", kCFStringEncodingASCII);
    CFArrayAppendValue(a, pear);
    printf("retain after append: %ld\n", (long)CFGetRetainCount(pear));
    CFArrayAppendValue(a, CFSTR("apple"));
    CFArrayAppendValue(a, CFSTR("fig"));
    CFArrayInsertValueAtIndex(a, 0, CFSTR("banana"));
    CFArrayAppendValue(a, CFSTR("cherry"));
    printf("count: %ld\n", (long)CFArrayGetCount(a));
    printf("constant identity: %d\n", CFArrayGetValueAtIndex(a, 2) == CFSTR("apple"));
    printf("contains fig: %d index of pear: %ld\n", CFArrayContainsValue(a, CFRangeMake(0, CFArrayGetCount(a)), CFSTR("fig")),
           (long)CFArrayGetFirstIndexOfValue(a, CFRangeMake(0, CFArrayGetCount(a)), CFSTR("pear")));
    CFArraySortValues(a, CFRangeMake(0, CFArrayGetCount(a)), (CFComparatorFunction)CFStringCompare, NULL);
    for (CFIndex k = 0; k < CFArrayGetCount(a); ++k) show("  sorted", CFArrayGetValueAtIndex(a, k));
    CFIndex at = CFArrayBSearchValues(a, CFRangeMake(0, CFArrayGetCount(a)), CFSTR("cherry"), (CFComparatorFunction)CFStringCompare, NULL);
    printf("bsearch cherry: %ld\n", (long)at);
    long total = 0;
    CFArrayApplyFunction(a, CFRangeMake(0, CFArrayGetCount(a)), length_applier, &total);
    printf("total length: %ld\n", total);
    const void *values[5];
    CFArrayGetValues(a, CFRangeMake(1, 2), values);
    show("values[0]", values[0]);
    show("values[1]", values[1]);
    CFArrayExchangeValuesAtIndices(a, 0, 4);
    show("after exchange", CFArrayGetValueAtIndex(a, 0));
    CFArrayRemoveValueAtIndex(a, 0);
    CFArraySetValueAtIndex(a, 0, CFSTR("grape"));
    show("after set", CFArrayGetValueAtIndex(a, 0));
    CFArrayRef copy = CFArrayCreateCopy(NULL, a);
    printf("copy equal: %d\n", CFEqual(copy, a));
    CFMutableArrayRef more = CFArrayCreateMutableCopy(NULL, 0, copy);
    CFArrayAppendArray(more, copy, CFRangeMake(0, 2));
    printf("appended array count: %ld count of grape: %ld\n", (long)CFArrayGetCount(more),
           (long)CFArrayGetCountOfValue(more, CFRangeMake(0, CFArrayGetCount(more)), CFSTR("grape")));
    CFArrayRemoveAllValues(a);
    printf("after remove all: %ld pear retain %ld\n", (long)CFArrayGetCount(a), (long)CFGetRetainCount(pear));
    const void *initial[] = {CFSTR("x"), CFSTR("y")};
    CFArrayRef fixed = CFArrayCreate(NULL, initial, 2, &kCFTypeArrayCallBacks);
    show("immutable[1]", CFArrayGetValueAtIndex(fixed, 1));
    printf("type is array: %d\n", CFGetTypeID(fixed) == CFArrayGetTypeID());
    CFRelease(fixed);
    CFRelease(more);
    CFRelease(copy);
    CFRelease(a);
    CFRelease(pear);
}

static void raw_arrays(void)
{
    CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, NULL);
    for (intptr_t k = 1; k <= 5; ++k) CFArrayAppendValue(a, (const void *)(k * 100));
    CFArrayAppendValue(a, NULL);
    printf("raw count: %ld value[2]: %ld null kept: %d\n", (long)CFArrayGetCount(a), (long)(intptr_t)CFArrayGetValueAtIndex(a, 2),
           CFArrayGetValueAtIndex(a, 5) == NULL);
    printf("raw index of 400: %ld\n", (long)CFArrayGetFirstIndexOfValue(a, CFRangeMake(0, 6), (const void *)400));
    CFArrayRef copy = CFArrayCreateCopy(NULL, a);
    printf("raw copy value[4]: %ld\n", (long)(intptr_t)CFArrayGetValueAtIndex(copy, 4));
    CFRelease(copy);
    CFRelease(a);

    CFArrayCallBacks callbacks = {0, item_retain, item_release, item_describe, item_equal};
    struct item items[4] = {{30, 0}, {10, 0}, {20, 0}, {10, 0}};
    CFMutableArrayRef custom = CFArrayCreateMutable(NULL, 0, &callbacks);
    for (int k = 0; k < 4; ++k) CFArrayAppendValue(custom, &items[k]);
    printf("custom retains %d refs %d %d\n", retains, items[0].references, items[3].references);
    struct item probe = {20, 0};
    printf("custom index of 20: %ld equal calls > 0: %d\n", (long)CFArrayGetFirstIndexOfValue(custom, CFRangeMake(0, 4), &probe), equals > 0);
    printf("custom count of 10: %ld\n", (long)CFArrayGetCountOfValue(custom, CFRangeMake(0, 4), &items[1]));
    int sum = 0;
    CFArrayApplyFunction(custom, CFRangeMake(0, 4), sum_applier, &sum);
    printf("custom sum: %d\n", sum);
    int reverse = 0;
    CFArraySortValues(custom, CFRangeMake(0, 4), compare_items, &reverse);
    printf("sorted:");
    for (int k = 0; k < 4; ++k) printf(" %d", ((const struct item *)CFArrayGetValueAtIndex(custom, k))->value);
    printf("\n");
    reverse = 1;
    CFArraySortValues(custom, CFRangeMake(0, 4), compare_items, &reverse);
    printf("reversed:");
    for (int k = 0; k < 4; ++k) printf(" %d", ((const struct item *)CFArrayGetValueAtIndex(custom, k))->value);
    printf("\n");
    CFStringRef description = CFCopyDescription(custom);
    printf("description used callback: %d\n", describes > 0 && CFStringFind(description, CFSTR("item(20)"), 0).location != kCFNotFound);
    CFRelease(description);
    CFMutableArrayRef custom_copy = CFArrayCreateMutableCopy(NULL, 0, custom);
    printf("copy keeps callbacks: refs %d\n", items[0].references);
    CFArrayRemoveValueAtIndex(custom_copy, 0);
    CFRelease(custom_copy);
    CFRelease(custom);
    printf("after release refs %d %d %d %d balanced %d\n", items[0].references, items[1].references, items[2].references,
           items[3].references, retains == releases);
}

static void dictionaries(void)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int one = 1, two = 2;
    CFNumberRef n1 = CFNumberCreate(NULL, kCFNumberIntType, &one), n2 = CFNumberCreate(NULL, kCFNumberIntType, &two);
    CFDictionarySetValue(d, CFSTR("one"), n1);
    CFDictionaryAddValue(d, CFSTR("two"), n2);
    CFDictionaryAddValue(d, CFSTR("two"), n1);
    CFStringRef key = CFStringCreateWithCString(NULL, "two", kCFStringEncodingASCII);
    CFNumberRef got = CFDictionaryGetValue(d, key);
    int v = 0;
    CFNumberGetValue(got, kCFNumberIntType, &v);
    printf("lookup with equal key: %d identity %d\n", v, got == n2);
    printf("count %ld contains one %d contains three %d contains value n2 %d\n", (long)CFDictionaryGetCount(d),
           CFDictionaryContainsKey(d, CFSTR("one")), CFDictionaryContainsKey(d, CFSTR("three")), CFDictionaryContainsValue(d, n2));
    const void *value = NULL;
    printf("if present: %d %d\n", CFDictionaryGetValueIfPresent(d, CFSTR("one"), &value), value == n1);
    printf("if absent: %d\n", CFDictionaryGetValueIfPresent(d, CFSTR("zero"), &value));
    CFDictionaryReplaceValue(d, CFSTR("one"), n2);
    CFDictionaryReplaceValue(d, CFSTR("three"), n2);
    printf("count of value n2: %ld\n", (long)CFDictionaryGetCountOfValue(d, n2));
    const void *keys[4], *values[4];
    CFDictionaryGetKeysAndValues(d, keys, values);
    int sum = 0;
    for (CFIndex k = 0; k < CFDictionaryGetCount(d); ++k) {
        CFNumberGetValue(values[k], kCFNumberIntType, &v);
        sum += v;
    }
    printf("values sum: %d\n", sum);
    CFMutableDictionaryRef copy = CFDictionaryCreateMutableCopy(NULL, 0, d);
    CFDictionaryRemoveValue(copy, CFSTR("one"));
    printf("copy count %ld original %ld\n", (long)CFDictionaryGetCount(copy), (long)CFDictionaryGetCount(d));
    CFDictionaryRemoveAllValues(copy);
    printf("copy cleared %ld\n", (long)CFDictionaryGetCount(copy));
    const void *ikeys[] = {CFSTR("a"), CFSTR("b")};
    const void *ivalues[] = {n1, n2};
    CFDictionaryRef fixed = CFDictionaryCreate(NULL, ikeys, ivalues, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("immutable b is n2: %d type %d\n", CFDictionaryGetValue(fixed, CFSTR("b")) == n2, CFGetTypeID(fixed) == CFDictionaryGetTypeID());
    CFRelease(fixed);
    CFRelease(copy);
    CFRelease(key);
    CFRelease(d);

    CFMutableDictionaryRef copying = CFDictionaryCreateMutable(NULL, 0, &kCFCopyStringDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFMutableStringRef mkey = CFStringCreateMutable(NULL, 0);
    CFStringAppend(mkey, CFSTR("mutable"));
    CFDictionarySetValue(copying, mkey, n1);
    CFStringAppend(mkey, CFSTR("-changed"));
    printf("copied key still found: %d\n", CFDictionaryGetValue(copying, CFSTR("mutable")) == n1);
    CFRelease(mkey);
    CFRelease(copying);

    CFMutableDictionaryRef mixed = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, NULL);
    CFDictionarySetValue(mixed, CFSTR("answer"), (const void *)42);
    CFDictionarySetValue(mixed, CFSTR("zero"), (const void *)0);
    printf("raw values: %ld present zero %d\n", (long)(intptr_t)CFDictionaryGetValue(mixed, CFSTR("answer")),
           CFDictionaryGetValueIfPresent(mixed, CFSTR("zero"), &value));
    CFRelease(mixed);

    CFDictionaryKeyCallBacks kcb = {0, item_retain, item_release, item_describe, item_equal, item_hash};
    CFMutableDictionaryRef custom = CFDictionaryCreateMutable(NULL, 0, &kcb, &kCFTypeDictionaryValueCallBacks);
    struct item k1 = {5, 0}, k2 = {6, 0};
    hashes = 0;
    CFDictionarySetValue(custom, &k1, n1);
    CFDictionarySetValue(custom, &k2, n2);
    struct item probe = {6, 0};
    printf("custom key lookup: %d hashes used %d refs %d\n", CFDictionaryGetValue(custom, &probe) == n2, hashes > 0, k1.references);
    CFDictionaryGetKeysAndValues(custom, keys, values);
    int key_sum = ((const struct item *)keys[0])->value + ((const struct item *)keys[1])->value;
    printf("custom key sum: %d\n", key_sum);
    CFRelease(custom);
    printf("custom keys released: %d %d\n", k1.references, k2.references);
    CFRelease(n1);
    CFRelease(n2);
}

static void dictionary_applier(const void *key, const void *value, void *context)
{
    int v = 0;
    CFNumberGetValue(value, kCFNumberIntType, &v);
    *(int *)context += v * (int)CFStringGetLength(key);
}

static void sets(void)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    for (int k = 1; k <= 3; ++k) {
        CFStringRef name = CFStringCreateWithFormat(NULL, NULL, CFSTR("%.*s"), k, "abc");
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &k);
        CFDictionarySetValue(d, name, n);
        CFRelease(name);
        CFRelease(n);
    }
    int weighted = 0;
    CFDictionaryApplyFunction(d, dictionary_applier, &weighted);
    printf("dictionary applier: %d\n", weighted);
    CFRelease(d);

    CFMutableSetRef s = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
    CFSetAddValue(s, CFSTR("red"));
    CFSetAddValue(s, CFSTR("green"));
    CFSetAddValue(s, CFSTR("red"));
    CFStringRef blue = CFStringCreateWithCString(NULL, "blue", kCFStringEncodingASCII);
    CFSetSetValue(s, blue);
    printf("set count %ld contains green %d contains pink %d\n", (long)CFSetGetCount(s), CFSetContainsValue(s, CFSTR("green")),
           CFSetContainsValue(s, CFSTR("pink")));
    CFStringRef probe = CFStringCreateWithCString(NULL, "blue", kCFStringEncodingASCII);
    printf("set get value identity: %d\n", CFSetGetValue(s, probe) == blue);
    const void *found = NULL;
    printf("if present: %d\n", CFSetGetValueIfPresent(s, CFSTR("red"), &found) && found == CFSTR("red"));
    CFSetRemoveValue(s, CFSTR("red"));
    const void *values[4];
    CFSetGetValues(s, values);
    long total = 0;
    for (CFIndex k = 0; k < CFSetGetCount(s); ++k) total += (long)CFStringGetLength(values[k]);
    printf("after remove count %ld total length %ld\n", (long)CFSetGetCount(s), total);
    total = 0;
    CFSetApplyFunction(s, length_applier, &total);
    printf("set applier total %ld\n", total);
    CFSetRef copy = CFSetCreateCopy(NULL, s);
    printf("set copy equal %d type %d\n", CFEqual(copy, s), CFGetTypeID(copy) == CFSetGetTypeID());
    CFRelease(copy);
    CFRelease(probe);
    CFRelease(blue);
    CFRelease(s);

    CFMutableSetRef raw = CFSetCreateMutable(NULL, 0, NULL);
    CFSetAddValue(raw, (const void *)7);
    CFSetAddValue(raw, (const void *)9);
    CFSetAddValue(raw, (const void *)7);
    printf("raw set count %ld has 9 %d has 8 %d\n", (long)CFSetGetCount(raw), CFSetContainsValue(raw, (const void *)9),
           CFSetContainsValue(raw, (const void *)8));
    CFRelease(raw);
}

int main(void)
{
    cf_arrays();
    raw_arrays();
    dictionaries();
    sets();
    return 0;
}
