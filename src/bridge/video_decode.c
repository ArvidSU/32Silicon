#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <dlfcn.h>
#include <stdlib.h>

#include "bridge.h"
#include "cf.h"
#include "handles.h"
#include "../cpu/cpu.h"
#include "../gmem.h"

/* VideoDecodeAcceleration */

enum { NOT_SUPPORTED = -12470, BAD_CONFIGURATION = -12472, DECODER_FAILED = -12473 };

struct decoder {
    void *host;
    uint32_t function, refcon, handle;
};

typedef void (*output_fn)(void *, CFDictionaryRef, OSStatus, uint32_t, CVImageBufferRef);

static void *library(const char *name)
{
    static void *lib;
    if (!lib) lib = dlopen("/System/Library/Frameworks/VideoDecodeAcceleration.framework/VideoDecodeAcceleration", RTLD_LAZY);
    return lib ? dlsym(lib, name) : NULL;
}

static void output(void *user, CFDictionaryRef info, OSStatus status, uint32_t flags, CVImageBufferRef image)
{
    struct decoder *d = user;
    uint32_t args[] = {d->refcon, info ? s32_cf_to_guest(info) : 0, (uint32_t)status, flags, image ? s32_cf_to_guest(image) : 0};
    if (d->function) cpu_call(d->function, args, 5);
}

BRIDGE(b_VDADecoderCreate)
{
    OSStatus (*create)(CFDictionaryRef, CFDictionaryRef, output_fn *, void *, void **) =
        (OSStatus (*)(CFDictionaryRef, CFDictionaryRef, output_fn *, void *, void **))library("VDADecoderCreate");
    if (A(c, 4)) gw32(A(c, 4), 0);
    if (!A(c, 0) || !A(c, 4)) {
        R32(c, (uint32_t)BAD_CONFIGURATION);
        return;
    }
    struct decoder *d = calloc(1, sizeof(*d));
    if (!create || !d) {
        free(d);
        R32(c, (uint32_t)NOT_SUPPORTED);
        return;
    }
    d->function = A(c, 2);
    d->refcon = A(c, 3);
    OSStatus status = create(s32_cf_from_guest(A(c, 0)), s32_cf_from_guest(A(c, 1)), (output_fn *)(void *)output, d, &d->host);
    if (status || !d->host) {
        free(d);
        R32(c, (uint32_t)(status ? status : DECODER_FAILED));
        return;
    }
    d->handle = handle_for_opaque(d);
    gw32(A(c, 4), d->handle);
    R32(c, 0);
}

BRIDGE(b_VDADecoderDecode)
{
    OSStatus (*decode)(void *, uint32_t, CFTypeRef, CFDictionaryRef) =
        (OSStatus (*)(void *, uint32_t, CFTypeRef, CFDictionaryRef))library("VDADecoderDecode");
    struct decoder *d = handle_host(A(c, 0));
    R32(c, d && A(c, 2) ? (uint32_t)decode(d->host, A(c, 1), s32_cf_from_guest(A(c, 2)), s32_cf_from_guest(A(c, 3)))
                        : (uint32_t)BAD_CONFIGURATION);
}

BRIDGE(b_VDADecoderFlush)
{
    OSStatus (*flush)(void *, uint32_t) = (OSStatus (*)(void *, uint32_t))library("VDADecoderFlush");
    struct decoder *d = handle_host(A(c, 0));
    R32(c, d ? (uint32_t)flush(d->host, A(c, 1)) : (uint32_t)BAD_CONFIGURATION);
}

BRIDGE(b_VDADecoderDestroy)
{
    OSStatus (*destroy)(void *) = (OSStatus (*)(void *))library("VDADecoderDestroy");
    struct decoder *d = handle_host(A(c, 0));
    if (!d) {
        R32(c, (uint32_t)BAD_CONFIGURATION);
        return;
    }
    R32(c, (uint32_t)destroy(d->host));
    handle_drop(A(c, 0));
    free(d);
}

#define KEY(name) \
    static void init_##name(uint32_t address) \
    { \
        const CFStringRef *key = library("kVDADecoderConfiguration_" #name); \
        gw32(address, s32_cf_to_guest(key ? *key : CFSTR(#name))); \
    }

KEY(Height)
KEY(Width)
KEY(SourceFormat)
KEY(avcCData)

static const struct bridge_def defs[] = {
    BFN("_VDADecoderCreate", b_VDADecoderCreate),
    BFN("_VDADecoderDecode", b_VDADecoderDecode),
    BFN("_VDADecoderFlush", b_VDADecoderFlush),
    BFN("_VDADecoderDestroy", b_VDADecoderDestroy),
    BDATA("_kVDADecoderConfiguration_Height", 4, init_Height),
    BDATA("_kVDADecoderConfiguration_Width", 4, init_Width),
    BDATA("_kVDADecoderConfiguration_SourceFormat", 4, init_SourceFormat),
    BDATA("_kVDADecoderConfiguration_avcCData", 4, init_avcCData),
};

void bridge_video_decode_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
