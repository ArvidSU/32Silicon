#include <Carbon/Carbon.h>

#include "bridge.h"
#include "handles.h"
#include "window.h"

#include <pthread.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

OSStatus s32_ae_to_host(uint32_t desc, AEDesc *out);
void s32_ae_store_host(uint32_t desc, const AEDesc *d);

#define FAIL(c, v)                      \
    do {                                \
        R32(c, (uint32_t)(int32_t)(v)); \
        return;                         \
    } while (0)

static ICInstance own;
static pthread_once_t own_once = PTHREAD_ONCE_INIT;

static void start_own(void) { ICStart(&own, 'S32s'); }

static ICInstance instance(uint32_t g)
{
    if (g && handle_is(g)) return (ICInstance)handle_host(g);
    pthread_once(&own_once, start_own);
    return own;
}

static Handle host_copy(uint32_t g)
{
    uint32_t n = g && gr32(g) ? s32_handle_size(g) : 0;
    Handle h = NewHandle((Size)n);
    if (h && n) memcpy(*h, g2h(gr32(g)), n);
    return h;
}

static int32_t copy_back(Handle h, uint32_t g)
{
    uint32_t n = h ? (uint32_t)GetHandleSize(h) : 0;
    int32_t err = s32_handle_resize(g, n);
    if (!err && n) memcpy(g2h(gr32(g)), *h, n);
    return err;
}

static const void *ptr(uint32_t g) { return g ? g2h(g) : NULL; }

BRIDGE(b_ICCountMapEntries)
{
    if (!A(c, 1) || !A(c, 2)) FAIL(c, paramErr);
    Handle h = host_copy(A(c, 1));
    long n = 0;
    OSStatus err = ICCountMapEntries(instance(A(c, 0)), h, &n);
    gw32(A(c, 2), (uint32_t)n);
    DisposeHandle(h);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICGetIndMapEntry)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    Handle h = host_copy(A(c, 1));
    long pos = 0;
    OSStatus err = ICGetIndMapEntry(instance(A(c, 0)), h, (long)(int32_t)A(c, 2), &pos, (ICMapEntry *)ptr(A(c, 4)));
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)pos);
    DisposeHandle(h);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICGetMapEntry)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    Handle h = host_copy(A(c, 1));
    OSStatus err = ICGetMapEntry(instance(A(c, 0)), h, (long)(int32_t)A(c, 2), (ICMapEntry *)ptr(A(c, 3)));
    DisposeHandle(h);
    R32(c, (uint32_t)err);
}

static void change(struct gcall *c, int op)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    Handle h = host_copy(A(c, 1));
    ICInstance inst = instance(A(c, 0));
    OSStatus err;
    if (op == 0) err = ICAddMapEntry(inst, h, (const ICMapEntry *)ptr(A(c, 2)));
    else if (op == 1) err = ICSetMapEntry(inst, h, (long)(int32_t)A(c, 2), (const ICMapEntry *)ptr(A(c, 3)));
    else err = ICDeleteMapEntry(inst, h, (long)(int32_t)A(c, 2));
    if (!err) err = copy_back(h, A(c, 1));
    DisposeHandle(h);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICAddMapEntry) { change(c, 0); }
BRIDGE(b_ICSetMapEntry) { change(c, 1); }
BRIDGE(b_ICDeleteMapEntry) { change(c, 2); }

BRIDGE(b_ICMapEntriesFilename)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    Handle h = host_copy(A(c, 1));
    OSStatus err = ICMapEntriesFilename(instance(A(c, 0)), h, ptr(A(c, 2)), (ICMapEntry *)ptr(A(c, 3)));
    DisposeHandle(h);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICMapEntriesTypeCreator)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    Handle h = host_copy(A(c, 1));
    OSStatus err = ICMapEntriesTypeCreator(instance(A(c, 0)), h, A(c, 2), A(c, 3), ptr(A(c, 4)), (ICMapEntry *)ptr(A(c, 5)));
    DisposeHandle(h);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICFindPrefHandle)
{
    if (!A(c, 1) || !A(c, 3)) FAIL(c, paramErr);
    Handle h = NewHandle(0);
    ICAttr attr = 0;
    OSStatus err = ICFindPrefHandle(instance(A(c, 0)), ptr(A(c, 1)), &attr, h);
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)attr);
    int32_t copied = copy_back(h, A(c, 3));
    DisposeHandle(h);
    R32(c, (uint32_t)(err ? err : copied));
}

