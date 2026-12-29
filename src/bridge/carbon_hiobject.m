#import "carbon_ui.h"
#include "cf.h"

#include <objc/runtime.h>

#include "../log.h"

static struct hiclass *classes;
static CFMutableDictionaryRef objects;
static struct hiclass *root_class;
static uint32_t application_object;

static void ensure_classes(void);
void carbon_help_object_destroyed(uint32_t ref);
static int32_t object_builtin(uint32_t target, uint32_t event, void *data);

@implementation S32HIObject
- (id)retain
{
    struct hiobject *o = self.hi;
    if (o && !o->destroyed) ++o->refs;
    return self;
}
- (oneway void)release
{
    struct hiobject *o = self.hi;
    if (o) hiobject_release(o);
}
- (NSUInteger)retainCount
{
    struct hiobject *o = self.hi;
    return o && !o->destroyed ? (NSUInteger)o->refs : 0;
}
- (BOOL)isEqual:(id)other
{
    if (other == self) return YES;
    struct hiobject *o = self.hi;
    if (!o || o->destroyed || ![other isKindOfClass:[S32HIObject class]]) return NO;
    struct hiobject *b = ((S32HIObject *)other).hi;
    if (!b) return NO;
    uint32_t event = carbon_event_create(kEventClassHIObject, kEventHIObjectIsEqual, nil);
    carbon_event_set_param(event, kEventParamDirectObject, typeHIObjectRef, 4, &b->ref);
    carbon_send(event, o->target, 0);
    uint8_t result = 0;
    carbon_event_get_param(event, kEventParamResult, typeBoolean, 1, &result);
    carbon_event_release(event);
    return result != 0;
}
- (NSUInteger)hash
{
    struct hiobject *o = self.hi;
    return o ? o->ref : 0;
}
- (NSString *)description
{
    struct hiobject *o = self.hi;
    NSString *cls = o && o->cls ? (NSString *)o->cls->id : @"?";
    return [NSString stringWithFormat:@"<HIObject 0x%08x [%@]>", o ? o->ref : 0, cls];
}
@end

uint32_t s32_guest_type_id_archive(const void *host);
uint32_t pad_type_id(const void *object);

uint32_t s32_guest_type_id(const void *host)
{
    id object = (id)host;
    if (!host || cf_is_tagged(host)) return 0;
    if (object_getClass(object) && [object isKindOfClass:[S32HIObject class]]) return TYPE_ID_HIOBJECT;
    uint32_t pad = pad_type_id(host);
    return pad ? pad : s32_guest_type_id_archive(host);
}

struct hiclass *hiclass_root(void)
{
    ensure_classes();
    return root_class;
}

struct hiclass *hiclass_find(CFStringRef id)
{
    ensure_classes();
    if (!id) return NULL;
    for (struct hiclass *c = classes; c; c = c->next) {
        if (c->registered && CFEqual(c->id, id)) return c;
    }
    return NULL;
}

struct hiclass *hiclass_for_ref(uint32_t ref)
{
    if (!ref) return NULL;
    for (struct hiclass *c = classes; c; c = c->next) {
        if (c->ref == ref && c->registered) return c;
    }
    return NULL;
}

int hiclass_is(struct hiclass *cls, CFStringRef id)
{
    for (struct hiclass *c = cls; c; c = c->base) {
        if (CFEqual(c->id, id)) return 1;
    }
    return 0;
}

static struct hiclass *new_class(CFStringRef id, struct hiclass *base)
{
    struct hiclass *c = calloc(1, sizeof(*c));
    c->id = CFStringCreateCopy(NULL, id);
    c->base = base;
    c->depth = base ? base->depth + 1 : 0;
    c->registered = 1;
    c->ref = handle_for_opaque(c);
    if (base) ++base->subclasses;
    struct hiclass **link = &classes;
    while (*link) link = &(*link)->next;
    *link = c;
    return c;
}

struct hiclass *hiclass_builtin(CFStringRef id, struct hiclass *base, int kind)
{
    struct hiclass *c = hiclass_find(id);
    if (c) return c;
    c = new_class(id, base ? base : root_class);
    c->builtin = 1;
    c->kind = kind;
    return c;
}

static void ensure_classes(void)
{
    if (root_class) return;
    root_class = new_class(CFSTR("com.apple.hiobject"), NULL);
    root_class->builtin = 1;
    objects = CFDictionaryCreateMutable(NULL, 0, NULL, NULL);
    hiclass_builtin(CFSTR("com.apple.hiwindow"), root_class, HI_WINDOW);
    hiclass_builtin(kHIViewClassID, root_class, HI_VIEW);
    hiclass_builtin(CFSTR("com.apple.HIMenu"), root_class, HI_MENU)->abstract = 1;
    hiclass_builtin(CFSTR("com.apple.hitoolbar"), root_class, HI_TOOLBAR);
    hiclass_builtin(kHIToolbarItemClassID, root_class, HI_TOOLBAR_ITEM);
    hiclass_builtin(kHIApplicationClassID, root_class, HI_APPLICATION);
}

