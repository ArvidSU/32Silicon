// sdk: 10.6
#import <Foundation/Foundation.h>
#include <malloc/malloc.h>
#include <objc/hashtable.h>
#include <objc/objc-auto.h>
#include <objc/objc-class.h>
#include <objc/objc-exception.h>
#include <objc/objc-runtime.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

extern void _objc_flush_caches(Class c);

static const char *S(const char *text) { return text ? text : "(null)"; }

@protocol Speaks
- (int)speak;
@property(readonly) int volume;
@property(copy) NSString *word;
@end

typedef struct { float x, y, z; } Triple;

@interface Animal : NSObject {
@public
    int legs;
    id friend;
    char *sound;
}
- (int)speak;
- (Triple)place;
- (double)weight:(int)scale;
- (void)takes:(id)a point:(NSPoint)p count:(short)n;
@end
@implementation Animal
- (int)speak { return 1; }
- (Triple)place { Triple t = {1, 2, 3}; return t; }
- (double)weight:(int)scale { return 1.5 * scale; }
- (void)takes:(id)a point:(NSPoint)p count:(short)n {}
@end

@interface Dog : Animal
@end
@implementation Dog
- (int)speak { return 2; }
@end

@interface Other : NSObject {
    int legs;
}
@end
@implementation Other
- (int)speak { return 9; }
@end

@interface Poser : Dog
@end
@implementation Poser
- (int)speak { return 100 + [super speak]; }
@end

static int added(id self, SEL sel) { return 42; }

static void classes(void)
{
    printf("version %d", class_getVersion([Animal class]));
    class_setVersion([Animal class], 7);
    printf(" set %d subclass %d", class_getVersion([Animal class]), class_getVersion([Dog class]));
    printf(" NSObject %d responds %d %d %d\n", class_getVersion([NSObject class]) >= 0, class_respondsToMethod([Dog class], @selector(speak)), class_respondsToMethod([Dog class], @selector(length)),
           class_respondsToSelector([Dog class], @selector(weight:)));
    IMP speak = class_lookupMethod([Dog class], @selector(speak));
    printf("looked up %d", ((int (*)(id, SEL))speak)(nil, @selector(speak)));
    IMP place = class_getMethodImplementation_stret([Dog class], @selector(place));
    Triple t = ((Triple (*)(id, SEL))place)(nil, @selector(place));
    printf(" struct %g %g %g\n", t.x, t.y, t.z);
    Dog *dog = class_createInstance([Dog class], 12);
    printf("created %s legs %d room %d extra zero %d", object_getClassName(dog), dog->legs, malloc_size(dog) >= class_getInstanceSize([Dog class]) + 12, *(int *)object_getIndexedIvars(dog));
    dog->legs = 4;
    Dog *zoned = class_createInstanceFromZone([Dog class], 0, NSCreateZone(4096, 4096, YES));
    printf(" in a zone %d", [zoned speak]);
    Dog *copy = object_copyFromZone(dog, 0, malloc_default_zone());
    printf(" copy legs %d class %s", copy->legs, object_getClassName(copy));
    dog = object_realloc(dog, 4000);
    printf(" grown legs %d %d", dog->legs, malloc_size(dog) >= 4000);
    dog = object_reallocFromZone(dog, 5000, malloc_default_zone());
    printf(" again %d\n", dog->legs);
    void *value = (void *)-1;
    Ivar v = object_setInstanceVariable(dog, "friend", @"rex");
    printf("ivar %s %s offset %d", S(v ? ivar_getName(v) : NULL), S(v ? ivar_getTypeEncoding(v) : NULL), (int)(v ? ivar_getOffset(v) : 0));
    v = object_getInstanceVariable(dog, "friend", &value);
    printf(" got %d %d", v != NULL, value == @"rex");
    v = object_getInstanceVariable(dog, "nothing", &value);
    printf(" missing %d %ld", v != NULL, (long)value);
    v = object_getInstanceVariable(dog, "legs", &value);
    printf(" legs %ld\n", (long)value);
    Class old = object_setClass(dog, [Other class]);
    printf("was %s now %s speaks %d", class_getName(old), object_getClassName(dog), [(Animal *)dog speak]);
    object_setClass(dog, [Dog class]);
    printf(" back %d nil %d\n", [dog speak], object_setClass(nil, [Dog class]) == Nil);
    const uint8_t *layout = class_getIvarLayout([Animal class]), *weak = class_getWeakIvarLayout([Animal class]);
    printf("layout %d weak %d", layout != NULL, weak != NULL);
    Class made = objc_allocateClassPair([Animal class], "Made", 0);
    class_addMethod(made, @selector(speak), (IMP)added, "i@:");
    class_setIvarLayout(made, (const uint8_t *)"\x11");
    class_setWeakIvarLayout(made, (const uint8_t *)"\x21");
    layout = class_getIvarLayout(made), weak = class_getWeakIvarLayout(made);
    printf(" set %x %x", layout ? layout[0] : 0, weak ? weak[0] : 0);
    objc_registerClassPair(made);
    Animal *m = [[made alloc] init];
    printf(" made speaks %d weight %g", [m speak], [m weight:2]);
    Class twin = objc_duplicateClass(made, "Twin", 0);
    printf(" twin %s speaks %d parent %s\n", class_getName(twin), [(Animal *)[[twin alloc] init] speak], class_getName(class_getSuperclass(twin)));
    Class before = class_setSuperclass(made, [Dog class]);
    printf("superclass was %s now %s\n", class_getName(before), class_getName(class_getSuperclass(made)));
    objc_removeAssociatedObjects(m);
    static char key;
    objc_setAssociatedObject(m, &key, @"held", OBJC_ASSOCIATION_RETAIN);
    printf("associated %d", objc_getAssociatedObject(m, &key) == @"held");
    objc_removeAssociatedObjects(m);
    printf(" removed %d\n", objc_getAssociatedObject(m, &key) == nil);
}

