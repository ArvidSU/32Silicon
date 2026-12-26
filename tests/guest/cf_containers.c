// sdk: 10.6
#include "cf_show.h"

#include <CoreServices/CoreServices.h>
#include <stdlib.h>

static int retained, released;
static const void *keep(CFAllocatorRef a, const void *value) { ++retained; return value; }
static void drop(CFAllocatorRef a, const void *value) { ++released; }
static Boolean same_tens(const void *a, const void *b) { return (long)a / 10 == (long)b / 10; }
static CFHashCode tens(const void *a) { return (long)a / 10; }
static CFComparisonResult by_value(const void *a, const void *b, void *info) { return (long)a < (long)b ? -1 : (long)a > (long)b; }
static CFStringRef tell(const void *a) { return CFStringCreateWithFormat(NULL, NULL, CFSTR("<%ld>"), (long)a); }

static const char *longs(CFArrayRef array)
{
    static char out[300];
    int n = 0;
    out[0] = 0;
    for (CFIndex k = 0; k < CFArrayGetCount(array); ++k) n += snprintf(out + n, 300 - n, " %ld", (long)CFArrayGetValueAtIndex(array, k));
    return out;
}

static void types(void)
{
#define T(name) printf(#name " %s\n", show(CFCopyTypeIDDescription(name##GetTypeID())))
    T(CFAllocator); T(CFArray); T(CFAttributedString); T(CFBag); T(CFBinaryHeap); T(CFBitVector); T(CFBoolean); T(CFBundle);
    T(CFCalendar); T(CFCharacterSet); T(CFData); T(CFDate); T(CFDateFormatter); T(CFDictionary); T(CFError); T(CFFileDescriptor);
    T(CFLocale); T(CFMachPort); T(CFMessagePort); T(CFNotificationCenter); T(CFNull); T(CFNumber); T(CFNumberFormatter); T(CFPlugIn);
    T(CFPlugInInstance); T(CFReadStream); T(CFRunLoop); T(CFRunLoopObserver); T(CFRunLoopSource); T(CFRunLoopTimer); T(CFSet); T(CFSocket);
    T(CFString); T(CFStringTokenizer); T(CFTimeZone); T(CFTree); T(CFURL); T(CFURLEnumerator); T(CFUserNotification); T(CFUUID);
    T(CFWriteStream); T(CFXMLNode); T(CFXMLParser);
    printf("no such type %s\n", show(CFCopyTypeIDDescription(0)));
    printf("allocator's type %d default's %d\n", CFGetTypeID(kCFAllocatorSystemDefault) == CFAllocatorGetTypeID(),
           CFGetTypeID(CFAllocatorGetDefault()) == CFAllocatorGetTypeID());
}

static int allocated;
static void *my_allocate(CFIndex size, CFOptionFlags hint, void *info) { ++allocated; return malloc(size); }
static void *my_reallocate(void *p, CFIndex size, CFOptionFlags hint, void *info) { return realloc(p, size); }
static void my_free(void *p, void *info) { free(p); }

static void allocators(void)
{
    CFAllocatorContext context = {0, NULL, NULL, NULL, NULL, my_allocate, my_reallocate, my_free, NULL};
    CFAllocatorRef mine = CFAllocatorCreate(NULL, &context);
    CFAllocatorRef before = CFAllocatorGetDefault();
    CFAllocatorSetDefault(mine);
    printf("default is mine %d", CFAllocatorGetDefault() == mine);
    allocated = 0;
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CFDataSetLength(data, 5000);
    printf(" used %d data's %d", allocated > 0, CFGetAllocator(data) == mine);
    CFRelease(data);
    CFAllocatorSetDefault(before);
    printf(" back %d", CFAllocatorGetDefault() == before);
    CFAllocatorSetDefault(NULL);
    printf(" after NULL %d\n", CFAllocatorGetDefault() == before);
}

