#import <AppKit/AppKit.h>
#import <objc/message.h>
#import <objc/runtime.h>

#include <stdlib.h>
#include <string.h>

#include "bridge.h"
#include "cf.h"
#include "objc.h"
#include "objc_internal.h"

static Class concrete_data, cf_data;

static id guest_copy(id object)
{
    Class c = object ? object_getClass(object) : Nil;
    if (!c || (c != concrete_data && c != cf_data) || CFGetAllocator((CFTypeRef)object) == cf_guest_allocator()) return nil;
    if (![object isKindOfClass:[NSMutableData class]]) return nil;
    return (id)CFDataCreateMutableCopy(cf_guest_allocator(), 0, (CFDataRef)object);
}

static id adopt_owned(id object)
{
    id mine = guest_copy(object);
    if (!mine) return object;
    [object release];
    return mine;
}

static id adopt_autoreleased(id object)
{
    id mine = guest_copy(object);
    return mine ? [mine autorelease] : object;
}

@interface NSData (S32Memory)
@end

@implementation NSData (S32Memory)
- (id)s32_guestInitNoCopy:(void *)bytes length:(NSUInteger)length free:(BOOL)release
{
    void (^done)(void *, NSUInteger) = release && bytes && h_in_guest(bytes) ? ^(void *p, NSUInteger n) { (void)n; gfree(h2g(p)); } : nil;
    return adopt_owned([self initWithBytesNoCopy:bytes length:length deallocator:done]);
}

- (id)s32_guestInitNoCopy:(void *)bytes length:(NSUInteger)length
{
    return [self s32_guestInitNoCopy:bytes length:length free:YES];
}

+ (id)s32_guestNoCopy:(void *)bytes length:(NSUInteger)length free:(BOOL)release
{
    return [[[self alloc] s32_guestInitNoCopy:bytes length:length free:release] autorelease];
}

+ (id)s32_guestNoCopy:(void *)bytes length:(NSUInteger)length
{
    return [[[self alloc] s32_guestInitNoCopy:bytes length:length free:YES] autorelease];
}
@end

@interface NSString (S32Memory)
@end

@implementation NSString (S32Memory)
- (id)s32_guestInitNoCopy:(void *)bytes length:(NSUInteger)length encoding:(NSStringEncoding)encoding free:(BOOL)release
{
    if (!release) return [self initWithBytesNoCopy:bytes length:length encoding:encoding freeWhenDone:NO];
    id made = [self initWithBytes:bytes length:length encoding:encoding];
    if (made && bytes) gfree(h2g(bytes));
    return made;
}

- (id)s32_guestInitCharacters:(unichar *)characters length:(NSUInteger)length free:(BOOL)release
{
    if (!release) return [self initWithCharactersNoCopy:characters length:length freeWhenDone:NO];
    id made = [self initWithCharacters:characters length:length];
    if (made && characters) gfree(h2g(characters));
    return made;
}

- (id)s32_guestInitCString:(char *)bytes length:(NSUInteger)length free:(BOOL)release
{
    return [self s32_guestInitNoCopy:bytes length:length encoding:[NSString defaultCStringEncoding] free:release];
}
@end

/* A date the host keeps inside its pointer is never freed, so its handle would never be either, and almost every date a
   program asks for is a new one. */
@interface S32Date : NSDate {
    NSTimeInterval at;
}
@end

@implementation S32Date
- (instancetype)initWithTimeIntervalSinceReferenceDate:(NSTimeInterval)time
{
    if ((self = [super init])) at = time;
    return self;
}

- (NSTimeInterval)timeIntervalSinceReferenceDate { return at; }
- (id)copyWithZone:(NSZone *)zone { return [self retain]; }
@end

static id date_owned(id object)
{
    if (!object || !cf_is_tagged(object) || ![object isKindOfClass:[NSDate class]]) return object;
    return [[S32Date alloc] initWithTimeIntervalSinceReferenceDate:[object timeIntervalSinceReferenceDate]];
}

static id date_autoreleased(id object)
{
    id mine = date_owned(object);
    return mine == object ? object : [mine autorelease];
}

static int inherits(Class cls, const char *name)
{
    for (; cls; cls = class_getSuperclass(cls))
        if (!strcmp(class_getName(cls), name)) return 1;
    return 0;
}