static void methods(void)
{
    static struct objc_method_list list;
    list.method_count = 1;
    list.method_list[0].method_name = sel_registerName("addedLater");
    list.method_list[0].method_types = "i@:";
    list.method_list[0].method_imp = (IMP)added;
    class_addMethods([Animal class], &list);
    printf("added %d responds %d", [[Dog new] respondsToSelector:@selector(addedLater)] ? (int)(long)[[Dog new] performSelector:@selector(addedLater)] : -1, class_respondsToMethod([Animal class], @selector(addedLater)));
    class_removeMethods([Animal class], &list);
    printf(" removed %d\n", [[Dog new] respondsToSelector:@selector(addedLater)]);
    void *iterator = NULL;
    struct objc_method_list *next;
    int speaks = 0;
    while ((next = class_nextMethodList([Animal class], &iterator)))
        for (int k = 0; k < next->method_count; ++k) speaks += sel_isEqual(next->method_list[k].method_name, @selector(speak));
    printf("lists hold speak %d times\n", speaks);
    Method takes = class_getInstanceMethod([Animal class], @selector(takes:point:count:));
    printf("arguments %d", (int)method_getNumberOfArguments(takes));
    for (int k = 0; k < 6; ++k) {
        const char *type = "none";
        int offset = -1;
        unsigned size = method_getArgumentInfo(takes, k, &type, &offset);
        printf(" %d:%.8s+%d", (int)size, S(type), offset);
    }
    printf("\nselectors: same %d different %d mapped %d %d uid %d\n", sel_isEqual(@selector(speak), sel_getUid("speak")), sel_isEqual(@selector(speak), @selector(place)), sel_isMapped(@selector(speak)),
           sel_isMapped((SEL)(uintptr_t)0x1234), sel_getUid("speak") == @selector(speak));
    unsigned count = 99;
    objc_property_t *properties = protocol_copyPropertyList(@protocol(Speaks), &count);
    printf("protocol properties %u", count);
    for (unsigned k = 0; k < count; ++k) printf(" %s %s", property_getName(properties[k]), property_getAttributes(properties[k]));
    Protocol **all = objc_copyProtocolList(&count);
    int found = 0;
    for (unsigned k = 0; k < count; ++k) found += !strcmp(protocol_getName(all[k]), "Speaks");
    printf(" listed %d ends %d\n", found, all[count] == NULL);
    free(all);
}