static void arrays(void)
{
    CFArrayCallBacks callbacks = {0, keep, drop, tell, same_tens};
    CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &callbacks);
    long start[] = {10, 21, 32, 25, 13};
    CFArrayReplaceValues(a, CFRangeMake(0, 0), (const void **)start, 5);
    printf("array%s kept %d dropped %d\n", longs(a), retained, released);
    CFRange all = CFRangeMake(0, 5);
    printf("last like 20: %ld like 11: %ld like 50: %ld in 0,3 like 25: %ld first like 25: %ld\n",
           CFArrayGetLastIndexOfValue(a, all, (void *)20), CFArrayGetLastIndexOfValue(a, all, (void *)11), CFArrayGetLastIndexOfValue(a, all, (void *)50),
           CFArrayGetLastIndexOfValue(a, CFRangeMake(0, 3), (void *)25), CFArrayGetFirstIndexOfValue(a, all, (void *)25));
    long more[] = {70, 80, 90};
    CFArrayReplaceValues(a, CFRangeMake(1, 2), (const void **)more, 3);
    printf("replaced two by three%s kept %d dropped %d\n", longs(a), retained, released);
    CFArrayReplaceValues(a, CFRangeMake(0, 4), (const void **)more, 1);
    printf("four by one%s kept %d dropped %d\n", longs(a), retained, released);
    CFArrayReplaceValues(a, CFRangeMake(1, 1), NULL, 0);
    printf("one by none%s kept %d dropped %d\n", longs(a), retained, released);
    CFRelease(a);
    printf("released kept %d dropped %d\n", retained, released);
    CFArrayRef words = array_of("b a c a");
    printf("last a %ld\n", CFArrayGetLastIndexOfValue(words, CFRangeMake(0, 4), CFSTR("a")));
}

static void sum(const void *value, void *context) { *(long *)context += (long)value; }

static void bags(void)
{
    CFBagCallBacks callbacks = {0, NULL, NULL, tell, same_tens, tens};
    CFMutableBagRef bag = CFBagCreateMutable(NULL, 0, &callbacks);
    CFBagAddValue(bag, (void *)11);
    CFBagAddValue(bag, (void *)12);
    CFBagAddValue(bag, (void *)25);
    long total = 0;
    CFBagApplyFunction(bag, sum, &total);
    printf("bag count %ld of 1x %ld value %ld sum %ld\n", CFBagGetCount(bag), CFBagGetCountOfValue(bag, (void *)10), (long)CFBagGetValue(bag, (void *)10), total);
    CFBagSetValue(bag, (void *)13);
    total = 0;
    CFBagApplyFunction(bag, sum, &total);
    printf("set 13: count %ld of 1x %ld value %ld sum %ld\n", CFBagGetCount(bag), CFBagGetCountOfValue(bag, (void *)10), (long)CFBagGetValue(bag, (void *)10), total);
    CFBagSetValue(bag, (void *)39);
    CFBagRef copy = CFBagCreateCopy(NULL, bag);
    CFBagRemoveAllValues(bag);
    printf("set 39 copy %ld emptied %ld has 13 %d copy has %d\n", CFBagGetCount(copy), CFBagGetCount(bag), CFBagContainsValue(bag, (void *)13), CFBagContainsValue(copy, (void *)13));
    CFMutableBagRef strings = CFBagCreateMutable(NULL, 0, &kCFCopyStringBagCallBacks);
    CFMutableStringRef text = CFStringCreateMutableCopy(NULL, 0, CFSTR("one"));
    CFBagAddValue(strings, text);
    CFStringAppend(text, CFSTR(" more"));
    printf("copying bag has one %d has one more %d\n", CFBagContainsValue(strings, CFSTR("one")), CFBagContainsValue(strings, text));
}

