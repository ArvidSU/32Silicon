#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <OpenGL/OpenGL.h>

#include "bridge.h"
#include "cf.h"
#include "handles.h"
#include "window.h"
#include "../cpu/cpu.h"

#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

uint32_t qd_standard_table(int id);
uint32_t carbon_event_create(uint32_t cls, uint32_t kind, void *native);
void carbon_event_set_param(uint32_t event, uint32_t name, uint32_t type, uint32_t size, const void *bytes);
uint32_t carbon_mouse_event(uint32_t kind, double h, double v, uint32_t button, uint32_t modifiers, uint32_t clicks);
void carbon_event_post(uint32_t event);
void carbon_event_release(uint32_t event);
CGLContextObj s32_cgl_host_context(uint32_t guest);

typedef CGContextRef (*gl_create_fn)(void *, CGSize, CGColorSpaceRef);
typedef void (*gl_viewport_fn)(CGContextRef, CGSize);

static uint32_t call_bridge(const char *name, uint32_t *args, unsigned n)
{
    uint32_t fn = bridge_lookup(name);
    return fn ? (uint32_t)cpu_call(fn, args, n) : 0;
}

struct sequential {
    uint32_t info, get, skip, rewind, release;
};

static size_t seq_get(void *info, void *buffer, size_t count)
{
    struct sequential *s = info;
    if (!s->get || !count) return 0;
    uint32_t n = count > 0x1000000 ? 0x1000000 : (uint32_t)count;
    uint32_t g = gmalloc(n);
    if (!g) return 0;
    uint32_t args[3] = {s->info, g, n};
    uint32_t got = (uint32_t)cpu_call(s->get, args, 3);
    if (got > n) got = n;
    memcpy(buffer, g2h(g), got);
    gfree(g);
    return got;
}

static off_t seq_skip(void *info, off_t count)
{
    struct sequential *s = info;
    if (!s->skip || count <= 0) return 0;
    for (off_t left = count; left > 0;) {
        uint32_t n = left > 0x7fffffff ? 0x7fffffff : (uint32_t)left;
        uint32_t args[2] = {s->info, n};
        cpu_call(s->skip, args, 2);
        left -= n;
    }
    return count;
}

static void seq_rewind(void *info)
{
    struct sequential *s = info;
    uint32_t args[1] = {s->info};
    if (s->rewind) cpu_call(s->rewind, args, 1);
}

static void seq_release(void *info)
{
    struct sequential *s = info;
    uint32_t args[1] = {s->info};
    if (s->release) cpu_call(s->release, args, 1);
    free(s);
}

BRIDGE(b_CGDataProviderCreate)
{
    uint32_t cb = A(c, 1);
    if (!cb) {
        R32(c, 0);
        return;
    }
    struct sequential *s = calloc(1, sizeof(*s));
    *s = (struct sequential){A(c, 0), gr32(cb), gr32(cb + 4), gr32(cb + 8), gr32(cb + 12)};
    CGDataProviderSequentialCallbacks host = {0, seq_get, seq_skip, seq_rewind, seq_release};
    CGDataProviderRef p = CGDataProviderCreateSequential(s, &host);
    if (!p) free(s);
    R32(c, p ? s32_cf_to_guest(p) : 0);
}

struct direct {
    uint32_t info, pointer, release_pointer, get, release;
};

static const void *dir_pointer(void *info)
{
    struct direct *d = info;
    uint32_t args[1] = {d->info};
    uint32_t g = (uint32_t)cpu_call(d->pointer, args, 1);
    return g ? g2h(g) : NULL;
}

static void dir_release_pointer(void *info, const void *pointer)
{
    struct direct *d = info;
    if (!d->release_pointer) return;
    uint32_t args[2] = {d->info, pointer ? h2g(pointer) : 0};
    cpu_call(d->release_pointer, args, 2);
}

static size_t dir_get(void *info, void *buffer, off_t position, size_t count)
{
    struct direct *d = info;
    if (!d->get || !count || position < 0 || position > 0xffffffffll) return 0;
    uint32_t n = count > 0x1000000 ? 0x1000000 : (uint32_t)count;
    uint32_t g = gmalloc(n);
    if (!g) return 0;
    uint32_t args[4] = {d->info, g, (uint32_t)position, n};
    uint32_t got = (uint32_t)cpu_call(d->get, args, 4);
    if (got > n) got = n;
    memcpy(buffer, g2h(g), got);
    gfree(g);
    return got;
}

static void dir_release(void *info)
{
    struct direct *d = info;
    uint32_t args[1] = {d->info};
    if (d->release) cpu_call(d->release, args, 1);
    free(d);
}