id (*objc_memory_for(Class cls, const char *selector))(id)
{
    if (class_isMetaClass(cls)) {
        if (inherits(cls, "NSDate")) return !strncmp(selector, "date", 4) ? date_autoreleased : !strcmp(selector, "new") ? date_owned : NULL;
        if (!inherits(cls, "NSMutableData")) return NULL;
        return !strncmp(selector, "data", 4) ? adopt_autoreleased : !strcmp(selector, "new") ? adopt_owned : NULL;
    }
    if (inherits(cls, "NSDate")) {
        if (!strncmp(selector, "init", 4) && strcmp(selector, "initialize")) return date_owned;
        return !strcmp(selector, "addTimeInterval:") || !strcmp(selector, "dateByAddingTimeInterval:") ? date_autoreleased : NULL;
    }
    if (!strncmp(selector, "init", 4) && strcmp(selector, "initialize"))
        return inherits(cls, "NSMutableData") || inherits(cls, "_NSPlaceholderData") ? adopt_owned : NULL;
    return !strncmp(selector, "mutableCopy", 11) && inherits(cls, "NSData") ? adopt_owned : NULL;
}

@interface S32Planes : NSObject {
@public
    uint32_t guest;
    uint8_t *last;
    size_t length;
}
@end

@implementation S32Planes
- (void)dealloc
{
    gfree(guest);
    free(last);
    [super dealloc];
}
@end

static char planes_key, mirror_key;
static unsigned char *(*own_data)(id, SEL);

static void sync_planes(NSBitmapImageRep *rep)
{
    S32Planes *m = objc_getAssociatedObject(rep, &mirror_key);
    if (!m) return;
    @synchronized(m) {
        uint8_t *host = own_data(rep, @selector(bitmapData)), *guest = g2h(m->guest);
        if (!host || (size_t)[rep bytesPerPlane] * (size_t)([rep isPlanar] ? [rep numberOfPlanes] : 1) < m->length) return;
        if (memcmp(guest, m->last, m->length)) memcpy(host, guest, m->length);
        else if (memcmp(host, m->last, m->length)) memcpy(guest, host, m->length);
        else return;
        memcpy(m->last, guest, m->length);
    }
}

uint32_t objc_bitmap_planes(id object)
{
    NSBitmapImageRep *rep = object;
    uint8_t *host = own_data ? own_data(rep, @selector(bitmapData)) : [rep bitmapData];
    if (!host) return 0;
    if (h_in_guest(host)) return h2g(host);
    S32Planes *m = objc_getAssociatedObject(rep, &mirror_key);
    if (m) {
        sync_planes(rep);
        return m->guest;
    }
    size_t length = (size_t)[rep bytesPerPlane] * (size_t)([rep isPlanar] ? [rep numberOfPlanes] : 1);
    uint32_t guest = length ? gmalloc(length) : 0;
    uint8_t *last = guest ? malloc(length) : NULL;
    if (!last) {
        if (guest) gfree(guest);
        return 0;
    }
    memcpy(g2h(guest), host, length);
    memcpy(last, host, length);
    m = [[S32Planes alloc] init];
    m->guest = guest;
    m->last = last;
    m->length = length;
    objc_setAssociatedObject(rep, &mirror_key, m, OBJC_ASSOCIATION_RETAIN);
    [m release];
    return guest;
}

uint32_t objc_new_planes(size_t length, id *holder)
{
    uint32_t guest = length ? gcalloc(1, length) : 0;
    if (!guest) return 0;
    S32Planes *m = [[S32Planes alloc] init];
    m->guest = guest;
    m->length = length;
    *holder = m;
    return guest;
}

void objc_keep_planes(id rep, id holder)
{
    if (rep) objc_setAssociatedObject(rep, &planes_key, holder, OBJC_ASSOCIATION_RETAIN);
    [holder release];
}