struct hiobject *hiobject_any(uint32_t ref)
{
    if (!ref || !objects) return NULL;
    return (struct hiobject *)CFDictionaryGetValue(objects, (const void *)(uintptr_t)ref);
}

struct hiobject *hiobject_live(uint32_t ref)
{
    struct hiobject *o = hiobject_any(ref);
    return o && !o->destroyed ? o : NULL;
}

struct hiobject *hiobject_for_target(uint32_t target)
{
    uint32_t object = carbon_target_object(target);
    struct hiobject *o = hiobject_live(object);
    return o && o->target == target ? o : NULL;
}

void *hiobject_instance(struct hiobject *o, CFStringRef id)
{
    if (!o) return NULL;
    for (struct hiclass *c = o->cls; c; c = c->base) {
        if (CFEqual(c->id, id)) return (void *)(uintptr_t)(o->instance ? o->instance[c->depth] : 0);
    }
    return NULL;
}

static struct hiobject *make_object(struct hiclass *cls, int kind, void *family, uint32_t parent)
{
    ensure_classes();
    struct hiobject *o = calloc(1, sizeof(*o));
    o->cls = cls;
    o->kind = kind;
    o->family = family;
    o->refs = 1;
    o->archiving_ignored = 1;
    o->instance = calloc((size_t)cls->depth + 1, sizeof(*o->instance));
    S32HIObject *ns = [[S32HIObject alloc] init];
    ns.hi = o;
    o->ns = ns;
    o->ref = s32_cf_to_guest(ns);
    CFDictionarySetValue(objects, (const void *)(uintptr_t)o->ref, o);
    o->target = carbon_target_new(o->ref, parent);
    carbon_target_set_builtin(o->target, object_builtin, o);
    for (struct hiclass *c = cls; c; c = c->base) ++c->instances;
    return o;
}

struct hiobject *hiobject_new(struct hiclass *cls, int kind, void *family, uint32_t parent_target)
{
    ensure_classes();
    return make_object(cls ? cls : root_class, kind, family, parent_target);
}

static void destruct_classes(struct hiobject *o, struct hiclass *from)
{
    for (struct hiclass *c = from; c; c = c->base) {
        if (c->host_destruct) c->host_destruct(o);
        if (!c->construct) continue;
        uint32_t event = carbon_event_create(kEventClassHIObject, kEventHIObjectDestruct, nil);
        uint32_t args[3] = {0, event, o->instance[c->depth]};
        cpu_call(c->construct, args, 3);
        carbon_event_release(event);
    }
}

static void release_delegates(struct hiobject *o)
{
    for (int side = 0; side < 2; ++side) {
        struct hiobject **list = o->delegates[side];
        int n = o->ndelegates[side];
        o->delegates[side] = NULL;
        o->ndelegates[side] = 0;
        for (int k = 0; k < n; ++k) {
            list[k]->delegate_of = NULL;
            hiobject_release(list[k]);
        }
        free(list);
    }
}

static void destroy(struct hiobject *o)
{
    if (o->destroying || o->destroyed) return;
    o->destroying = 1;
    o->refs = 1;
    if (o->teardown) o->teardown(o);
    carbon_help_object_destroyed(o->ref);
    destruct_classes(o, o->cls);
    release_delegates(o);
    for (struct hiclass *c = o->cls; c; c = c->base) --c->instances;
    carbon_target_free(o->target);
    o->target = 0;
    if (o->custom_archive) CFRelease(o->custom_archive);
    o->custom_archive = NULL;
    o->refs = 0;
    o->destroyed = 1;
    if (application_object == o->ref) application_object = 0;
}

void hiobject_retain(struct hiobject *o)
{
    if (o && !o->destroyed) ++o->refs;
}

void hiobject_release(struct hiobject *o)
{
    if (!o || o->destroyed || o->destroying) return;
    if (--o->refs <= 0) destroy(o);
}

int hiobject_retain_count(struct hiobject *o)
{
    return o && !o->destroyed ? o->refs : 0;
}

static int32_t object_builtin(uint32_t target, uint32_t event, void *data)
{
    (void)target;
    struct hiobject *o = data;
    if (carbon_event_class(event) != kEventClassHIObject || !o || o->destroyed) return eventNotHandledErr;
    switch (carbon_event_kind(event)) {
    case kEventHIObjectIsEqual: {
        uint32_t other = 0;
        carbon_event_get_param(event, kEventParamDirectObject, typeHIObjectRef, 4, &other);
        uint8_t equal = other == o->ref;
        carbon_event_set_param(event, kEventParamResult, typeBoolean, 1, &equal);
        return noErr;
    }
    case kEventHIObjectInitialize:
        for (int depth = o->cls->depth; depth >= 0; --depth) {
            struct hiclass *c = o->cls;
            while (c && c->depth != depth) c = c->base;
            if (c && c->host_initialize) {
                int32_t status = c->host_initialize(o, event);
                if (status != noErr) return status;
            }
        }
        return noErr;
    case kEventHIObjectEncode:
    case kEventHIObjectPrintDebugInfo:
    case kEventHIObjectCreatedFromArchive:
        return noErr;
    default:
        return eventNotHandledErr;
    }
}

