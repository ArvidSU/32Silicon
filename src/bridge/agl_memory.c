#include <stdint.h>
#include <string.h>

#include "bridge.h"
#include "../cpu/cpu.h"
#include "../gmem.h"

/* the memory functions of AGL/glm.h */

#define SIGNED(c, i) ((int32_t)A(c, i))

enum { NO_ERROR, INVALID_ENUM, INVALID_VALUE, INVALID_OPERATION, OUT_OF_MEMORY };
enum { PAGE_ALLOCATE = 1, PAGE_FREE, ZERO, COPY, SET_UBYTE, SET_USHORT, SET_UINT, SET_DOUBLE, FUNCTIONS };

static uint32_t functions[FUNCTIONS];
static int32_t page_size = 32768;
static uint32_t error;

static void fail(uint32_t code) { if (!error) error = code; }

BRIDGE(b_glmSetMode) { if (A(c, 0) < 1 || A(c, 0) > 4) fail(INVALID_ENUM); }

BRIDGE(b_glmSetFunc)
{
    if (A(c, 0) < PAGE_ALLOCATE || A(c, 0) >= FUNCTIONS) fail(INVALID_ENUM);
    else functions[A(c, 0)] = A(c, 1);
}

BRIDGE(b_glmSetInteger)
{
    if (A(c, 0) == 1) page_size = SIGNED(c, 1);
    else fail(INVALID_ENUM);
}

BRIDGE(b_glmGetInteger)
{
    if (A(c, 0) < 1 || A(c, 0) > 4) fail(INVALID_ENUM);
    R32(c, A(c, 0) == 1 ? (uint32_t)page_size : 0);
}

BRIDGE(b_glmGetError)
{
    R32(c, error);
    error = NO_ERROR;
}

BRIDGE(b_glmPageFreeAll) { (void)c; }

static uint32_t aligned(int32_t size, uint32_t alignment)
{
    if (size < 0) return 0;
    uint32_t block = gmalloc((uint32_t)size + 2 * alignment);
    if (!block) return 0;
    uint32_t p = (block + alignment) & ~(alignment - 1);
    if (p - block < 4) p += alignment;
    gw32(p - 4, block);
    return p;
}

static void aligned_free(uint32_t p) { if (p) gfree(gr32(p - 4)); }

BRIDGE(b_glmMalloc) { R32(c, SIGNED(c, 0) < 0 ? 0 : gmalloc(A(c, 0) ? A(c, 0) : 1)); }

BRIDGE(b_glmCalloc)
{
    uint64_t size = (uint64_t)A(c, 0) * A(c, 1);
    R32(c, SIGNED(c, 0) < 0 || SIGNED(c, 1) < 0 || size > INT32_MAX ? 0 : gcalloc(1, size ? (uint32_t)size : 1));
}

BRIDGE(b_glmRealloc) { R32(c, SIGNED(c, 1) < 0 ? 0 : grealloc(A(c, 0), A(c, 1) ? A(c, 1) : 1)); }
BRIDGE(b_glmFree) { if (A(c, 0)) gfree(A(c, 0)); }
BRIDGE(b_glmVecAlloc) { R32(c, aligned(SIGNED(c, 0), 16)); }
BRIDGE(b_glmDCBAlloc) { R32(c, SIGNED(c, 0) > INT32_MAX - 31 ? 0 : aligned(SIGNED(c, 0) < 0 ? -1 : (int32_t)((A(c, 0) + 31) & ~31u), 32)); }
BRIDGE(b_glmVecFree) { aligned_free(A(c, 0)); }

static int own(struct gcall *c, int which, int words)
{
    if (functions[which]) cpu_call(functions[which], c->args, (unsigned)words);
    return functions[which] != 0;
}

BRIDGE(b_glmZero)
{
    if (own(c, ZERO, 4)) return;
    if (SIGNED(c, 1) <= 0) return;
    for (int32_t y = 0; y < SIGNED(c, 2); ++y) memset(g2h(A(c, 0) + (uint32_t)(y * SIGNED(c, 3))), 0, A(c, 1));
}

BRIDGE(b_glmCopy)
{
    if (own(c, COPY, 6)) return;
    if (SIGNED(c, 2) <= 0) return;
    for (int32_t y = 0; y < SIGNED(c, 3); ++y)
        memmove(g2h(A(c, 1) + (uint32_t)(y * SIGNED(c, 5))), g2h(A(c, 0) + (uint32_t)(y * SIGNED(c, 4))), A(c, 2));
}

#define FILL(name, which, words, type, value) \
    BRIDGE(b_##name) \
    { \
        if (own(c, which, words)) return; \
        for (int32_t y = 0; y < SIGNED(c, 2); ++y) \
            for (int32_t x = 0; x < SIGNED(c, 1); ++x) { \
                type v = (type)value; \
                memcpy(g2h(A(c, 0) + (uint32_t)(y * SIGNED(c, 3) + x) * (uint32_t)sizeof(type)), &v, sizeof(v)); \
            } \
    }

FILL(glmSetUByte, SET_UBYTE, 5, uint8_t, A(c, 4))
FILL(glmSetUShort, SET_USHORT, 5, uint16_t, A(c, 4))
FILL(glmSetUInt, SET_UINT, 5, uint32_t, A(c, 4))
FILL(glmSetDouble, SET_DOUBLE, 6, double, AD(c, 4))

static const struct bridge_def defs[] = {
    BFN("_glmSetMode", b_glmSetMode),
    BFN("_glmSetFunc", b_glmSetFunc),
    BFN("_glmSetInteger", b_glmSetInteger),
    BFN("_glmGetInteger", b_glmGetInteger),
    BFN("_glmGetError", b_glmGetError),
    BFN("_glmPageFreeAll", b_glmPageFreeAll),
    BFN("_glmMalloc", b_glmMalloc),
    BFN("_glmCalloc", b_glmCalloc),
    BFN("_glmRealloc", b_glmRealloc),
    BFN("_glmFree", b_glmFree),
    BFN("_glmVecAlloc", b_glmVecAlloc),
    BFN("_glmVecFree", b_glmVecFree),
    BFN("_glmDCBAlloc", b_glmDCBAlloc),
    BFN("_glmDCBFree", b_glmVecFree),
    BFN("_glmZero", b_glmZero),
    BFN("_glmCopy", b_glmCopy),
    BFN("_glmSetUByte", b_glmSetUByte),
    BFN("_glmSetUShort", b_glmSetUShort),
    BFN("_glmSetUInt", b_glmSetUInt),
    BFN("_glmSetDouble", b_glmSetDouble),
};

void bridge_agl_memory_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