BRIDGE(b_CGDataProviderCreateDirectAccess)
{
    uint32_t cb = A(c, 2);
    if (!cb) {
        R32(c, 0);
        return;
    }
    struct direct *d = calloc(1, sizeof(*d));
    *d = (struct direct){A(c, 0), gr32(cb), gr32(cb + 4), gr32(cb + 8), gr32(cb + 12)};
    CGDataProviderDirectCallbacks host = {0, d->pointer ? dir_pointer : NULL, d->pointer ? dir_release_pointer : NULL,
                                          d->get || !d->pointer ? dir_get : NULL, dir_release};
    CGDataProviderRef p = CGDataProviderCreateDirect(d, (off_t)A(c, 1), &host);
    if (!p) free(d);
    R32(c, p ? s32_cf_to_guest(p) : 0);
}

BRIDGE(b_CGDisplayBestModeForParametersAndRefreshRateWithProperty)
{
    uint32_t args[7] = {A(c, 0), A(c, 1), A(c, 2), A(c, 3), A(c, 4), A(c, 5), A(c, 7)};
    R32(c, call_bridge("_CGDisplayBestModeForParametersAndRefreshRate", args, 7));
}

BRIDGE(b_CGEventCreateScrollWheelEvent)
{
    CFTypeRef src = A(c, 0) ? s32_cf_from_guest(A(c, 0)) : NULL;
    if (A(c, 0) && (!src || CFGetTypeID(src) != CGEventSourceGetTypeID())) {
        R32(c, 0);
        return;
    }
    uint32_t count = A(c, 2);
    if (count < 1 || count > 3) {
        R32(c, 0);
        return;
    }
    int32_t w[3] = {(int32_t)A(c, 3), count > 1 ? (int32_t)A(c, 4) : 0, count > 2 ? (int32_t)A(c, 5) : 0};
    CGEventRef e = CGEventCreateScrollWheelEvent((CGEventSourceRef)src, (CGScrollEventUnit)A(c, 1), count, w[0], w[1], w[2]);
    R32(c, e ? cf_give(e) : 0);
}

BRIDGE(b_CGGLContextCreate)
{
    CGLContextObj gl = A(c, 0) ? s32_cgl_host_context(A(c, 0)) : NULL;
    CFTypeRef space = A(c, 3) ? s32_cf_from_guest(A(c, 3)) : NULL;
    if (space && CFGetTypeID(space) != CGColorSpaceGetTypeID()) space = NULL;
    gl_create_fn create = (gl_create_fn)dlsym(RTLD_DEFAULT, "CGGLContextCreate");
    CGContextRef ctx = gl && create ? create(gl, CGSizeMake(AF(c, 1), AF(c, 2)), (CGColorSpaceRef)space) : NULL;
    R32(c, ctx ? cf_give(ctx) : 0);
}

BRIDGE(b_CGGLContextUpdateViewportSize)
{
    CFTypeRef ctx = A(c, 0) ? s32_cf_from_guest(A(c, 0)) : NULL;
    gl_viewport_fn update = (gl_viewport_fn)dlsym(RTLD_DEFAULT, "CGGLContextUpdateViewportSize");
    if (update && ctx && CFGetTypeID(ctx) == CGContextGetTypeID()) update((CGContextRef)ctx, CGSizeMake(AF(c, 1), AF(c, 2)));
}

static uint32_t buttons;
static pthread_mutex_t post_lock = PTHREAD_MUTEX_INITIALIZER;

void s32_input_post_mouse(uint32_t kind, uint32_t button, uint32_t modifiers, uint32_t clicks, float dx, float dy);
void s32_input_post_wheel(int32_t vertical, int32_t horizontal, uint32_t modifiers);

static void post_mouse(uint32_t kind, double h, double v, uint32_t button, const double from[2])
{
    if (s32_headless()) {
        s32_input_hold_point(h, v);
        if (kind == kEventMouseDown || kind == kEventMouseUp) s32_input_hold_button(button, kind == kEventMouseDown);
        s32_input_warp(h, v);
        s32_input_post_mouse(kind, button, 0, 1, (float)(h - from[0]), (float)(v - from[1]));
        return;
    }
    uint32_t e = carbon_mouse_event(kind, h, v, button, 0, 1);
    carbon_event_post(e);
    carbon_event_release(e);
}

