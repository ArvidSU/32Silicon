// sdk: 10.6
#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <pthread.h>

/* what a compiler inserts for automatic reference counting and newer runtime calls; no header declares them */
extern id objc_retain(id), objc_autorelease(id), objc_retainAutorelease(id), objc_autoreleaseReturnValue(id);
extern id objc_retainAutoreleaseReturnValue(id), objc_retainAutoreleasedReturnValue(id), objc_unsafeClaimAutoreleasedReturnValue(id);
extern id objc_retainBlock(id), objc_initWeak(id *, id), objc_storeWeak(id *, id), objc_loadWeak(id *), objc_loadWeakRetained(id *);
extern id objc_alloc(Class), objc_allocWithZone(Class), objc_alloc_init(Class), objc_opt_new(Class), objc_opt_self(id);
extern void objc_release(id), objc_storeStrong(id *, id), objc_destroyWeak(id *), objc_copyWeak(id *, id *), objc_moveWeak(id *, id *);
extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *);
extern void objc_setProperty_nonatomic(id, SEL, id, ptrdiff_t), objc_setProperty_atomic(id, SEL, id, ptrdiff_t);
extern void objc_setProperty_nonatomic_copy(id, SEL, id, ptrdiff_t), objc_setProperty_atomic_copy(id, SEL, id, ptrdiff_t);
extern BOOL objc_opt_isKindOfClass(id, Class), objc_opt_respondsToSelector(id, SEL), object_isClass(id);
extern Class objc_opt_class(id);
extern Class *objc_copyClassList(unsigned *);
extern IMP imp_implementationWithBlock(id);
extern id imp_getBlock(IMP);
extern BOOL imp_removeBlock(IMP);
extern char *property_copyAttributeValue(objc_property_t, const char *);
typedef struct { const char *name, *value; } attribute;
extern attribute *property_copyAttributeList(objc_property_t, unsigned *);

static int freed;

@interface Thing : NSObject {
@public
    id held;
    int number;
}
@property (nonatomic, copy, getter=isNamed) NSString *title;
@property (nonatomic, assign) int number;
@end

@implementation Thing
@synthesize title = held, number;
- (void)dealloc
{
    ++freed;
    [held release];
    [super dealloc];
}
@end

struct big { double a, b, c; };
@interface Thing (Added)
- (int)sum:(int)a with:(int)b;
- (struct big)scaled:(double)by;
@end

static void strong(void)
{
    Thing *a = objc_alloc_init([Thing class]), *b = objc_opt_new([Thing class]);
    printf("counts %d", (int)[a retainCount]);
    printf(" %d", (int)[objc_retain(a) retainCount]);
    objc_release(a);
    printf(" %d\n", (int)[a retainCount]);
    id slot = nil;
    objc_storeStrong(&slot, a);
    printf("stored %d %d\n", slot == a, (int)[a retainCount]);
    objc_storeStrong(&slot, a);
    printf("again %d\n", (int)[a retainCount]);
    objc_storeStrong(&slot, b);
    printf("replaced %d %d\n", (int)[a retainCount], (int)[b retainCount]);
    objc_storeStrong(&slot, nil);
    objc_release(a);
    objc_release(b);
    objc_release(nil);
    printf("nil %d, freed %d\n", objc_retain(nil) == nil, freed);
}

static void pools(void)
{
    freed = 0;
    void *outer = objc_autoreleasePoolPush(), *inner = objc_autoreleasePoolPush();
    objc_autorelease(objc_alloc_init([Thing class]));
    Thing *kept = objc_retainAutoreleasedReturnValue(objc_autoreleaseReturnValue([[Thing alloc] init]));
    Thing *claimed = objc_unsafeClaimAutoreleasedReturnValue(objc_autoreleaseReturnValue([[Thing alloc] init]));
    printf("before %d %d\n", freed, claimed != nil);
    objc_autoreleasePoolPop(inner);
    printf("inner %d kept %d\n", freed, (int)[kept retainCount]);
    objc_retainAutorelease(kept);
    objc_retainAutoreleaseReturnValue(kept);
    printf("twice %d\n", (int)[kept retainCount]);
    objc_autoreleasePoolPop(outer);
    printf("outer %d\n", (int)[kept retainCount]);
    objc_release(kept);
    printf("all %d\n", freed);
}

static void *drop(void *object)
{
    objc_release(object);
    return NULL;
}