int32_t hiobject_default_handler(struct hiobject *o, uint32_t event)
{
    return o ? object_builtin(o->target, event, o) : eventNotHandledErr;
}

int32_t hiobject_create(CFStringRef id, uint32_t init_event, struct hiobject **out)
{
    ensure_classes();
    *out = NULL;
    struct hiclass *cls = hiclass_find(id);
    if (!cls) return paramErr;
    if (cls->abstract || (!cls->construct && !cls->builtin)) return hiObjectClassIsAbstractErr;
    if (init_event && (carbon_event_class(init_event) != kEventClassHIObject ||
                       carbon_event_kind(init_event) != kEventHIObjectInitialize))
        return paramErr;
    struct hiclass *chain[64];
    int n = 0;
    for (struct hiclass *c = cls; c && n < 64; c = c->base) chain[n++] = c;
    int kind = HI_CUSTOM;
    for (int k = 0; k < n; ++k) {
        if (chain[k]->kind != HI_CUSTOM) {
            kind = chain[k]->kind;
            break;
        }
    }
    struct hiobject *o = make_object(cls, kind, NULL, 0);
    struct hiclass *last = NULL;
    int32_t status = noErr;
    for (int k = n - 1; k >= 0 && status == noErr; --k) {
        struct hiclass *c = chain[k];
        if (c->host_construct) {
            status = c->host_construct(o);
            if (status != noErr) break;
        }
        if (c->construct) {
            uint32_t event = carbon_event_create(kEventClassHIObject, kEventHIObjectConstruct, nil);
            carbon_event_set_param(event, kEventParamHIObjectInstance, typeHIObjectRef, 4, &o->ref);
            uint32_t args[3] = {0, event, c->data};
            status = (int32_t)(uint32_t)cpu_call(c->construct, args, 3);
            uint32_t instance = 0;
            if (status == noErr && !carbon_event_get_param(event, kEventParamHIObjectInstance, typeVoidPtr, 4, &instance))
                status = paramErr;
            carbon_event_release(event);
            if (status != noErr) break;
            o->instance[c->depth] = instance;
            carbon_install_handler(o->target, c->construct, c->nevents, c->events, instance, 1, NULL);
        }
        last = c;
    }
    if (status != noErr) {
        if (last) destruct_classes(o, last);
        o->destroying = 1;
        for (struct hiclass *c = o->cls; c; c = c->base) --c->instances;
        carbon_target_free(o->target);
        o->refs = 0;
        o->destroyed = 1;
        return status;
    }
    uint32_t event = init_event;
    if (!event) event = carbon_event_create(kEventClassHIObject, kEventHIObjectInitialize, nil);
    status = carbon_send(event, o->target, kEventTargetDontPropagate);
    if (!init_event) carbon_event_release(event);
    if (status == eventNotHandledErr) status = noErr;
    if (status != noErr) {
        o->refs = 1;
        hiobject_release(o);
        return status;
    }
    *out = o;
    return noErr;
}

uint32_t hiobject_application(void)
{
    ensure_classes();
    if (!application_object) {
        struct hiobject *o = make_object(hiclass_find(kHIApplicationClassID), HI_APPLICATION, NULL, 0);
        carbon_target_free(o->target);
        o->target = carbon_application_target();
        o->refs = 1 << 30;
        application_object = o->ref;
    }
    return application_object;
}

static CFStringRef guest_string(uint32_t value)
{
    CFTypeRef s = s32_cf_from_guest(value);
    return s && CFGetTypeID(s) == CFStringGetTypeID() ? (CFStringRef)s : NULL;
}

BRIDGE(b_HIObjectRegisterSubclass)
{
    ensure_classes();
    CFStringRef id = guest_string(A(c, 0));
    if (A(c, 7)) gw32(A(c, 7), 0);
    if (!id || A(c, 2) != 0) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (hiclass_find(id)) {
        R32(c, (uint32_t)hiObjectClassExistsErr);
        return;
    }
    struct hiclass *base = root_class;
    if (A(c, 1)) {
        CFStringRef base_id = guest_string(A(c, 1));
        base = base_id ? hiclass_find(base_id) : NULL;
        if (!base) {
            R32(c, (uint32_t)paramErr);
            return;
        }
    }
    struct hiclass *cls = new_class(id, base);
    cls->construct = A(c, 3);
    cls->nevents = A(c, 4);
    cls->events = calloc(cls->nevents ? cls->nevents * 2 : 1, 4);
    for (uint32_t k = 0; k < 2 * cls->nevents; ++k) cls->events[k] = gr32(A(c, 5) + 4 * k);
    cls->data = A(c, 6);
    if (A(c, 7)) gw32(A(c, 7), cls->ref);
    R32(c, noErr);
}