BRIDGE(b_CGPostMouseEvent)
{
    float h = AF(c, 0), v = AF(c, 1);
    uint32_t count = A(c, 3);
    if (count < 1) {
        R32(c, kCGErrorRangeCheck);
        return;
    }
    if (count > 32) count = 32;
    uint32_t now = 0;
    for (uint32_t k = 0; k < count; ++k)
        if (A(c, 4 + k)) now |= 1u << k;
    double from[2];
    carbon_live_mouse(&from[0], &from[1]);
    if (A(c, 2)) {
        uint32_t args[2] = {A(c, 0), A(c, 1)};
        call_bridge("_CGWarpMouseCursorPosition", args, 2);
    }
    pthread_mutex_lock(&post_lock);
    uint32_t before = buttons & (count == 32 ? 0xffffffffu : (1u << count) - 1);
    buttons = (buttons & ~(count == 32 ? 0xffffffffu : (1u << count) - 1)) | now;
    pthread_mutex_unlock(&post_lock);
    uint32_t changed = before ^ now;
    for (uint32_t k = 0; k < count; ++k)
        if (changed & (1u << k)) post_mouse(now & (1u << k) ? kEventMouseDown : kEventMouseUp, h, v, k + 1, from);
    static float last_h, last_v;
    if (!changed && (h != last_h || v != last_v)) {
        uint32_t first = 0;
        while (first < count && !(now & (1u << first))) ++first;
        post_mouse(now ? kEventMouseDragged : kEventMouseMoved, h, v, now ? first + 1 : 0, from);
    }
    last_h = h;
    last_v = v;
    R32(c, kCGErrorSuccess);
}

BRIDGE(b_CGPostScrollWheelEvent)
{
    uint32_t count = A(c, 0);
    if (count < 1) {
        R32(c, kCGErrorRangeCheck);
        return;
    }
    s32_input_post_wheel((int32_t)A(c, 1), count > 1 ? (int32_t)A(c, 2) : 0, 0);
    R32(c, kCGErrorSuccess);
}

enum { PALETTE_MAGIC = 0x43475061 };

struct palette {
    uint32_t magic, count;
    float rgb[][3];
};

static struct palette *palette_new(uint32_t count)
{
    struct palette *p = calloc(1, sizeof(*p) + sizeof(float[3]) * (count ? count : 1));
    p->magic = PALETTE_MAGIC;
    p->count = count;
    return p;
}

static struct palette *palette_of(uint32_t h)
{
    struct palette *p = h && handle_is(h) ? handle_host(h) : NULL;
    return p && p->magic == PALETTE_MAGIC ? p : NULL;
}

static uint32_t palette_give(struct palette *p) { return p ? handle_for_opaque(p) : 0; }

static struct palette *default_palette(uint32_t count)
{
    struct palette *p = palette_new(count);
    uint32_t table = qd_standard_table(8);
    if (!table) return p;
    uint32_t t = gr32(table), entries = (uint32_t)(int16_t)gr16(t + 6) + 1;
    for (uint32_t k = 0; k < count && k < entries && k < 256; ++k)
        for (int j = 0; j < 3; ++j) p->rgb[k][j] = (float)gr16(t + 8 + 8 * k + 2 + 2 * (uint32_t)j) / 65535.0f;
    s32_handle_dispose(table);
    memset(p->rgb[0], 0, count ? sizeof(p->rgb[0]) : 0);
    if (count > 255) p->rgb[255][0] = p->rgb[255][1] = p->rgb[255][2] = 1;
    return p;
}

BRIDGE(b_CGPaletteCreateDefaultColorPalette) { R32(c, palette_give(default_palette(256))); }
BRIDGE(b_CGPaletteCreateWithDisplay) { R32(c, 0); }
BRIDGE(b_CGPaletteCreateWithCapacity) { R32(c, palette_give(default_palette(A(c, 0)))); }

BRIDGE(b_CGPaletteCreateWithSamples)
{
    if (!A(c, 0) && A(c, 1)) {
        R32(c, 0);
        return;
    }
    struct palette *p = palette_new(A(c, 1));
    if (p->count) memcpy(p->rgb, g2h(A(c, 0)), sizeof(float[3]) * p->count);
    R32(c, palette_give(p));
}

BRIDGE(b_CGPaletteCreateWithByteSamples)
{
    if (!A(c, 0) && A(c, 1)) {
        R32(c, 0);
        return;
    }
    struct palette *p = palette_new(A(c, 1));
    for (uint32_t k = 0; k < p->count; ++k)
        for (uint32_t j = 0; j < 3; ++j) p->rgb[k][j] = (float)gr8(A(c, 0) + 3 * k + j) / 255.0f;
    R32(c, palette_give(p));
}

BRIDGE(b_CGPaletteRelease)
{
    struct palette *p = palette_of(A(c, 0));
    if (!p) return;
    handle_drop(A(c, 0));
    free(p);
}

BRIDGE(b_CGPaletteGetColorAtIndex)
{
    uint32_t out = A(c, 0);
    struct palette *p = palette_of(A(c, 1));
    float rgb[3] = {0, 0, 0};
    if (p && A(c, 2) < p->count) memcpy(rgb, p->rgb[A(c, 2)], sizeof(rgb));
    if (out) memcpy(g2h(out), rgb, sizeof(rgb));
    c->pop = 4;
    R32(c, out);
}