static void weak(id object, const char *what)
{
    id a = nil, b = nil, c = (id)0x1234;
    void *pool = objc_autoreleasePoolPush();
    printf("%s: made %d", what, objc_initWeak(&a, object) == object);
    printf(" loaded %d", objc_loadWeak(&a) == object);
    id mine = objc_loadWeakRetained(&a);
    printf(" retained %d", mine == object);
    objc_release(mine);
    objc_initWeak(&c, nil);
    objc_copyWeak(&b, &a);
    objc_moveWeak(&c, &a);
    printf(" copied %d moved %d %d\n", b == object, c == object, a == nil);
    objc_autoreleasePoolPop(pool);
    pthread_t t;
    pthread_create(&t, NULL, drop, object);
    pthread_join(t, NULL);
    printf("%s: gone %d %d", what, objc_loadWeakRetained(&b) == nil, objc_loadWeak(&c) == nil);
    printf(" cleared %d\n", b == nil && c == nil);
    objc_storeWeak(&b, [NSNull null]);
    printf("%s: reused %d\n", what, objc_loadWeak(&b) == [NSNull null]);
    objc_destroyWeak(&b);
    objc_destroyWeak(&c);
}

static void properties(void)
{
    Thing *t = [[Thing alloc] init];
    NSMutableString *text = [NSMutableString stringWithString:@"one"];
    ptrdiff_t at = (char *)&t->held - (char *)t;
    objc_setProperty_nonatomic(t, @selector(setTitle:), text, at);
    printf("same %d", t->held == text);
    objc_setProperty_atomic(t, @selector(setTitle:), text, at);
    printf(" %d", t->held == text);
    objc_setProperty_nonatomic_copy(t, @selector(setTitle:), text, at);
    printf(" copy %d %d", t->held != text, [t->held isEqualToString:@"one"]);
    objc_setProperty_atomic_copy(t, @selector(setTitle:), text, at);
    [text setString:@"two"];
    printf(" %s\n", [t->held UTF8String]);
    objc_property_t title = class_getProperty([Thing class], "title");
    char *type = property_copyAttributeValue(title, "T"), *getter = property_copyAttributeValue(title, "G");
    char *copy = property_copyAttributeValue(title, "C"), *none = property_copyAttributeValue(title, "R");
    printf("T=%s G=%s C=%s R=%s\n", type, getter, copy && !*copy ? "(empty)" : "?", none ? none : "(none)");
    free(type), free(getter), free(copy);
    unsigned count;
    attribute *list = property_copyAttributeList(class_getProperty([Thing class], "number"), &count);
    for (unsigned k = 0; k < count; ++k) printf("%s=%s ", list[k].name, list[k].value);
    printf("%u %d\n", count, list[count].name == NULL);
    free(list);
    [t release];
}

static void blocks(void)
{
    int base = 100;
    id block = ^(id self, int a, int b) { return base + a * b + ((Thing *)self)->number; };
    IMP imp = imp_implementationWithBlock(block);
    Thing *t = [[Thing alloc] init];
    t->number = 1000;
    class_addMethod([Thing class], @selector(sum:with:), imp, "i16@0:4i8i12");
    printf("sum %d block %d\n", [t sum:6 with:7], imp_getBlock(imp) != nil);
    IMP large = imp_implementationWithBlock(^(id self, double by) {
        return (struct big){by, by * base, by * ((Thing *)self)->number};
    });
    class_addMethod([Thing class], @selector(scaled:), large, "{big=ddd}16@0:4d8");
    struct big r = [t scaled:1.5];
    printf("scaled %g %g %g\n", r.a, r.b, r.c);
    printf("performed %d\n", [t respondsToSelector:@selector(sum:with:)]);
    printf("removed %d other %d\n", imp_removeBlock(imp), imp_getBlock((IMP)printf) == nil);
    id kept = objc_retainBlock(block);
    printf("block %d\n", ((int (^)(id, int, int))kept)(t, 2, 3));
    objc_release(kept);
    [t release];
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    strong();
    pools();
    weak([[Thing alloc] init], "ours");
    weak([[NSObject alloc] init], "system");
    properties();
    blocks();
    Thing *t = objc_allocWithZone([Thing class]);
    t = [t init];
    printf("self %d class %d kind %d %d responds %d %d\n", objc_opt_self(t) == t, objc_opt_class(t) == [Thing class],
           objc_opt_isKindOfClass(t, [NSObject class]), objc_opt_isKindOfClass(t, [NSString class]),
           objc_opt_respondsToSelector(t, @selector(title)), objc_opt_respondsToSelector(t, @selector(count)));
    printf("is class %d %d %d\n", object_isClass([Thing class]), object_isClass(t), object_isClass(nil));
    [t release];
    unsigned count;
    Class *list = objc_copyClassList(&count);
    int found = 0;
    for (unsigned k = 0; k < count; ++k) found |= list[k] == [Thing class];
    printf("listed %d ended %d\n", found, list[count] == Nil);
    free(list);
    [pool drain];
    return 0;
}
