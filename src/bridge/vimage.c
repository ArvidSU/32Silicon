#include <Accelerate/Accelerate.h>
#include <stdlib.h>
#include <string.h>

#include "bridge.h"
#include "handles.h"
#include "../cpu/cpu.h"
#include "../gmem.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

/* still there but no longer declared */
size_t vImageGetMinimumGeometryTempBufferSize(const vImage_Buffer *, const vImage_Buffer *, vImage_Flags, size_t);
size_t vImageGetMinimumTempBufferSizeForConvolution(const vImage_Buffer *, const vImage_Buffer *, uint32_t, uint32_t, vImage_Flags, size_t);
size_t vImageGetMinimumTempBufferSizeForHistogram(const vImage_Buffer *, const vImage_Buffer *, unsigned int, vImage_Flags, size_t);
size_t vImageGetMinimumTempBufferSizeForMinMax(const vImage_Buffer *, const vImage_Buffer *, vImagePixelCount, vImagePixelCount, vImage_Flags, size_t);

static vImage_Buffer *buffer_in(uint32_t from, vImage_Buffer *out)
{
    if (!from) return NULL;
    *out = (vImage_Buffer){.data = gp(gr32(from)), .height = gr32(from + 4), .width = gr32(from + 8), .rowBytes = gr32(from + 12)};
    return out;
}

/* one allocation: the pointers and then the buffers */
static const vImage_Buffer **buffers_in(uint32_t from, uint32_t count)
{
    if (!from) return NULL;
    const vImage_Buffer **list = calloc((size_t)count + 1, sizeof(*list) + sizeof(vImage_Buffer));
    vImage_Buffer *buffers = (vImage_Buffer *)(void *)(list + count + 1);
    for (uint32_t k = 0; k < count; ++k) list[k] = buffer_in(gr32(from + 4 * k), &buffers[k]);
    return list;
}

static void **pointers_in(uint32_t from, uint32_t count)
{
    if (!from) return NULL;
    void **list = calloc((size_t)count + 1, sizeof(*list));
    for (uint32_t k = 0; k < count; ++k) list[k] = gp(gr32(from + 4 * k));
    return list;
}

struct counts {
    vImagePixelCount *planes[4];
    uint32_t guest[4], entries;
    int only_read;
};

static void counts_in(struct counts *h, uint32_t from, int planes, uint32_t entries, int only_read)
{
    memset(h, 0, sizeof(*h));
    h->entries = entries;
    h->only_read = only_read;
    for (int k = 0; from && k < planes; ++k) {
        h->guest[k] = planes == 1 ? from : gr32(from + 4 * (uint32_t)k);
        if (!h->guest[k]) continue;
        h->planes[k] = calloc((size_t)entries + 1, sizeof(vImagePixelCount));
        for (uint32_t i = 0; only_read && i < entries; ++i) h->planes[k][i] = gr32(h->guest[k] + 4 * i);
    }
}

static void counts_out(struct counts *h)
{
    for (int k = 0; k < 4; ++k) {
        for (uint32_t i = 0; h->planes[k] && !h->only_read && i < h->entries; ++i) gw32(h->guest[k] + 4 * i, (uint32_t)h->planes[k][i]);
        free(h->planes[k]);
    }
}

/* a filter is the host's or lies in a buffer of the program */
static void *made_in(uint32_t value) { return handle_is_opaque(value) ? handle_host(value) : gp(value); }
static uint32_t made_out(void *host) { return host ? handle_for_opaque(host) : 0; }

#include "vimage_generated.h"

static __thread struct { uint32_t function, user; } kernel;

static void kernel_values(const float *x, float *y, unsigned long count, void *user)
{
    (void)user;
    uint32_t guest = gcalloc(2 * count + 1, 4), args[] = {guest, guest + 4 * (uint32_t)count, (uint32_t)count, kernel.user};
    if (!guest) return;
    memcpy(g2h(args[0]), x, count * 4);
    cpu_call(kernel.function, args, 4);
    memcpy(y, g2h(args[1]), count * 4);
    gfree(guest);
}

BRIDGE(b_vImageGetResamplingFilterSize)
{
    kernel.function = A(c, 1);
    kernel.user = 0;
    R32(c, (uint32_t)vImageGetResamplingFilterSize(AF(c, 0), A(c, 1) ? kernel_values : NULL, AF(c, 2), A(c, 3)));
}

BRIDGE(b_vImageNewResamplingFilterForFunctionUsingBuffer)
{
    __typeof__(kernel) before = kernel;
    kernel.function = A(c, 2);
    kernel.user = A(c, 4);
    R32(c, (uint32_t)vImageNewResamplingFilterForFunctionUsingBuffer(gp(A(c, 0)), AF(c, 1), A(c, 2) ? kernel_values : NULL, AF(c, 3), NULL,
                                                                     A(c, 5)));
    kernel = before;
}

static const struct bridge_def defs[] = {
    BFN("_vImageGetResamplingFilterSize", b_vImageGetResamplingFilterSize),
    BFN("_vImageNewResamplingFilterForFunctionUsingBuffer", b_vImageNewResamplingFilterForFunctionUsingBuffer),
};

void bridge_vimage_register(void)
{
    bridge_register(generated, sizeof(generated) / sizeof(generated[0]));
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
