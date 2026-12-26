#include <Carbon/Carbon.h>

#include "bridge.h"
#include "cf.h"
#include "handles.h"
#include "window.h"
#include "../cpu/cpu.h"

#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#define FAIL(c, v)                      \
    do {                                \
        R32(c, (uint32_t)(int32_t)(v)); \
        return;                         \
    } while (0)

static int is_shape(CFTypeRef o) { return o && CFGetTypeID(o) == HIShapeGetTypeID(); }

static HIShapeRef shape_arg(struct gcall *c, unsigned i)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return is_shape(o) ? (HIShapeRef)o : NULL;
}

static HIMutableShapeRef mutable_arg(struct gcall *c, unsigned i)
{
    return (HIMutableShapeRef)shape_arg(c, i);
}

static CGRect rect_at(uint32_t a)
{
    float f[4] = {0, 0, 0, 0};
    if (a) memcpy(f, g2h(a), 16);
    return CGRectMake(f[0], f[1], f[2], f[3]);
}

static void put_rect(uint32_t a, CGRect r)
{
    float f[4] = {(float)r.origin.x, (float)r.origin.y, (float)r.size.width, (float)r.size.height};
    memcpy(g2h(a), f, 16);
}

BRIDGE(b_HIShapeCreateEmpty) { R32(c, cf_give(HIShapeCreateEmpty())); }

BRIDGE(b_HIShapeCreateMutableWithRect)
{
    CGRect r = rect_at(A(c, 0));
    R32(c, cf_give(HIShapeCreateMutableWithRect(&r)));
}

typedef HIShapeRef (*shape_op)(HIShapeRef, HIShapeRef);
typedef OSStatus (*shape_into)(HIShapeRef, HIShapeRef, HIMutableShapeRef);

static void create_op(struct gcall *c, shape_op op)
{
    HIShapeRef a = shape_arg(c, 0), b = shape_arg(c, 1);
    R32(c, a && b ? cf_give(op(a, b)) : 0);
}

static void into_op(struct gcall *c, shape_into op)
{
    HIShapeRef a = shape_arg(c, 0), b = shape_arg(c, 1);
    HIMutableShapeRef out = mutable_arg(c, 2);
    R32(c, a && b && out ? (uint32_t)op(a, b, out) : (uint32_t)paramErr);
}

BRIDGE(b_HIShapeCreateUnion) { create_op(c, HIShapeCreateUnion); }
BRIDGE(b_HIShapeCreateIntersection) { create_op(c, HIShapeCreateIntersection); }
BRIDGE(b_HIShapeCreateDifference) { create_op(c, HIShapeCreateDifference); }
BRIDGE(b_HIShapeCreateXor) { create_op(c, HIShapeCreateXor); }
BRIDGE(b_HIShapeUnion) { into_op(c, HIShapeUnion); }
BRIDGE(b_HIShapeIntersect) { into_op(c, HIShapeIntersect); }
BRIDGE(b_HIShapeDifference) { into_op(c, HIShapeDifference); }
BRIDGE(b_HIShapeXor) { into_op(c, HIShapeXor); }

BRIDGE(b_HIShapeIsRectangular)
{
    HIShapeRef s = shape_arg(c, 0);
    R32(c, s ? HIShapeIsRectangular(s) : 0);
}

BRIDGE(b_HIShapeInset)
{
    HIMutableShapeRef s = mutable_arg(c, 0);
    R32(c, s ? (uint32_t)HIShapeInset(s, AF(c, 1), AF(c, 2)) : (uint32_t)paramErr);
}

BRIDGE(b_HIShapeSetWithShape)
{
    HIMutableShapeRef d = mutable_arg(c, 0);
    HIShapeRef s = shape_arg(c, 1);
    R32(c, d && s ? (uint32_t)HIShapeSetWithShape(d, s) : (uint32_t)paramErr);
}

BRIDGE(b_HIShapeReplacePathInCGContext)
{
    HIShapeRef s = shape_arg(c, 0);
    CFTypeRef ctx = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (!s || !ctx || CFGetTypeID(ctx) != CGContextGetTypeID()) FAIL(c, paramErr);
    R32(c, (uint32_t)HIShapeReplacePathInCGContext(s, (CGContextRef)ctx));
}

