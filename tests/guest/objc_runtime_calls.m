#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#import <objc/hashtable.h>

extern unsigned method_getSizeOfArguments(Method);
extern BOOL objc_collecting_enabled(void), objc_is_finalized(void *), objc_atomicCompareAndSwapPtr(id, id, volatile id *);
extern const char *NXUniqueString(const char *), *NXUniqueStringWithLength(const char *, int);

@protocol Base
- (int)needed:(int)x;
@end
@protocol Extended <Base>
- (void)must;
+ (void)factory;
@optional
- (double)maybe:(float)f with:(id)o;
@property (readonly) int level;
@end
@protocol Late
- (void)late;
@end

@interface Animal : NSObject <Extended> {
    int legs;
    NSString *name;
    double weight;
    char tag;
}
@property int legs;
@property (copy, nonatomic) NSString *name;
@property (readonly, getter=heavy) double weight;
@end
@implementation Animal
@synthesize legs, name, weight;
- (int)needed:(int)x { return x + 1; }
- (void)must {}
+ (void)factory {}
- (int)level { return 7; }
- (double)scale:(double)by from:(float)start { return start * by; }
- (NSRange)span:(int)n { return NSMakeRange(n, n * 2); }
- (NSRect)box { return NSMakeRect(1, 2, 3, 4); }
@end
@interface Animal (More) <Late>
@property (readonly) id extra;
@end
@implementation Animal (More)
- (void)late {}
- (id)extra { return @"extra"; }
@end
@interface Dog : Animal { BOOL barks; }
@end
@implementation Dog
@end

static int compare_text(const void *a, const void *b) { return strcmp(*(const char **)a, *(const char **)b); }
static void show_sorted(const char *title, const char **names, unsigned n)
{
    qsort(names, n, sizeof(char *), compare_text);
    printf("%s %u:", title, n);
    for (unsigned k = 0; k < n; ++k) printf(" %s", names[k]);
    printf("\n");
}