#define SYNCED(name, result, params, types, args) \
    static result (*own_##name) types; \
    static result synced_##name params \
    { \
        sync_planes(self); \
        return own_##name args; \
    }

SYNCED(cgimage, CGImageRef, (id self, SEL _cmd), (id, SEL), (self, _cmd))
SYNCED(proposed, CGImageRef, (id self, SEL _cmd, NSRect *r, id g, id h), (id, SEL, NSRect *, id, id), (self, _cmd, r, g, h))
SYNCED(draw, BOOL, (id self, SEL _cmd), (id, SEL), (self, _cmd))
SYNCED(get_pixel, void, (id self, SEL _cmd, NSUInteger *p, NSInteger x, NSInteger y), (id, SEL, NSUInteger *, NSInteger, NSInteger), (self, _cmd, p, x, y))
SYNCED(set_pixel, void, (id self, SEL _cmd, NSUInteger *p, NSInteger x, NSInteger y), (id, SEL, NSUInteger *, NSInteger, NSInteger), (self, _cmd, p, x, y))
SYNCED(color_at, id, (id self, SEL _cmd, NSInteger x, NSInteger y), (id, SEL, NSInteger, NSInteger), (self, _cmd, x, y))
SYNCED(set_color, void, (id self, SEL _cmd, id c, NSInteger x, NSInteger y), (id, SEL, id, NSInteger, NSInteger), (self, _cmd, c, x, y))
SYNCED(tiff, id, (id self, SEL _cmd), (id, SEL), (self, _cmd))
SYNCED(tiff_with, id, (id self, SEL _cmd, NSUInteger t, float f), (id, SEL, NSUInteger, float), (self, _cmd, t, f))
SYNCED(as_type, id, (id self, SEL _cmd, NSUInteger t, id p), (id, SEL, NSUInteger, id), (self, _cmd, t, p))
SYNCED(copy, id, (id self, SEL _cmd, NSZone *z), (id, SEL, NSZone *), (self, _cmd, z))
SYNCED(encode, void, (id self, SEL _cmd, id c), (id, SEL, id), (self, _cmd, c))
SYNCED(converted, id, (id self, SEL _cmd, id s, NSInteger i), (id, SEL, id, NSInteger), (self, _cmd, s, i))
SYNCED(retagged, id, (id self, SEL _cmd, id s), (id, SEL, id), (self, _cmd, s))

static IMP replace(Class cls, SEL sel, IMP with)
{
    Method m = class_getInstanceMethod(cls, sel);
    if (!m) return NULL;
    IMP old = method_getImplementation(m);
    if (!class_addMethod(cls, sel, with, method_getTypeEncoding(m))) method_setImplementation(class_getInstanceMethod(cls, sel), with);
    return old;
}

static NSString *data_description(NSData *self, SEL _cmd)
{
    (void)_cmd;
    static const char digits[] = "0123456789abcdef";
    const uint8_t *p = [self bytes];
    size_t n = [self length], at = 0;
    char *text = malloc(n * 2 + n / 4 + 3);
    text[at++] = '<';
    for (size_t k = 0; k < n; ++k) {
        if (k && k % 4 == 0) text[at++] = ' ';
        text[at++] = digits[p[k] >> 4];
        text[at++] = digits[p[k] & 15];
    }
    text[at++] = '>';
    return [[[NSString alloc] initWithBytesNoCopy:text length:at encoding:NSASCIIStringEncoding freeWhenDone:YES] autorelease];
}

void objc_memory_install(void)
{
    concrete_data = objc_getClass("NSConcreteMutableData");
    cf_data = objc_getClass("__NSCFData");
    method_setImplementation(class_getInstanceMethod([NSData class], @selector(description)), (IMP)data_description);
    Class rep = [NSBitmapImageRep class];
    own_data = (unsigned char *(*)(id, SEL))class_getMethodImplementation(rep, @selector(bitmapData));
#define SYNC(name, message) own_##name = (__typeof__(own_##name))replace(rep, @selector(message), (IMP)synced_##name)
    SYNC(cgimage, CGImage);
    SYNC(proposed, CGImageForProposedRect:context:hints:);
    SYNC(draw, draw);
    SYNC(get_pixel, getPixel:atX:y:);
    SYNC(set_pixel, setPixel:atX:y:);
    SYNC(color_at, colorAtX:y:);
    SYNC(set_color, setColor:atX:y:);
    SYNC(tiff, TIFFRepresentation);
    SYNC(tiff_with, TIFFRepresentationUsingCompression:factor:);
    SYNC(as_type, representationUsingType:properties:);
    SYNC(copy, copyWithZone:);
    SYNC(encode, encodeWithCoder:);
    SYNC(converted, bitmapImageRepByConvertingToColorSpace:renderingIntent:);
    SYNC(retagged, bitmapImageRepByRetaggingWithColorSpace:);
}
