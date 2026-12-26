// class_copyMethodList on guest classes, on host classes and on host classes with guest
// category methods, and conformance to protocols only the guest defines, asked both
// through the runtime functions and by sending conformsToProtocol: to instances and
// classes, which the host answers. Expected output is the same program run natively
// (clang -arch arm64).
#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@protocol GuestBase
- (int)base;
@end

@protocol GuestDerived <GuestBase>
- (int)derived;
@end

@interface Listed : NSObject <GuestDerived>
- (int)base;
- (int)derived;
- (int)third;
+ (int)classSide;
@end

@implementation Listed
- (int)base { return 1; }
- (int)derived { return 2; }
- (int)third { return 3; }
+ (int)classSide { return 4; }
@end

@interface NSException (GuestListed)
- (int)guestListedMethod;
@end

@implementation NSException (GuestListed)
- (int)guestListedMethod { return 7; }
@end

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void print_methods(const char *label, Class cls)
{
    unsigned count = 0;
    Method *list = class_copyMethodList(cls, &count);
    const char *names[64];
    unsigned n = 0;
    for (unsigned k = 0; k < count && n < 64; ++k) names[n++] = sel_getName(method_getName(list[k]));
    qsort(names, n, sizeof(names[0]), compare_names);
    printf("%s %u:", label, count);
    for (unsigned k = 0; k < n; ++k) printf(" %s", names[k]);
    printf(" terminated %d\n", list ? list[count] == NULL : 1);
    free(list);
}

static Method own_method(Class cls, SEL sel)
{
    unsigned count = 0;
    Method *list = class_copyMethodList(cls, &count);
    Method found = NULL;
    for (unsigned k = 0; k < count && !found; ++k)
        if (method_getName(list[k]) == sel) found = list[k];
    free(list);
    return found;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    print_methods("Listed", [Listed class]);
    print_methods("Listed meta", object_getClass([Listed class]));
    unsigned none = 5;
    Method *empty = class_copyMethodList(Nil, &none);
    printf("nil class %d %u\n", empty == NULL, none);

    Method guest = own_method([NSException class], @selector(guestListedMethod));
    Method host = own_method([NSException class], @selector(initWithName:reason:userInfo:));
    Method inherited = own_method([NSException class], @selector(performSelector:));
    printf("NSException own: category %d host %d inherited %d\n", guest != NULL, host != NULL, inherited != NULL);
    if (guest) {
        IMP imp = method_getImplementation(guest);
        NSException *e = [NSException exceptionWithName:@"n" reason:@"r" userInfo:nil];
        printf("category imp %d types %s\n", ((int (*)(id, SEL))imp)(e, @selector(guestListedMethod)),
               method_getTypeEncoding(guest) ? "yes" : "no");
    }
    if (host) printf("host method name %s\n", sel_getName(method_getName(host)));

    Listed *object = [[Listed alloc] init];
    printf("instance conforms derived %d base %d copying %d\n", (int)[object conformsToProtocol:@protocol(GuestDerived)],
           (int)[object conformsToProtocol:@protocol(GuestBase)], (int)[object conformsToProtocol:@protocol(NSCopying)]);
    printf("class conforms derived %d base %d\n", (int)[Listed conformsToProtocol:@protocol(GuestDerived)],
           (int)[Listed conformsToProtocol:@protocol(GuestBase)]);
    printf("runtime conforms derived %d base %d\n", (int)class_conformsToProtocol([Listed class], @protocol(GuestDerived)),
           (int)class_conformsToProtocol([Listed class], @protocol(GuestBase)));
    printf("plain object conforms %d\n", (int)[[[[NSObject alloc] init] autorelease] conformsToProtocol:@protocol(GuestBase)]);
    printf("protocol name %s\n", protocol_getName(@protocol(GuestDerived)));
    [object release];
    [pool release];
    return 0;
}