BRIDGE(b_HIObjectUnregisterClass)
{
    struct hiclass *cls = hiclass_for_ref(A(c, 0));
    if (!cls || cls->builtin) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (cls->instances > 0) {
        R32(c, (uint32_t)hiObjectClassHasInstancesErr);
        return;
    }
    if (cls->subclasses > 0) {
        R32(c, (uint32_t)hiObjectClassHasSubclassesErr);
        return;
    }
    cls->registered = 0;
    if (cls->base) --cls->base->subclasses;
    R32(c, noErr);
}

BRIDGE(b_HIObjectCreate)
{
    CFStringRef id = guest_string(A(c, 0));
    struct hiobject *o = NULL;
    int32_t status = id ? hiobject_create(id, A(c, 1), &o) : paramErr;
    if (o && A(c, 2)) gw32(A(c, 2), o->ref);
    R32(c, (uint32_t)status);
}

BRIDGE(b_HIObjectCopyClassID)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    R32(c, o ? s32_cf_to_guest(CFStringCreateCopy(NULL, o->cls->id)) : 0);
}

BRIDGE(b_HIObjectIsOfClass)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    CFStringRef id = guest_string(A(c, 1));
    R32(c, o && id && hiclass_is(o->cls, id));
}

BRIDGE(b_HIObjectDynamicCast)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    CFStringRef id = guest_string(A(c, 1));
    R32(c, o && id ? (uint32_t)(uintptr_t)hiobject_instance(o, id) : 0);
}

BRIDGE(b_HIObjectGetEventTarget)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    R32(c, o ? o->target : 0);
}

BRIDGE(b_HIObjectFromEventTarget)
{
    struct hiobject *o = hiobject_for_target(A(c, 0));
    R32(c, o ? o->ref : 0);
}

BRIDGE(b_HIObjectGetEventHandlerObject) { R32(c, A(c, 0) ? carbon_handler_object(A(c, 0)) : 0); }

static int delegate_index(struct hiobject *o, int side, struct hiobject *d)
{
    for (int k = 0; k < o->ndelegates[side]; ++k) {
        if (o->delegates[side][k] == d) return k;
    }
    return -1;
}

BRIDGE(b_HIObjectAddDelegate)
{
    struct hiobject *o = hiobject_live(A(c, 0)), *d = hiobject_live(A(c, 1));
    uint32_t position = A(c, 2);
    if (!o || !d || o == d || (position != kHIDelegateBefore && position != kHIDelegateAfter)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int side = position == kHIDelegateBefore ? 0 : 1;
    if (delegate_index(o, side, d) >= 0) {
        R32(c, (uint32_t)hiObjectDelegateAlreadyExistsErr);
        return;
    }
    hiobject_retain(d);
    o->delegates[side] = realloc(o->delegates[side], (size_t)(o->ndelegates[side] + 1) * sizeof(*o->delegates[side]));
    if (side == 0) {
        memmove(o->delegates[0] + 1, o->delegates[0], (size_t)o->ndelegates[0] * sizeof(*o->delegates[0]));
        o->delegates[0][0] = d;
    } else {
        o->delegates[1][o->ndelegates[1]] = d;
    }
    ++o->ndelegates[side];
    d->delegate_of = o;
    R32(c, noErr);
}

static int remove_delegate(struct hiobject *o, int side, struct hiobject *d)
{
    int k = delegate_index(o, side, d);
    if (k < 0) return 0;
    memmove(o->delegates[side] + k, o->delegates[side] + k + 1, (size_t)(o->ndelegates[side] - k - 1) * sizeof(*o->delegates[side]));
    --o->ndelegates[side];
    hiobject_release(d);
    return 1;
}

BRIDGE(b_HIObjectRemoveDelegate)
{
    struct hiobject *o = hiobject_live(A(c, 0)), *d = hiobject_live(A(c, 1));
    uint32_t position = A(c, 2);
    if (!o || !d) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int removed = 0;
    if (position == kHIDelegateBefore || position == kHIDelegateAll) removed |= remove_delegate(o, 0, d);
    if (position == kHIDelegateAfter || position == kHIDelegateAll) removed |= remove_delegate(o, 1, d);
    R32(c, removed ? noErr : (uint32_t)hiObjectDelegateNotFoundErr);
}

BRIDGE(b_HIObjectCopyDelegates)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    if (!o) {
        if (A(c, 1)) gw32(A(c, 1), 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    for (int side = 0; side < 2; ++side) {
        if (!o->ndelegates[side]) continue;
        CFMutableArrayRef list = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (int k = 0; k < o->ndelegates[side]; ++k) CFArrayAppendValue(list, o->delegates[side][k]->ns);
        CFDictionarySetValue(dict, side ? kHIDelegateAfterKey : kHIDelegateBeforeKey, list);
        CFRelease(list);
    }
    if (A(c, 1)) gw32(A(c, 1), s32_cf_to_guest(dict));
    R32(c, noErr);
}

BRIDGE(b_HIObjectIsArchivingIgnored)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    R32(c, o ? (uint32_t)(o->archiving_ignored != 0) : 1);
}

BRIDGE(b_HIObjectSetArchivingIgnored)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    if (o) o->archiving_ignored = (uint8_t)A(c, 1) != 0;
    R32(c, o ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_HIObjectCopyCustomArchiveData)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    if (!o) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (o->custom_archive) CFRetain(o->custom_archive);
    if (A(c, 1)) gw32(A(c, 1), o->custom_archive ? s32_cf_to_guest(o->custom_archive) : 0);
    R32(c, noErr);
}