struct enumeration {
    uint32_t proc, refcon, shape, rect;
};

static OSStatus enumerate_proc(int message, HIShapeRef shape, const CGRect *rect, void *refcon)
{
    struct enumeration *e = refcon;
    if (rect) put_rect(e->rect, *rect);
    uint32_t args[4] = {(uint32_t)message, e->shape, rect ? e->rect : 0, e->refcon};
    return (OSStatus)cpu_call(e->proc, args, 4);
}

BRIDGE(b_HIShapeEnumerate)
{
    HIShapeRef s = shape_arg(c, 0);
    if (!s || !A(c, 2)) FAIL(c, paramErr);
    struct enumeration e = {A(c, 2), A(c, 3), A(c, 0), gcalloc(1, 16)};
    OSStatus err = HIShapeEnumerate(s, A(c, 1), enumerate_proc, &e);
    gfree(e.rect);
    R32(c, (uint32_t)err);
}

static PasteboardRef pb_arg(struct gcall *c, unsigned i)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return o && CFGetTypeID(o) == PasteboardGetTypeID() ? (PasteboardRef)o : NULL;
}

static CFStringRef string_arg(struct gcall *c, unsigned i)
{
    CFTypeRef o = A(c, i) ? s32_cf_from_guest(A(c, i)) : NULL;
    return o && CFGetTypeID(o) == CFStringGetTypeID() ? (CFStringRef)o : NULL;
}

enum { ITEM_TOKEN = 0xfff00000u, ITEM_TOKENS = 4096 };

static uintptr_t item_tokens[ITEM_TOKENS];
static uint32_t item_token_count;
static pthread_mutex_t pb_lock = PTHREAD_MUTEX_INITIALIZER;

static PasteboardItemID item_in(uint32_t g)
{
    if (g >= ITEM_TOKEN && g - ITEM_TOKEN < item_token_count) return (PasteboardItemID)item_tokens[g - ITEM_TOKEN];
    return (PasteboardItemID)(uintptr_t)g;
}

static uint32_t item_out(PasteboardItemID host)
{
    uintptr_t v = (uintptr_t)host;
    if (v < ITEM_TOKEN) return (uint32_t)v;
    pthread_mutex_lock(&pb_lock);
    uint32_t k = 0;
    while (k < item_token_count && item_tokens[k] != v) ++k;
    if (k == item_token_count && k < ITEM_TOKENS) item_tokens[item_token_count++] = v;
    pthread_mutex_unlock(&pb_lock);
    return k < ITEM_TOKENS ? ITEM_TOKEN + k : 0;
}

static CFStringRef private_names[2];

static CFStringRef headless_name(CFStringRef name)
{
    int which = CFEqual(name, kPasteboardClipboard) ? 0 : CFEqual(name, kPasteboardFind) ? 1 : -1;
    if (which < 0) return name;
    pthread_mutex_lock(&pb_lock);
    if (!private_names[which])
        private_names[which] = CFStringCreateWithFormat(NULL, NULL, CFSTR("com.32silicon.%d.%@"), (int)getpid(), name);
    CFStringRef r = private_names[which];
    pthread_mutex_unlock(&pb_lock);
    return r;
}

BRIDGE(b_PasteboardCreate)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    CFStringRef name = string_arg(c, 0);
    if (A(c, 0) && !name) FAIL(c, paramErr);
    if (name && s32_headless()) name = headless_name(name);
    PasteboardRef pb = NULL;
    OSStatus err = PasteboardCreate(name, &pb);
    gw32(A(c, 1), err ? 0 : cf_give(pb));
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardSynchronize)
{
    PasteboardRef pb = pb_arg(c, 0);
    R32(c, pb ? (uint32_t)PasteboardSynchronize(pb) : 0);
}

BRIDGE(b_PasteboardClear)
{
    PasteboardRef pb = pb_arg(c, 0);
    R32(c, pb ? (uint32_t)PasteboardClear(pb) : (uint32_t)paramErr);
}