BRIDGE(b_ICGetPrefHandle)
{
    if (!A(c, 1) || !A(c, 3)) FAIL(c, paramErr);
    Handle h = NULL;
    ICAttr attr = 0;
    OSStatus err = ICGetPrefHandle(instance(A(c, 0)), ptr(A(c, 1)), &attr, &h);
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)attr);
    uint32_t g = 0;
    if (h) {
        uint32_t n = (uint32_t)GetHandleSize(h);
        g = s32_handle_new(n, 0);
        if (g && n) memcpy(g2h(gr32(g)), *h, n);
        DisposeHandle(h);
    }
    gw32(A(c, 3), g);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICSetPrefHandle)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    Handle h = host_copy(A(c, 3));
    OSStatus err = ICSetPrefHandle(instance(A(c, 0)), ptr(A(c, 1)), A(c, 2), A(c, 3) ? h : NULL);
    DisposeHandle(h);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICGetDefaultPref)
{
    if (!A(c, 1) || !A(c, 2)) FAIL(c, paramErr);
    Handle h = NewHandle(0);
    OSStatus err = ICGetDefaultPref(instance(A(c, 0)), ptr(A(c, 1)), h);
    int32_t copied = copy_back(h, A(c, 2));
    DisposeHandle(h);
    R32(c, (uint32_t)(err ? err : copied));
}

BRIDGE(b_ICParseURL)
{
    if (!A(c, 4) || !A(c, 5) || !A(c, 6)) FAIL(c, paramErr);
    long start = (long)(int32_t)gr32(A(c, 4)), end = (long)(int32_t)gr32(A(c, 5));
    Handle url = NewHandle(0);
    OSStatus err = ICParseURL(instance(A(c, 0)), ptr(A(c, 1)), ptr(A(c, 2)), (long)(int32_t)A(c, 3), &start, &end, url);
    gw32(A(c, 4), (uint32_t)start);
    gw32(A(c, 5), (uint32_t)end);
    if (!err) err = copy_back(url, A(c, 6));
    DisposeHandle(url);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICCreateGURLEvent)
{
    if (!A(c, 2) || !A(c, 3)) FAIL(c, paramErr);
    Handle url = host_copy(A(c, 2));
    AppleEvent ev = {typeNull, NULL};
    OSStatus err = ICCreateGURLEvent(instance(A(c, 0)), A(c, 1), url, &ev);
    DisposeHandle(url);
    s32_ae_store_host(A(c, 3), err ? NULL : &ev);
    AEDisposeDesc(&ev);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICSendGURLEvent)
{
    if (!A(c, 1)) FAIL(c, paramErr);
    AppleEvent ev = {typeNull, NULL};
    OSStatus err = s32_ae_to_host(A(c, 1), &ev);
    if (!err && ev.descriptorType != typeAppleEvent) err = paramErr;
    if (!err && !s32_headless()) err = ICSendGURLEvent(instance(A(c, 0)), &ev);
    AEDisposeDesc(&ev);
    R32(c, (uint32_t)err);
}

static const struct bridge_def defs[] = {
    BFN("_ICCountMapEntries", b_ICCountMapEntries),
    BFN("_ICGetIndMapEntry", b_ICGetIndMapEntry),
    BFN("_ICGetMapEntry", b_ICGetMapEntry),
    BFN("_ICAddMapEntry", b_ICAddMapEntry),
    BFN("_ICSetMapEntry", b_ICSetMapEntry),
    BFN("_ICDeleteMapEntry", b_ICDeleteMapEntry),
    BFN("_ICMapEntriesFilename", b_ICMapEntriesFilename),
    BFN("_ICMapEntriesTypeCreator", b_ICMapEntriesTypeCreator),
    BFN("_ICFindPrefHandle", b_ICFindPrefHandle),
    BFN("_ICGetPrefHandle", b_ICGetPrefHandle),
    BFN("_ICSetPrefHandle", b_ICSetPrefHandle),
    BFN("_ICGetDefaultPref", b_ICGetDefaultPref),
    BFN("_ICParseURL", b_ICParseURL),
    BFN("_ICCreateGURLEvent", b_ICCreateGURLEvent),
    BFN("_ICSendGURLEvent", b_ICSendGURLEvent),
};

void ic_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