static void sends(void)
{
    Dog *dog = [Dog new];
    int frame[5];
    SEL speak = @selector(speak), weight = @selector(weight:), place = @selector(place);
    frame[0] = (int)(long)dog, frame[1] = (int)(long)speak;
    printf("sendv %ld", (long)objc_msgSendv(dog, @selector(speak), 8, (void *)frame));
    frame[1] = (int)(long)weight, frame[2] = 4;
    printf(" double %g", ((double (*)(id, SEL, unsigned, void *))objc_msgSendv_fpret)(dog, @selector(weight:), 12, frame));
    Triple t = {0};
    frame[1] = (int)(long)place;
    ((void (*)(void *, id, SEL, unsigned, void *))objc_msgSendv_stret)(&t, dog, @selector(place), 8, frame);
    printf(" struct %g %g %g\n", t.x, t.y, t.z);
    class_poseAs([Poser class], [Dog class]);
    Dog *posed = [Dog new];
    printf("posed as: speaks %d class %s original %s\n", [posed speak], object_getClassName(posed), class_getName(objc_getOrigClass("Dog")));
    printf("required %s future %s\n", class_getName(objc_getRequiredClass("Animal")), class_getName(objc_getFutureClass("Animal")));
}

static int changed;
static void mutation(id object) { ++changed; }
static int asked;
static int finder(const char *name)
{
    static int inside;
    ++asked;
    if (inside || strcmp(name, "Conjured")) return 0;
    inside = 1;
    objc_registerClassPair(objc_allocateClassPair([NSObject class], "Conjured", 0));
    return 1;
}

static void handlers(void)
{
    objc_setEnumerationMutationHandler(mutation);
    objc_enumerationMutation(@"x");
    printf("mutation handler called %d", changed);
    NSMutableArray *a = [NSMutableArray arrayWithObjects:@"a", @"b", @"c", nil];
    int seen = 0;
    for (id x in a)
        if (++seen == 1) [a addObject:@"d"];
    printf("\nin a loop %d\n", changed > 1);
    objc_setMultithreaded(YES);
    _objc_flush_caches([Dog class]);
    objc_setClassHandler(finder);
    Class conjured = objc_getClass("Conjured");
    printf("class handler made %s asked %d none %d\n", conjured ? class_getName(conjured) : "none", asked > 0, objc_getClass("Nowhere") == Nil);
    objc_exception_functions_t f = {0};
    objc_exception_get_functions(&f);
    printf("exception functions %d %d %d %d %d %d\n", f.version, f.throw_exc != 0, f.try_enter != 0, f.try_exit != 0, f.extract != 0, f.match != 0);
    objc_exception_set_functions(&f);
    @try {
        [NSException raise:@"Mine" format:@"text"];
    } @catch (NSException *e) {
        printf("still catches %s\n", [[e name] UTF8String]);
    }
}

static id global, slot;
static void collector(void)
{
    objc_collect(OBJC_COLLECT_IF_NEEDED);
    objc_setCollectionThreshold(1000000);
    objc_setCollectionRatio(4);
    objc_clear_stack(0);
    objc_startCollectorThread();
    objc_registerThreadWithCollector();
    objc_assertRegisteredThreadWithCollector();
    objc_unregisterThreadWithCollector();
    objc_finalizeOnMainThread([Dog class]);
    printf("collecting %d swaps", objc_collectingEnabled());
    Animal *animal = [Animal new];
    global = @"a";
    printf(" %d", objc_atomicCompareAndSwapGlobal(@"a", @"b", &global));
    printf(" %d", objc_atomicCompareAndSwapGlobalBarrier(@"a", @"c", &global));
    printf(" %s", [global UTF8String]);
    printf(" %d", objc_atomicCompareAndSwapInstanceVariable(nil, @"f", &animal->friend));
    printf(" %d", objc_atomicCompareAndSwapInstanceVariableBarrier(@"f", @"g", &animal->friend));
    printf(" %d", objc_atomicCompareAndSwapPtrBarrier(nil, @"p", &slot));
    printf(" %s %s\n", [animal->friend UTF8String], [slot UTF8String]);
}