BRIDGE(b_PasteboardCopyName)
{
    PasteboardRef pb = pb_arg(c, 0);
    if (!pb || !A(c, 1)) FAIL(c, paramErr);
    CFStringRef name = NULL;
    OSStatus err = PasteboardCopyName(pb, &name);
    gw32(A(c, 1), err ? 0 : cf_give(name));
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardGetItemCount)
{
    PasteboardRef pb = pb_arg(c, 0);
    if (!pb || !A(c, 1)) FAIL(c, paramErr);
    ItemCount n = 0;
    OSStatus err = PasteboardGetItemCount(pb, &n);
    gw32(A(c, 1), (uint32_t)n);
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardGetItemIdentifier)
{
    PasteboardRef pb = pb_arg(c, 0);
    if (!pb || !A(c, 2)) FAIL(c, paramErr);
    PasteboardItemID item = NULL;
    OSStatus err = PasteboardGetItemIdentifier(pb, (CFIndex)(int32_t)A(c, 1), &item);
    if (!err) gw32(A(c, 2), item_out(item));
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardCopyItemFlavors)
{
    PasteboardRef pb = pb_arg(c, 0);
    if (!pb || !A(c, 2)) FAIL(c, paramErr);
    CFArrayRef flavors = NULL;
    OSStatus err = PasteboardCopyItemFlavors(pb, item_in(A(c, 1)), &flavors);
    gw32(A(c, 2), err ? 0 : cf_give(flavors));
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardGetItemFlavorFlags)
{
    PasteboardRef pb = pb_arg(c, 0);
    CFStringRef type = string_arg(c, 2);
    if (!pb || !type || !A(c, 3)) FAIL(c, paramErr);
    PasteboardFlavorFlags flags = 0;
    OSStatus err = PasteboardGetItemFlavorFlags(pb, item_in(A(c, 1)), type, &flags);
    gw32(A(c, 3), (uint32_t)flags);
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardCopyItemFlavorData)
{
    PasteboardRef pb = pb_arg(c, 0);
    CFStringRef type = string_arg(c, 2);
    if (!pb || !type || !A(c, 3)) FAIL(c, paramErr);
    CFDataRef data = NULL;
    OSStatus err = PasteboardCopyItemFlavorData(pb, item_in(A(c, 1)), type, &data);
    gw32(A(c, 3), err ? 0 : cf_give(data));
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardPutItemFlavor)
{
    PasteboardRef pb = pb_arg(c, 0);
    CFStringRef type = string_arg(c, 2);
    CFTypeRef data = A(c, 3) ? s32_cf_from_guest(A(c, 3)) : NULL;
    if (!pb || !type || (A(c, 3) && (!data || CFGetTypeID(data) != CFDataGetTypeID()))) FAIL(c, paramErr);
    R32(c, (uint32_t)PasteboardPutItemFlavor(pb, item_in(A(c, 1)), type, (CFDataRef)data, A(c, 4)));
}

struct keeper {
    PasteboardRef pb;
    uint32_t proc, context;
    struct keeper *next;
};

static struct keeper *keepers;

static OSStatus keeper_proc(PasteboardRef pb, PasteboardItemID item, CFStringRef type, void *context)
{
    struct keeper *k = context;
    uint32_t args[4] = {s32_cf_to_guest(pb), item_out(item), s32_cf_to_guest(type), k->context};
    return (OSStatus)cpu_call(k->proc, args, 4);
}

BRIDGE(b_PasteboardSetPromiseKeeper)
{
    PasteboardRef pb = pb_arg(c, 0);
    if (!pb) FAIL(c, paramErr);
    pthread_mutex_lock(&pb_lock);
    struct keeper *k = keepers;
    while (k && k->pb != pb) k = k->next;
    if (!k) {
        k = calloc(1, sizeof(*k));
        k->pb = pb;
        k->next = keepers;
        keepers = k;
    }
    k->proc = A(c, 1);
    k->context = A(c, 2);
    pthread_mutex_unlock(&pb_lock);
    R32(c, (uint32_t)PasteboardSetPromiseKeeper(pb, A(c, 1) ? keeper_proc : NULL, k));
}