BRIDGE(b_HIObjectSetCustomArchiveData)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    if (!o) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFTypeRef dict = s32_cf_from_guest(A(c, 1));
    CFDictionaryRef keep = dict && CFGetTypeID(dict) == CFDictionaryGetTypeID() ? CFRetain(dict) : NULL;
    if (o->custom_archive) CFRelease(o->custom_archive);
    o->custom_archive = keep;
    R32(c, noErr);
}

BRIDGE(b_HIApplicationGetCurrent) { R32(c, hiobject_application()); }

BRIDGE(b_HIObjectPrintDebugInfo)
{
    struct hiobject *o = hiobject_live(A(c, 0));
    if (!o) return;
    fflush(stdout);
    fprintf(stderr, "HIObject 0x%08x retain count %d:", o->ref, o->refs);
    for (struct hiclass *k = o->cls; k; k = k->base) {
        char name[256] = "?";
        CFStringGetCString(k->id, name, sizeof(name), kCFStringEncodingUTF8);
        fprintf(stderr, " %s", name);
    }
    fprintf(stderr, "\n");
    uint32_t event = carbon_event_create(kEventClassHIObject, kEventHIObjectPrintDebugInfo, nil);
    carbon_send(event, o->target, kEventTargetDontPropagate);
    carbon_event_release(event);
}

BRIDGE(b_HIObjectCreateFromBundle)
{
    if (A(c, 1)) gw32(A(c, 1), 0);
    R32(c, (uint32_t)cfragNoSymbolErr);
}

@interface S32HIArchive : NSObject {
@public
    CFMutableDictionaryRef values;
    CFMutableArrayRef held;
    CFDictionaryRef decoding;
    uint32_t options;
    int finished;
    int decoder;
}
@end

@implementation S32HIArchive
- (void)dealloc
{
    if (values) CFRelease(values);
    if (held) CFRelease(held);
    if (decoding) CFRelease(decoding);
    [super dealloc];
}
@end

uint32_t s32_guest_type_id_archive(const void *host)
{
    id object = (id)host;
    return [object isKindOfClass:[S32HIArchive class]] ? TYPE_ID_HIARCHIVE : 0;
}

static S32HIArchive *archive_for(uint32_t ref, int decoder)
{
    id object = (id)s32_cf_from_guest(ref);
    if (!object || cf_is_tagged(object) || ![object isKindOfClass:[S32HIArchive class]]) return nil;
    S32HIArchive *a = object;
    return a->decoder == decoder ? a : nil;
}

static uint32_t new_encoder(void)
{
    S32HIArchive *a = [[S32HIArchive alloc] init];
    a->values = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return s32_cf_to_guest(a);
}

static uint32_t new_decoder(CFDictionaryRef values, uint32_t options)
{
    S32HIArchive *a = [[S32HIArchive alloc] init];
    a->decoding = CFRetain(values);
    a->options = options;
    a->decoder = 1;
    return s32_cf_to_guest(a);
}

static CFTypeRef encode_value(CFTypeRef value, int *ok);

static CFDictionaryRef encode_object(struct hiobject *o, int *ok)
{
    if (o->archiving_ignored) {
        *ok = 0;
        return NULL;
    }
    uint32_t nested = new_encoder();
    S32HIArchive *a = (S32HIArchive *)s32_cf_from_guest(nested);
    uint32_t event = carbon_event_create(kEventClassHIObject, kEventHIObjectEncode, nil);
    carbon_event_set_param(event, kEventParamHIArchive, typeCFTypeRef, 4, &nested);
    carbon_send(event, o->target, kEventTargetDontPropagate);
    carbon_event_release(event);
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(dict, CFSTR("$class"), o->cls->id);
    CFMutableArrayRef chain = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (struct hiclass *k = o->cls; k; k = k->base) CFArrayAppendValue(chain, k->id);
    CFDictionarySetValue(dict, CFSTR("$classes"), chain);
    CFRelease(chain);
    if (o->custom_archive) CFDictionarySetValue(dict, CFSTR("$custom"), o->custom_archive);
    CFDictionarySetValue(dict, CFSTR("$values"), a->values);
    *ok = 1;
    return dict;
}