struct named { const char *name; int value; };
static uintptr_t by_length(const void *info, const void *data) { return strlen(((const struct named *)data)->name); }

static void hash_tables(void)
{
    NXHashTable *t = NXCreateHashTable(NXStrStructKeyPrototype, 0, NULL);
    struct named one = {"one", 1}, two = {"two", 2}, uno = {"one", 11}, key = {"two", 0};
    printf("insert %d %d", NXHashInsert(t, &one) == NULL, NXHashInsert(t, &two) == NULL);
    struct named *old = NXHashInsert(t, &uno);
    printf(" replaced %d", old ? old->value : -1);
    struct named *found = NXHashGet(t, &key);
    printf(" found %d member %d count %d\n", found ? found->value : -1, NXHashMember(t, &one), NXCountHashTable(t));
    NXHashTable *copy = NXCopyHashTable(t);
    printf("copy same %d", NXCompareHashTables(t, copy));
    NXHashRemove(copy, &key);
    printf(" after removing %d", NXCompareHashTables(t, copy));
    NXResetHashTable(copy);
    printf(" reset %d", NXCountHashTable(copy));
    NXEmptyHashTable(copy);
    printf(" emptied %d\n", NXCountHashTable(copy));
    NXFreeHashTable(copy);
    NXHashTablePrototype own = NXStrStructKeyPrototype;
    own.hash = by_length;
    t = NXCreateHashTableFromZone(own, 4, NULL, malloc_default_zone());
    NXHashInsert(t, &one);
    printf("own hash finds %d ", NXHashGet(t, &uno) != NULL);
    t = NXCreateHashTable(NXPtrPrototype, 0, NULL);
    NXHashInsert(t, &one);
    printf("pointers %d %d ", NXHashGet(t, &one) == &one, NXHashGet(t, &uno) != NULL);
    t = NXCreateHashTable(NXPtrStructKeyPrototype, 0, NULL);
    struct named same = {one.name, 5};
    NXHashInsert(t, &one);
    printf("first field %d\n", NXHashGet(t, &same) == &one);
    printf("equal %d %d strings %d %d hash same %d null %d\n", NXPtrIsEqual(NULL, &one, &one), NXPtrIsEqual(NULL, &one, &two), NXStrIsEqual(NULL, "a", "a"), NXStrIsEqual(NULL, "a", "b"),
           NXStrHash(NULL, "text") == NXStrHash(NULL, "text"), (int)NXStrHash(NULL, NULL));
    printf("pointer hash %x string hash %x %x\n", (unsigned)NXPtrHash(NULL, (void *)0x12345678), (unsigned)NXStrHash(NULL, "abc"), (unsigned)NXStrHash(NULL, "a longer string"));
    char buffer[] = "unique text";
    NXAtom a = NXUniqueString(buffer), b = NXUniqueStringNoCopy("unique text");
    printf("unique %d apart from buffer %d", a == b, a != buffer);
    char *text = NXCopyStringBuffer(buffer), *zoned = NXCopyStringBufferFromZone(buffer, malloc_default_zone());
    printf(" copies %s %s\n", text, zoned);
    NXNoEffectFree(NULL, buffer);
    NXReallyFree(NULL, text);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    classes();
    methods();
    sends();
    handlers();
    collector();
    hash_tables();
    [pool release];
    return 0;
}