BRIDGE(b_PasteboardResolvePromises)
{
    PasteboardRef pb = pb_arg(c, 0);
    if (A(c, 0) && !pb) FAIL(c, paramErr);
    R32(c, (uint32_t)PasteboardResolvePromises(pb));
}

BRIDGE(b_PasteboardCopyPasteLocation)
{
    PasteboardRef pb = pb_arg(c, 0);
    if (!pb || !A(c, 1)) FAIL(c, paramErr);
    CFURLRef url = NULL;
    OSStatus err = PasteboardCopyPasteLocation(pb, &url);
    gw32(A(c, 1), err ? 0 : cf_give(url));
    R32(c, (uint32_t)err);
}

BRIDGE(b_PasteboardSetPasteLocation)
{
    PasteboardRef pb = pb_arg(c, 0);
    CFTypeRef url = A(c, 1) ? s32_cf_from_guest(A(c, 1)) : NULL;
    if (!pb || !url || CFGetTypeID(url) != CFURLGetTypeID()) FAIL(c, paramErr);
    R32(c, (uint32_t)PasteboardSetPasteLocation(pb, (CFURLRef)url));
}

static void init_toolbox_version(uint32_t address)
{
    float version = s32_toolbox_version();
    memcpy(g2h(address), &version, sizeof(version));
}

static const struct bridge_def defs[] = {
    BDATA("_kHIToolboxVersionNumber", 4, init_toolbox_version),
    BFN("_HIShapeCreateEmpty", b_HIShapeCreateEmpty),
    BFN("_HIShapeCreateMutableWithRect", b_HIShapeCreateMutableWithRect),
    BFN("_HIShapeCreateUnion", b_HIShapeCreateUnion),
    BFN("_HIShapeCreateIntersection", b_HIShapeCreateIntersection),
    BFN("_HIShapeCreateDifference", b_HIShapeCreateDifference),
    BFN("_HIShapeCreateXor", b_HIShapeCreateXor),
    BFN("_HIShapeUnion", b_HIShapeUnion),
    BFN("_HIShapeIntersect", b_HIShapeIntersect),
    BFN("_HIShapeDifference", b_HIShapeDifference),
    BFN("_HIShapeXor", b_HIShapeXor),
    BFN("_HIShapeIsRectangular", b_HIShapeIsRectangular),
    BFN("_HIShapeInset", b_HIShapeInset),
    BFN("_HIShapeSetWithShape", b_HIShapeSetWithShape),
    BFN("_HIShapeReplacePathInCGContext", b_HIShapeReplacePathInCGContext),
    BFN("_HIShapeEnumerate", b_HIShapeEnumerate),
    BFN("_PasteboardCreate", b_PasteboardCreate),
    BFN("_PasteboardSynchronize", b_PasteboardSynchronize),
    BFN("_PasteboardClear", b_PasteboardClear),
    BFN("_PasteboardCopyName", b_PasteboardCopyName),
    BFN("_PasteboardGetItemCount", b_PasteboardGetItemCount),
    BFN("_PasteboardGetItemIdentifier", b_PasteboardGetItemIdentifier),
    BFN("_PasteboardCopyItemFlavors", b_PasteboardCopyItemFlavors),
    BFN("_PasteboardGetItemFlavorFlags", b_PasteboardGetItemFlavorFlags),
    BFN("_PasteboardCopyItemFlavorData", b_PasteboardCopyItemFlavorData),
    BFN("_PasteboardPutItemFlavor", b_PasteboardPutItemFlavor),
    BFN("_PasteboardSetPromiseKeeper", b_PasteboardSetPromiseKeeper),
    BFN("_PasteboardResolvePromises", b_PasteboardResolvePromises),
    BFN("_PasteboardCopyPasteLocation", b_PasteboardCopyPasteLocation),
    BFN("_PasteboardSetPasteLocation", b_PasteboardSetPasteLocation),
};

void hi_more_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