static id made_describe(id self, SEL _cmd) { return [NSString stringWithFormat:@"<made %s %d>", class_getName([self class]), [[self valueForKey:@"count"] intValue]]; }
static int made_add(id self, SEL _cmd, int a, short b) { return a + b; }
static id made_class_method(id self, SEL _cmd) { return NSStringFromSelector(_cmd); }
static BOOL called_initialize;
static void made_initialize(id self, SEL _cmd) { called_initialize = YES; }

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    unsigned n = 99;
    Ivar *ivars = class_copyIvarList([Animal class], &n);
    printf("ivars %u", n);
    for (unsigned k = 0; k < n; ++k) printf(" %s:%s:%d", ivar_getName(ivars[k]), ivar_getTypeEncoding(ivars[k]), (int)ivar_getOffset(ivars[k]));
    printf(" end %d\n", ivars[n] == NULL);
    free(ivars);
    ivars = class_copyIvarList([Dog class], NULL);
    printf("dog %s size %d\n", ivar_getName(ivars[0]), (int)class_getInstanceSize([Dog class]));
    printf("class variable %d\n", class_getClassVariable([Animal class], "nothing") != NULL);

    objc_property_t *props = class_copyPropertyList([Animal class], &n);
    const char *names[64];
    char texts[64][200];
    for (unsigned k = 0; k < n; ++k) {
        snprintf(texts[k], 200, "%s=%s", property_getName(props[k]), property_getAttributes(props[k]));
        names[k] = texts[k];
    }
    show_sorted("properties", names, n);
    objc_property_t p = class_getProperty([Dog class], "name");
    printf("inherited %s none %d\n", property_getAttributes(p), class_getProperty([Dog class], "nope") == NULL);
    props = class_copyPropertyList([Dog class], &n);
    printf("dog properties %u %d\n", n, props == NULL);

    Protocol **protocols = class_copyProtocolList([Animal class], &n);
    for (unsigned k = 0; k < n; ++k) names[k] = protocol_getName(protocols[k]);
    show_sorted("protocols", names, n);
    printf("conforms %d %d %d %d\n", class_conformsToProtocol([Animal class], @protocol(Late)), class_conformsToProtocol([Animal class], @protocol(Base)),
           class_conformsToProtocol([Dog class], @protocol(Extended)), [[[Dog new] autorelease] conformsToProtocol:@protocol(Base)]);
    printf("protocol conforms %d %d equal %d %d\n", protocol_conformsToProtocol(@protocol(Extended), @protocol(Base)), protocol_conformsToProtocol(@protocol(Base), @protocol(Extended)),
           protocol_isEqual(@protocol(Base), @protocol(Base)), protocol_isEqual(@protocol(Base), @protocol(Late)));
    protocols = protocol_copyProtocolList(@protocol(Extended), &n);
    printf("inner %u %s\n", n, protocol_getName(protocols[0]));
    for (int k = 0; k < 4; ++k) {
        struct objc_method_description *d = protocol_copyMethodDescriptionList(@protocol(Extended), k < 2, k % 2, &n);
        printf("methods required %d instance %d count %u", k < 2, k % 2, n);
        for (unsigned j = 0; j < n; ++j) printf(" %s:%s", sel_getName(d[j].name), d[j].types);
        printf("\n");
    }
    struct objc_method_description d = protocol_getMethodDescription(@protocol(Extended), @selector(must), YES, YES);
    printf("description %s %s", sel_getName(d.name), d.types);
    d = protocol_getMethodDescription(@protocol(Extended), @selector(needed:), YES, YES);
    printf(" inherited %d", d.name != NULL);
    d = protocol_getMethodDescription(@protocol(Extended), @selector(must), NO, YES);
    printf(" optional %d\n", d.name != NULL);
    p = protocol_getProperty(@protocol(Extended), "level", YES, YES);
    printf("protocol property %s\n", p ? property_getAttributes(p) : "none");
    printf("system protocol %d\n", objc_getProtocol("NSCoding") != NULL);
    printf("add protocol %d again %d now %d\n", class_addProtocol([Dog class], @protocol(NSCoding)), class_addProtocol([Dog class], @protocol(NSCoding)), [Dog conformsToProtocol:@protocol(NSCoding)]);

    Method m = class_getInstanceMethod([Animal class], @selector(scale:from:));
    char type[20];
    method_getReturnType(m, type, sizeof(type));
    printf("scale %u returns %s", method_getNumberOfArguments(m), type);
    for (int k = 0; k < 5; ++k) {
        char *copy = method_copyArgumentType(m, k);
        memset(type, 'x', sizeof(type));
        method_getArgumentType(m, k, type, sizeof(type));
        printf(" %s/%d", copy ? copy : "null", type[0] == 'x' ? -1 : type[0]);
        free(copy);
    }
    char *result = method_copyReturnType(m);
    printf(" %s bytes %u\n", result, method_getSizeOfArguments(m));
    printf("description of method %s\n", method_getDescription(m)->types);
    Animal *a = [[Animal new] autorelease];
    printf("invoke %d", ((int (*)(id, Method, int))method_invoke)(a, class_getInstanceMethod([Animal class], @selector(needed:)), 41));
    printf(" %g", ((double (*)(id, Method, double, float))method_invoke)(a, m, 2.5, 3));
    NSRect box = ((NSRect (*)(id, Method))method_invoke_stret)(a, class_getInstanceMethod([Animal class], @selector(box)));
    NSRange range = ((NSRange (*)(id, Method, int))method_invoke)(a, class_getInstanceMethod([Animal class], @selector(span:)), 5);
    printf(" %g %g %u %u\n", box.origin.x, box.size.height, range.location, range.length);

    a.legs = 4;
    Ivar legs = class_getInstanceVariable([Animal class], "name");
    object_setIvar(a, legs, @"Rex");
    printf("ivar %s", [object_getIvar(a, legs) UTF8String]);
    Animal *copy = object_copy(a, class_getInstanceSize([Animal class]));
    printf(" copy %d %d %d", copy != a, copy.legs, [copy class] == [Animal class]);
    copy.legs = 5;
    printf(" separate %d %d", a.legs, copy.legs);
    printf(" dispose %d\n", object_dispose(copy) == nil);
    Animal *again = NSCopyObject(a, 0, NULL);
    printf("NSCopyObject %d %d\n", again.legs, again.name == a.name);
    id roomy = NSAllocateObject([Animal class], 64, NULL);
    char *space = object_getIndexedIvars(roomy);
    memset(space, 7, 64);
    printf("extra bytes %d\n", (int)(space - (char *)roomy));

    Class made = objc_allocateClassPair([NSObject class], "Made", 0);
    printf("allocate %d found early %d", made != Nil, objc_getClass("Made") != nil);
    BOOL first = class_addIvar(made, "count", sizeof(int), 2, "i");
    BOOL flag = class_addIvar(made, "flag", 1, 0, "c"), wide = class_addIvar(made, "wide", 8, 2, "d"), twice = class_addIvar(made, "flag", 1, 0, "c");
    printf(" ivars %d %d %d twice %d size %d", first, flag, wide, twice, (int)class_getInstanceSize(made));
    printf(" offsets %d %d %d\n", (int)ivar_getOffset(class_getInstanceVariable(made, "count")), (int)ivar_getOffset(class_getInstanceVariable(made, "flag")), (int)ivar_getOffset(class_getInstanceVariable(made, "wide")));
    BOOL m1 = class_addMethod(made, @selector(description), (IMP)made_describe, "@@:"), m2 = class_addMethod(made, @selector(add:to:), (IMP)made_add, "i@:is");
    BOOL m3 = class_addMethod(made, @selector(description), (IMP)made_describe, "@@:");
    class_addMethod(object_getClass(made), @selector(made), (IMP)made_class_method, "@@:");
    class_addMethod(object_getClass(made), @selector(initialize), (IMP)made_initialize, "v@:");
    printf("methods %d %d %d protocol %d responds %d\n", m1, m2, m3, class_addProtocol(made, @protocol(Late)), class_respondsToSelector(made, @selector(hash)));
    objc_registerClassPair(made);
    printf("registered %d super %s name %s late ivar %d\n", objc_getClass("Made") == (id)made, class_getName(class_getSuperclass(made)), class_getName(made), class_addIvar(made, "late", 4, 2, "i"));
    printf("second pair %d\n", objc_allocateClassPair([NSObject class], "Made", 0) != Nil);
    id object = [[made alloc] init];
    [object setValue:[NSNumber numberWithInt:12] forKey:@"count"];
    printf("%s initialized %d", [[object description] UTF8String], called_initialize);
    printf(" add %d class %s conforms %d\n", ((int (*)(id, SEL, int, short))objc_msgSend)(object, @selector(add:to:), 30, 12), [((id (*)(id, SEL))objc_msgSend)(made, @selector(made)) UTF8String], [object conformsToProtocol:@protocol(Late)]);
    NSArray *holder = [NSArray arrayWithObject:object];
    printf("%s", [[[[holder description] componentsSeparatedByString:@"\n"] objectAtIndex:1] UTF8String]);
    printf(" kind %d member %d\n", [object isKindOfClass:[NSObject class]], [object isMemberOfClass:made]);
    Class sub = objc_allocateClassPair(made, "MadeSub", 0);
    class_addIvar(sub, "more", sizeof(id), 2, "@");
    objc_registerClassPair(sub);
    id child = [[sub alloc] init];
    printf("sub %s size %d %s\n", [[child description] UTF8String], (int)class_getInstanceSize(sub), class_getName([child superclass]));
    Class of_animal = objc_allocateClassPair([Dog class], "Puppy", 0);
    objc_registerClassPair(of_animal);
    Dog *puppy = [[of_animal alloc] init];
    puppy.legs = 3;
    printf("puppy %d %d %s\n", puppy.legs, [puppy needed:1], [NSStringFromClass([puppy class]) UTF8String]);
    IMP old = class_replaceMethod(of_animal, @selector(needed:), (IMP)made_add, "i@:i");
    printf("replaced %d %d\n", old == class_getMethodImplementation([Animal class], @selector(needed:)), [puppy needed:1] != 2);
    [object release];
    [child release];
    objc_disposeClassPair(sub);
    printf("disposed %d\n", objc_getClass("MadeSub") == nil);
    printf("allocate no name %d\n", objc_allocateClassPair([NSObject class], "Animal", 0) == Nil);

    printf("names %s %s\n", strrchr(class_getImageName([NSString class]), '/'), strrchr(class_getImageName([Animal class]), '/') ? "own" : "none");
    const char *image = class_getImageName([Animal class]);
    const char **classes = objc_copyClassNamesForImage(image, &n);
    show_sorted("classes", classes, n);
    const char **images = objc_copyImageNames(&n);
    int mine = 0;
    for (unsigned k = 0; k < n; ++k) mine += !strcmp(images[k], image);
    printf("own image %d\n", mine);
    printf("collecting %d finalized %d\n", objc_collecting_enabled(), objc_is_finalized(a));
    id slot = nil;
    printf("swap %d %d %d\n", objc_atomicCompareAndSwapPtr(nil, a, &slot), objc_atomicCompareAndSwapPtr(nil, a, &slot), slot == a);

    NXHashTable *table = NXCreateHashTable(NXStrPrototype, 0, NULL);
    printf("hash insert %d", NXHashInsert(table, "one") == NULL);
    NXHashInsert(table, "two");
    NXHashInsert(table, "three");
    char other[] = "one";
    printf(" again %s absent %s", (char *)NXHashInsert(table, other), (char *)NXHashInsertIfAbsent(table, "four"));
    printf(" count %u member %d %d get %d", NXCountHashTable(table), NXHashMember(table, "two"), NXHashMember(table, "ten"), NXHashGet(table, "one") == other);
    printf(" remove %s left %u\n", (char *)NXHashRemove(table, "two"), NXCountHashTable(table));
    NXHashState state = NXInitHashState(table);
    void *item;
    for (n = 0; NXNextHashState(table, &state, &item);) names[n++] = item;
    show_sorted("items", names, n);
    NXFreeHashTable(table);
    printf("unique %d %d\n", NXUniqueString("abc") == NXUniqueString(other + 3) , NXUniqueString("abc") == NXUniqueStringWithLength("abcd", 3));
    [pool drain];
    return 0;
}