BRIDGE(b_CGPaletteGetIndexForColor)
{
    struct palette *p = palette_of(A(c, 0));
    float want[3] = {AF(c, 1), AF(c, 2), AF(c, 3)};
    uint32_t best = 0xffffffffu;
    double best_d = 1;
    for (uint32_t k = 0; p && k < p->count; ++k) {
        double d = 0;
        for (int j = 0; j < 3; ++j) d += (double)(p->rgb[k][j] - want[j]) * (p->rgb[k][j] - want[j]);
        if (d < best_d) {
            best_d = d;
            best = k;
        }
    }
    R32(c, best);
}

BRIDGE(b_CGPaletteGetNumberOfSamples)
{
    struct palette *p = palette_of(A(c, 0));
    R32(c, p ? p->count : 0);
}

BRIDGE(b_CGPaletteSetColorAtIndex)
{
    struct palette *p = palette_of(A(c, 0));
    if (!p || A(c, 4) >= p->count) return;
    float rgb[3] = {AF(c, 1), AF(c, 2), AF(c, 3)};
    memcpy(p->rgb[A(c, 4)], rgb, sizeof(rgb));
}

static struct palette *palette_copy(const struct palette *p)
{
    struct palette *q = palette_new(p->count);
    memcpy(q->rgb, p->rgb, sizeof(float[3]) * p->count);
    return q;
}

BRIDGE(b_CGPaletteCreateCopy)
{
    struct palette *p = palette_of(A(c, 0));
    R32(c, p ? palette_give(palette_copy(p)) : 0);
}

BRIDGE(b_CGPaletteIsEqualToPalette)
{
    struct palette *a = palette_of(A(c, 0)), *b = palette_of(A(c, 1));
    int same = a == b || (a && b && a->count == b->count && !memcmp(a->rgb, b->rgb, sizeof(float[3]) * a->count));
    R32(c, same);
}

BRIDGE(b_CGPaletteCreateFromPaletteBlendedWithColor)
{
    struct palette *p = palette_of(A(c, 0));
    if (!p) {
        R32(c, 0);
        return;
    }
    float f = AF(c, 1);
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    float tint[3] = {AF(c, 2), AF(c, 3), AF(c, 4)};
    struct palette *q = palette_copy(p);
    for (uint32_t k = 0; k < q->count; ++k)
        for (int j = 0; j < 3; ++j) q->rgb[k][j] = q->rgb[k][j] * (1 - f) + tint[j] * f;
    R32(c, palette_give(q));
}

static const struct bridge_def defs[] = {
    BFN("_CGDataProviderCreate", b_CGDataProviderCreate),
    BFN("_CGDataProviderCreateDirectAccess", b_CGDataProviderCreateDirectAccess),
    BFN("_CGDisplayBestModeForParametersAndRefreshRateWithProperty",
        b_CGDisplayBestModeForParametersAndRefreshRateWithProperty),
    BFN("_CGEventCreateScrollWheelEvent", b_CGEventCreateScrollWheelEvent),
    BFN("_CGGLContextCreate", b_CGGLContextCreate),
    BFN("_CGGLContextUpdateViewportSize", b_CGGLContextUpdateViewportSize),
    BFN("_CGPostMouseEvent", b_CGPostMouseEvent),
    BFN("_CGPostScrollWheelEvent", b_CGPostScrollWheelEvent),
    BFN("_CGPaletteCreateDefaultColorPalette", b_CGPaletteCreateDefaultColorPalette),
    BFN("_CGPaletteCreateWithDisplay", b_CGPaletteCreateWithDisplay),
    BFN("_CGPaletteCreateWithCapacity", b_CGPaletteCreateWithCapacity),
    BFN("_CGPaletteCreateWithSamples", b_CGPaletteCreateWithSamples),
    BFN("_CGPaletteCreateWithByteSamples", b_CGPaletteCreateWithByteSamples),
    BFN("_CGPaletteRelease", b_CGPaletteRelease),
    BFN("_CGPaletteGetColorAtIndex", b_CGPaletteGetColorAtIndex),
    BFN("_CGPaletteGetIndexForColor", b_CGPaletteGetIndexForColor),
    BFN("_CGPaletteGetNumberOfSamples", b_CGPaletteGetNumberOfSamples),
    BFN("_CGPaletteSetColorAtIndex", b_CGPaletteSetColorAtIndex),
    BFN("_CGPaletteCreateCopy", b_CGPaletteCreateCopy),
    BFN("_CGPaletteIsEqualToPalette", b_CGPaletteIsEqualToPalette),
    BFN("_CGPaletteCreateFromPaletteBlendedWithColor", b_CGPaletteCreateFromPaletteBlendedWithColor),
};

void cg_more_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