static CFTypeRef encode_value(CFTypeRef value, int *ok)
{
    *ok = 1;
    if (!value) {
        *ok = 0;
        return NULL;
    }
    if (!cf_is_tagged(value) && [(id)value isKindOfClass:[S32HIObject class]]) {
        struct hiobject *o = ((S32HIObject *)value).hi;
        return o && !o->destroyed ? encode_object(o, ok) : (*ok = 0, NULL);
    }
    CFTypeID type = CFGetTypeID(value);
    if (type == CFStringGetTypeID() || type == CFNumberGetTypeID() || type == CFBooleanGetTypeID() ||
        type == CFDateGetTypeID() || type == CFDataGetTypeID())
        return CFRetain(value);
    if (type == CFArrayGetTypeID()) {
        CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (CFIndex k = 0; k < CFArrayGetCount(value) && *ok; ++k) {
            CFTypeRef item = encode_value(CFArrayGetValueAtIndex(value, k), ok);
            if (item) {
                CFArrayAppendValue(out, item);
                CFRelease(item);
            }
        }
        return out;
    }
    if (type == CFDictionaryGetTypeID()) {
        CFMutableDictionaryRef out = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFIndex n = CFDictionaryGetCount(value);
        const void **keys = calloc((size_t)(n ? n : 1), sizeof(*keys)), **vals = calloc((size_t)(n ? n : 1), sizeof(*vals));
        CFDictionaryGetKeysAndValues(value, keys, vals);
        for (CFIndex k = 0; k < n && *ok; ++k) {
            CFTypeRef item = encode_value(vals[k], ok);
            if (item) {
                CFDictionarySetValue(out, keys[k], item);
                CFRelease(item);
            }
        }
        free(keys);
        free(vals);
        return out;
    }
    *ok = 0;
    return NULL;
}

static void archive_put(S32HIArchive *a, uint32_t key, CFTypeRef value)
{
    CFStringRef k = guest_string(key);
    if (k && value) CFDictionarySetValue(a->values, k, value);
}

BRIDGE(b_HIArchiveCreateForEncoding)
{
    if (A(c, 0)) gw32(A(c, 0), new_encoder());
    R32(c, noErr);
}

