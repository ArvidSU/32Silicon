// sdk: 10.6
#import <Foundation/Foundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

@interface Animal : NSObject
+ (int)legs;
- (int)age;
- (NSString *)noise;
@end
@implementation Animal
+ (int)legs { return 4; }
- (int)age { return 1; }
- (NSString *)noise { return @"..."; }
@end

@interface Dog : Animal
- (NSString *)noise;
@end
@implementation Dog
- (NSString *)noise { return @"woof"; }
@end

@interface Tracked : NSObject
@end
static int freed;
@implementation Tracked
- (void)dealloc
{
    ++freed;
    [super dealloc];
}
- (id)copyWithZone:(NSZone *)zone { return [[Tracked alloc] init]; }
@end

static int older(id self, SEL _cmd) { return 9; }
static int oldest(id self, SEL _cmd) { return 30; }
static int six(id self, SEL _cmd) { return 6; }
static int with_argument(id self, SEL _cmd, int a, double b) { return a + (int)b; }

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    Class animal = objc_lookUpClass("Animal"), dog = objc_lookUpClass("Dog");
    printf("lookup %d missing %d null metaclass %d\n", animal == [Animal class], objc_lookUpClass("NoSuchClass") == Nil,
           objc_getMetaClass("NoSuchClass") == nil);
    Class meta = objc_getMetaClass("Animal");
    printf("metaclass %d is meta %d %d name %s\n", meta == object_getClass((id)animal), class_isMetaClass(meta), class_isMetaClass(animal),
           class_getName(meta));

    Method legs = class_getClassMethod(dog, @selector(legs));
    printf("class method %d same as the superclass's %d as instance method %d missing %d\n", legs != NULL,
           legs == class_getClassMethod(animal, @selector(legs)), class_getInstanceMethod(dog, @selector(legs)) != NULL,
           class_getClassMethod(dog, @selector(noise)) != NULL);
    printf("same through the metaclass %d types %s\n", legs == class_getInstanceMethod(meta, @selector(legs)), method_getTypeEncoding(legs));

    Dog *d = [[Dog alloc] init];
    Animal *a = [[Animal alloc] init];
    printf("before: dog %d %s animal %d legs %d\n", [d age], [[d noise] UTF8String], [a age], [Dog legs]);
    IMP added = class_replaceMethod(dog, @selector(age), (IMP)older, "i@:");
    printf("replace inherited: returned %d dog %d animal %d\n", added != NULL, [d age], [a age]);
    IMP previous = class_replaceMethod(dog, @selector(age), (IMP)oldest, "i@:");
    printf("replace own: returned the old one %d dog %d\n", previous == (IMP)older, [d age]);
    previous = class_replaceMethod(animal, @selector(age), (IMP)older, NULL);
    printf("replace compiled: old gives %d animal %d dog %d\n", ((int (*)(id, SEL))previous)(a, @selector(age)), [a age], [d age]);
    class_replaceMethod(meta, @selector(legs), (IMP)six, "i@:");
    printf("replace class method: dog %d\n", [Dog legs]);
    SEL sum = sel_registerName("add:to:");
    class_replaceMethod(animal, sum, (IMP)with_argument, "i@:id");
    printf("replace adds: responds %d result %d signature %u\n", [d respondsToSelector:sum],
           ((int (*)(id, SEL, int, double))objc_msgSend)(d, sum, 3, 4.5), (unsigned)[[d methodSignatureForSelector:sum] numberOfArguments]);

    Class host = objc_lookUpClass("NSMutableArray");
    previous = class_replaceMethod(host, @selector(isProxy), (IMP)six, "c@:");
    printf("replace on a system class: inherited %d", previous != NULL);
    previous = class_replaceMethod(host, @selector(isProxy), (IMP)six, "c@:");
    printf(" own %d\n", previous == (IMP)six);

    Method noise = class_getInstanceMethod(dog, @selector(noise)), quiet = class_getInstanceMethod(animal, @selector(noise));
    IMP woof = method_getImplementation(noise);
    previous = method_setImplementation(noise, method_getImplementation(quiet));
    printf("set implementation: returned the old one %d dog says %s\n", previous == woof, [[d noise] UTF8String]);
    method_setImplementation(noise, woof);
    printf("set back: %s\n", [[d noise] UTF8String]);
    printf("set on null %d\n", method_setImplementation(NULL, woof) == NULL);

    static char key, other;
    Tracked *t = [[Tracked alloc] init];
    objc_setAssociatedObject(d, &key, t, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    printf("associated %d count %u other key %d other object %d\n", objc_getAssociatedObject(d, &key) == t, (unsigned)[t retainCount],
           objc_getAssociatedObject(d, &other) == nil, objc_getAssociatedObject(a, &key) == nil);
    objc_setAssociatedObject(d, &other, t, OBJC_ASSOCIATION_ASSIGN);
    printf("assigned %d count %u\n", objc_getAssociatedObject(d, &other) == t, (unsigned)[t retainCount]);
    objc_setAssociatedObject(d, &other, nil, OBJC_ASSOCIATION_ASSIGN);
    [t release];
    printf("owned by the association: freed %d\n", freed);
    objc_setAssociatedObject(d, &key, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    printf("cleared: freed %d gone %d\n", freed, objc_getAssociatedObject(d, &key) == nil);
    NSMutableString *text = [NSMutableString stringWithString:@"one"];
    objc_setAssociatedObject(d, &key, text, OBJC_ASSOCIATION_COPY);
    [text setString:@"two"];
    printf("copied %s\n", [objc_getAssociatedObject(d, &key) UTF8String]);
    objc_setAssociatedObject(d, &other, [[[Tracked alloc] init] autorelease], OBJC_ASSOCIATION_RETAIN);
    [pool release];
    pool = [[NSAutoreleasePool alloc] init];
    [d release];
    printf("object gone: freed %d\n", freed);
    objc_setAssociatedObject((id)animal, &key, @"on a class", OBJC_ASSOCIATION_RETAIN);
    printf("on a class %s\n", [objc_getAssociatedObject((id)animal, &key) UTF8String]);
    [a release];
    [pool release];
    return 0;
}