static void sets(void)
{
    CFSetCallBacks callbacks = {0, keep, drop, tell, same_tens, tens};
    retained = released = 0;
    CFMutableSetRef set = CFSetCreateMutable(NULL, 0, &callbacks);
    CFSetAddValue(set, (void *)11);
    CFSetAddValue(set, (void *)12);
    CFSetAddValue(set, (void *)25);
    printf("set count %ld of 10 %ld of 50 %ld value %ld kept %d dropped %d\n", CFSetGetCount(set), CFSetGetCountOfValue(set, (void *)10),
           CFSetGetCountOfValue(set, (void *)50), (long)CFSetGetValue(set, (void *)10), retained, released);
    CFSetReplaceValue(set, (void *)19);
    CFSetReplaceValue(set, (void *)77);
    printf("replaced: count %ld value %ld absent stays absent %d kept %d dropped %d\n", CFSetGetCount(set), (long)CFSetGetValue(set, (void *)10),
           !CFSetContainsValue(set, (void *)77), retained, released);
    CFMutableSetRef copy = CFSetCreateMutableCopy(NULL, 0, set);
    CFSetAddValue(copy, (void *)90);
    CFSetRemoveAllValues(set);
    printf("copy %ld emptied %ld kept %d dropped %d\n", CFSetGetCount(copy), CFSetGetCount(set), retained, released);
}

static void heaps(void)
{
    CFBinaryHeapCallBacks callbacks = {0, NULL, NULL, NULL, by_value};
    CFBinaryHeapRef heap = CFBinaryHeapCreate(NULL, 0, &callbacks, NULL);
    long values[] = {5, 3, 9, 3, 1};
    for (int k = 0; k < 5; ++k) CFBinaryHeapAddValue(heap, (void *)values[k]);
    printf("heap count %ld least %ld threes %ld", CFBinaryHeapGetCount(heap), (long)CFBinaryHeapGetMinimum(heap), CFBinaryHeapGetCountOfValue(heap, (void *)3));
    CFBinaryHeapRemoveAllValues(heap);
    const void *least = (void *)77;
    Boolean some = CFBinaryHeapGetMinimumIfPresent(heap, &least);
    printf(" emptied %ld present %d %ld\n", CFBinaryHeapGetCount(heap), some, (long)least);
}

static const char *bits(CFBitVectorRef v)
{
    static char ring[4][100];
    static int turn;
    char *out = ring[turn++ & 3];
    CFIndex n = CFBitVectorGetCount(v), k;
    for (k = 0; k < n; ++k) out[k] = '0' + CFBitVectorGetBitAtIndex(v, k);
    out[k] = 0;
    return out;
}

static void vectors(void)
{
    UInt8 source[] = {0xa5, 0x0f, 0xff};
    CFBitVectorRef v = CFBitVectorCreate(NULL, source, 20);
    printf("bits %s count %ld\n", bits(v), CFBitVectorGetCount(v));
    CFMutableBitVectorRef m = CFBitVectorCreateMutableCopy(NULL, 0, v);
    CFBitVectorFlipBitAtIndex(m, 0);
    CFBitVectorFlipBits(m, CFRangeMake(4, 9));
    printf("flipped %s\n", bits(m));
    CFBitVectorRef copy = CFBitVectorCreateCopy(NULL, m);
    CFBitVectorSetAllBits(m, 0);
    printf("copy %s cleared %s\n", bits(copy), bits(m));
    UInt8 out[4] = {0x55, 0x55, 0x55, 0x55};
    CFBitVectorGetBits(v, CFRangeMake(0, 20), out);
    printf("read %02x %02x %02x %02x", out[0], out[1], out[2], out[3]);
    memset(out, 0x55, 4);
    CFBitVectorGetBits(v, CFRangeMake(3, 10), out);
    printf(" from 3: %02x %02x %02x %02x\n", out[0], out[1], out[2], out[3]);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    types();
    allocators();
    arrays();
    bags();
    sets();
    heaps();
    vectors();
    return 0;
}