BRIDGE(b_HIArchiveEncodeBoolean)
{
    S32HIArchive *a = archive_for(A(c, 0), 0);
    if (!a || a->finished || !guest_string(A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    archive_put(a, A(c, 1), (uint8_t)A(c, 2) ? kCFBooleanTrue : kCFBooleanFalse);
    R32(c, noErr);
}

static size_t number_size(CFNumberType type)
{
    switch (type) {
    case kCFNumberSInt8Type: case kCFNumberCharType: return 1;
    case kCFNumberSInt16Type: case kCFNumberShortType: return 2;
    case kCFNumberSInt64Type: case kCFNumberLongLongType: case kCFNumberFloat64Type: case kCFNumberDoubleType: return 8;
    default: return 4;
    }
}

static CFNumberType host_number_type(CFNumberType type)
{
    switch (type) {
    case kCFNumberLongType: return kCFNumberSInt32Type;
    case kCFNumberCFIndexType: return kCFNumberSInt32Type;
    case kCFNumberCGFloatType: return kCFNumberFloat32Type;
    case kCFNumberNSIntegerType: return kCFNumberSInt32Type;
    default: return type;
    }
}

BRIDGE(b_HIArchiveEncodeNumber)
{
    S32HIArchive *a = archive_for(A(c, 0), 0);
    if (!a || a->finished || !guest_string(A(c, 1)) || !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFNumberRef n = CFNumberCreate(NULL, host_number_type((CFNumberType)A(c, 2)), AP(c, 3));
    archive_put(a, A(c, 1), n);
    if (n) CFRelease(n);
    R32(c, n ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_HIArchiveEncodeCFType)
{
    S32HIArchive *a = archive_for(A(c, 0), 0);
    if (!a || a->finished || !guest_string(A(c, 1))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int ok = 0;
    CFTypeRef source = s32_cf_from_guest(A(c, 2)), value = encode_value(source, &ok);
    if (ok && value) {
        archive_put(a, A(c, 1), value);
        if (!a->held) a->held = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(a->held, source);
    }
    if (value) CFRelease(value);
    R32(c, ok ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_HIArchiveCopyEncodedData)
{
    S32HIArchive *a = archive_for(A(c, 0), 0);
    if (!a || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    a->finished = 1;
    CFMutableDictionaryRef top = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int version = 1;
    CFNumberRef v = CFNumberCreate(NULL, kCFNumberIntType, &version);
    CFDictionarySetValue(top, CFSTR("$archiver"), CFSTR("HIArchive"));
    CFDictionarySetValue(top, CFSTR("$version"), v);
    CFDictionarySetValue(top, CFSTR("$top"), a->values);
    CFRelease(v);
    CFDataRef data = CFPropertyListCreateData(NULL, top, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
    CFRelease(top);
    gw32(A(c, 1), data ? s32_cf_to_guest(data) : 0);
    R32(c, data ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_HIArchiveCreateForDecoding)
{
    if (A(c, 2)) gw32(A(c, 2), 0);
    CFTypeRef data = s32_cf_from_guest(A(c, 0));
    if (!data || CFGetTypeID(data) != CFDataGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFPropertyListRef plist = CFPropertyListCreateWithData(NULL, data, kCFPropertyListImmutable, NULL, NULL);
    CFTypeRef top = plist && CFGetTypeID(plist) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(plist, CFSTR("$top")) : NULL;
    CFTypeRef archiver = plist && CFGetTypeID(plist) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(plist, CFSTR("$archiver")) : NULL;
    if (!top || CFGetTypeID(top) != CFDictionaryGetTypeID() || !archiver || !CFEqual(archiver, CFSTR("HIArchive"))) {
        if (plist) CFRelease(plist);
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t dec = new_decoder(top, A(c, 1));
    CFRelease(plist);
    if (A(c, 2)) gw32(A(c, 2), dec);
    R32(c, noErr);
}

static CFTypeRef archive_get(uint32_t ref, uint32_t key, S32HIArchive **out)
{
    S32HIArchive *a = archive_for(ref, 1);
    CFStringRef k = guest_string(key);
    if (out) *out = a;
    return a && k ? CFDictionaryGetValue(a->decoding, k) : NULL;
}

BRIDGE(b_HIArchiveDecodeBoolean)
{
    CFTypeRef value = archive_get(A(c, 0), A(c, 1), NULL);
    if (!value || CFGetTypeID(value) != CFBooleanGetTypeID() || !A(c, 2)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw8(A(c, 2), CFBooleanGetValue(value) ? 1 : 0);
    R32(c, noErr);
}

BRIDGE(b_HIArchiveDecodeNumber)
{
    CFTypeRef value = archive_get(A(c, 0), A(c, 1), NULL);
    if (!value || CFGetTypeID(value) != CFNumberGetTypeID() || !A(c, 3)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    CFNumberType type = (CFNumberType)A(c, 2);
    uint8_t buffer[8] = {0};
    CFNumberGetValue(value, host_number_type(type), buffer);
    memcpy(AP(c, 3), buffer, number_size(host_number_type(type)));
    R32(c, noErr);
}

static CFTypeRef decode_value(CFTypeRef value, uint32_t options, int *ok);

static CFTypeRef decode_object(CFDictionaryRef dict, uint32_t options, int *ok)
{
    CFTypeRef cls = CFDictionaryGetValue(dict, CFSTR("$class"));
    CFTypeRef chain = CFDictionaryGetValue(dict, CFSTR("$classes"));
    CFTypeRef values = CFDictionaryGetValue(dict, CFSTR("$values"));
    CFStringRef id = cls && CFGetTypeID(cls) == CFStringGetTypeID() ? cls : NULL;
    if (id && !hiclass_find(id)) {
        id = NULL;
        if ((options & kHIArchiveDecodeSuperclassForUnregisteredObjects) && chain && CFGetTypeID(chain) == CFArrayGetTypeID()) {
            for (CFIndex k = 0; k < CFArrayGetCount(chain) && !id; ++k) {
                CFTypeRef candidate = CFArrayGetValueAtIndex(chain, k);
                if (CFGetTypeID(candidate) == CFStringGetTypeID() && hiclass_find(candidate)) id = candidate;
            }
        }
    }
    if (!id || !values || CFGetTypeID(values) != CFDictionaryGetTypeID()) {
        *ok = 0;
        return NULL;
    }
    uint32_t nested = new_decoder(values, options);
    uint32_t init = carbon_event_create(kEventClassHIObject, kEventHIObjectInitialize, nil);
    carbon_event_set_param(init, kEventParamHIArchive, typeCFTypeRef, 4, &nested);
    uint8_t editor = (options & kHIArchiveDecodingForEditor) != 0;
    carbon_event_set_param(init, kEventParamDecodingForEditor, typeBoolean, 1, &editor);
    struct hiobject *o = NULL;
    int32_t status = hiobject_create(id, init, &o);
    carbon_event_release(init);
    if (status != noErr || !o) {
        *ok = 0;
        return NULL;
    }
    CFTypeRef custom = CFDictionaryGetValue(dict, CFSTR("$custom"));
    if (custom && CFGetTypeID(custom) == CFDictionaryGetTypeID()) o->custom_archive = CFDictionaryCreateCopy(NULL, custom);
    uint32_t created = carbon_event_create(kEventClassHIObject, kEventHIObjectCreatedFromArchive, nil);
    carbon_event_set_param(created, kEventParamHIArchive, typeCFTypeRef, 4, &nested);
    carbon_send(created, o->target, kEventTargetDontPropagate);
    carbon_event_release(created);
    *ok = 1;
    return o->ns;
}

static CFTypeRef decode_value(CFTypeRef value, uint32_t options, int *ok)
{
    *ok = 1;
    CFTypeID type = CFGetTypeID(value);
    if (type == CFDictionaryGetTypeID()) {
        if (CFDictionaryGetValue(value, CFSTR("$class")) && CFDictionaryGetValue(value, CFSTR("$values")))
            return decode_object(value, options, ok);
        CFMutableDictionaryRef out = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFIndex n = CFDictionaryGetCount(value);
        const void **keys = calloc((size_t)(n ? n : 1), sizeof(*keys)), **vals = calloc((size_t)(n ? n : 1), sizeof(*vals));
        CFDictionaryGetKeysAndValues(value, keys, vals);
        for (CFIndex k = 0; k < n && *ok; ++k) {
            CFTypeRef item = decode_value(vals[k], options, ok);
            if (item) {
                CFDictionarySetValue(out, keys[k], item);
                if (![(id)item isKindOfClass:[S32HIObject class]]) CFRelease(item);
            }
        }
        free(keys);
        free(vals);
        return out;
    }
    if (type == CFArrayGetTypeID()) {
        CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (CFIndex k = 0; k < CFArrayGetCount(value) && *ok; ++k) {
            CFTypeRef item = decode_value(CFArrayGetValueAtIndex(value, k), options, ok);
            if (item) {
                CFArrayAppendValue(out, item);
                if (![(id)item isKindOfClass:[S32HIObject class]]) CFRelease(item);
            }
        }
        return out;
    }
    return CFRetain(value);
}

BRIDGE(b_HIArchiveCopyDecodedCFType)
{
    S32HIArchive *a = nil;
    CFTypeRef value = archive_get(A(c, 0), A(c, 1), &a);
    if (A(c, 2)) gw32(A(c, 2), 0);
    if (!value || !a) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int ok = 0;
    CFTypeRef copy = decode_value(value, a->options, &ok);
    if (A(c, 2) && ok && copy) gw32(A(c, 2), s32_cf_to_guest(copy));
    R32(c, ok ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_HIArchiveGetTypeID) { R32(c, TYPE_ID_HIARCHIVE); }

static const struct bridge_def defs[] = {
    BFN("_HIObjectRegisterSubclass", b_HIObjectRegisterSubclass),
    BFN("_HIObjectUnregisterClass", b_HIObjectUnregisterClass),
    BFN("_HIObjectCreate", b_HIObjectCreate),
    BFN("_HIObjectCopyClassID", b_HIObjectCopyClassID),
    BFN("_HIObjectIsOfClass", b_HIObjectIsOfClass),
    BFN("_HIObjectDynamicCast", b_HIObjectDynamicCast),
    BFN("_HIObjectGetEventTarget", b_HIObjectGetEventTarget),
    BFN("_HIObjectFromEventTarget", b_HIObjectFromEventTarget),
    BFN("_HIObjectGetEventHandlerObject", b_HIObjectGetEventHandlerObject),
    BFN("_HIObjectAddDelegate", b_HIObjectAddDelegate),
    BFN("_HIObjectRemoveDelegate", b_HIObjectRemoveDelegate),
    BFN("_HIObjectCopyDelegates", b_HIObjectCopyDelegates),
    BFN("_HIObjectIsArchivingIgnored", b_HIObjectIsArchivingIgnored),
    BFN("_HIObjectSetArchivingIgnored", b_HIObjectSetArchivingIgnored),
    BFN("_HIObjectCopyCustomArchiveData", b_HIObjectCopyCustomArchiveData),
    BFN("_HIObjectSetCustomArchiveData", b_HIObjectSetCustomArchiveData),
    BFN("_HIApplicationGetCurrent", b_HIApplicationGetCurrent),
    BFN("_HIObjectPrintDebugInfo", b_HIObjectPrintDebugInfo),
    BFN("_HIObjectCreateFromBundle", b_HIObjectCreateFromBundle),
    BFN("_HIArchiveCreateForEncoding", b_HIArchiveCreateForEncoding),
    BFN("_HIArchiveCreateForDecoding", b_HIArchiveCreateForDecoding),
    BFN("_HIArchiveEncodeBoolean", b_HIArchiveEncodeBoolean),
    BFN("_HIArchiveEncodeNumber", b_HIArchiveEncodeNumber),
    BFN("_HIArchiveEncodeCFType", b_HIArchiveEncodeCFType),
    BFN("_HIArchiveDecodeBoolean", b_HIArchiveDecodeBoolean),
    BFN("_HIArchiveDecodeNumber", b_HIArchiveDecodeNumber),
    BFN("_HIArchiveCopyDecodedCFType", b_HIArchiveCopyDecodedCFType),
    BFN("_HIArchiveCopyEncodedData", b_HIArchiveCopyEncodedData),
    BFN("_HIArchiveGetTypeID", b_HIArchiveGetTypeID),
};

void bridge_carbon_hiobject_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
