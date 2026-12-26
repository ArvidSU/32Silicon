/* A program linked at 0x1000 shares its first 16 KB host page with page zero. While that page is closed, null accesses
   fault, and the loads that belong to the program's code are made here, from a copy. */
#include "interp.h"
#include "low_page.h"

#if defined(__aarch64__)
#include <mach/mach.h>
#include <sys/ucontext.h>

enum { LOW_HITS = 4096 };

static void low_bytes(uint32_t address, uint8_t *bytes, unsigned n)
{
    for (unsigned k = 0; k < n; ++k)
        bytes[k] = address + k < GMEM_LOW ? gmem_low[address + k] : *(const uint8_t *)g2h(address + k);
}

static uint64_t base_register(const _STRUCT_ARM_THREAD_STATE64 *ss, unsigned r) { return r == 31 ? ss->__sp : r == 30 ? ss->__lr : r == 29 ? ss->__fp : ss->__x[r]; }

static void set_register(_STRUCT_ARM_THREAD_STATE64 *ss, unsigned r, uint64_t v, int stack)
{
    if (r < 29) ss->__x[r] = v;
    else if (r == 29) ss->__fp = v;
    else if (r == 30) ss->__lr = v;
    else if (stack) ss->__sp = v;
}

static uint64_t get_register(const _STRUCT_ARM_THREAD_STATE64 *ss, unsigned r) { return r == 31 ? 0 : base_register(ss, r); }

struct access {
    uint64_t address;
    unsigned bytes;
    unsigned count;
    int vector, load, sign;
    int lane, repeat; /* one element of a vector (-1: none), or every element of its first repeat bytes */
    unsigned rt[4];
    int writeback;
    unsigned rn;
    uint64_t base;
};

/* LD1 and ST1 of whole registers or of one element, and LD1R */
static int decode_structure(const _STRUCT_ARM_THREAD_STATE64 *ss, uint32_t insn, struct access *a)
{
    unsigned q = (insn >> 30) & 1, size = (insn >> 10) & 3, opcode = (insn >> 12) & 15, rm = (insn >> 16) & 31;
    int single = (insn >> 24) & 1, post = (insn >> 23) & 1;
    if ((insn & 0xBE000000u) != 0x0C000000u || (insn & 0x00200000u) || (!post && rm)) return 0;
    a->vector = 1;
    a->load = (insn >> 22) & 1;
    a->address = a->base;
    if (!single) {
        a->count = opcode == 7 ? 1 : opcode == 10 ? 2 : opcode == 6 ? 3 : opcode == 2 ? 4 : 0;
        a->bytes = q ? 16 : 8;
        for (unsigned k = 1; k < a->count; ++k) a->rt[k] = (a->rt[0] + k) & 31;
    } else if (opcode == 12 && a->load) {
        a->bytes = 1u << size;
        a->repeat = q ? 16 : 8;
    } else if (!(opcode & 2) && opcode < 12) {
        unsigned scale = opcode >> 2, index = q << 3 | (opcode & 1) << 2 | size;
        if (scale == 2 && (size & 1)) {
            scale = 3;
            if (size != 1 || (opcode & 1)) return 0;
        } else if (size & ((1u << scale) - 1)) {
            return 0;
        }
        a->bytes = 1u << scale;
        a->lane = (int)(index >> scale);
    } else {
        return 0;
    }
    a->writeback = post;
    a->base += rm == 31 ? a->bytes * a->count : get_register(ss, rm);
    return a->count != 0;
}

static int decode(const _STRUCT_ARM_THREAD_STATE64 *ss, uint32_t insn, struct access *a)
{
    unsigned size = insn >> 30, opc = (insn >> 22) & 3;
    memset(a, 0, sizeof(*a));
    a->rn = (insn >> 5) & 31;
    a->rt[0] = insn & 31;
    a->count = 1;
    a->lane = -1;
    uint64_t base = a->base = base_register(ss, a->rn);
    if ((insn & 0x3E000000u) == 0x0C000000u) return decode_structure(ss, insn, a);
    if ((insn & 0x3A000000u) == 0x28000000u) {
        unsigned mode = (insn >> 23) & 3;
        a->vector = (insn >> 26) & 1;
        a->load = (insn >> 22) & 1;
        if (size == 3 || (!a->vector && size == 1 && (!a->load || !mode))) return 0;
        a->bytes = a->vector ? 4u << size : size == 2 ? 8 : 4;
        a->sign = !a->vector && size == 1 ? 8 : 0;
        a->count = 2;
        a->rt[1] = (insn >> 10) & 31;
        uint64_t offset = (uint64_t)((int64_t)((int32_t)(insn << 10) >> 25) * (int64_t)a->bytes);
        a->address = mode == 1 ? base : base + offset;
        a->writeback = mode & 1;
        a->base = base + offset;
        return 1;
    }
    a->bytes = 1u << size;
    if ((insn & 0x3FFFFC00u) == 0x08DFFC00u || (insn & 0x3FFFFC00u) == 0x38BFC000u) {
        a->address = base;
        a->load = 1;
        return 1;
    }
    if ((insn & 0x3FFFFC00u) == 0x089FFC00u) {
        a->address = base;
        return 1;
    }
    a->load = opc & 1;
    a->vector = (insn >> 26) & 1;
    if (a->vector && opc >= 2) {
        if (size) return 0;
        a->bytes = 16;
    } else if (opc >= 2) {
        if (size == 3 || (size == 2 && opc == 3)) return 0;
        a->load = 1;
        a->sign = opc == 2 ? 8 : 4;
    }
    uint64_t offset = (uint64_t)(int64_t)((int32_t)(insn << 11) >> 23);
    if ((insn & 0x3B000000u) == 0x39000000u) {
        a->address = base + (uint64_t)((insn >> 10) & 0xfff) * a->bytes;
        return 1;
    }
    if ((insn & 0x3B200000u) == 0x38000000u) {
        unsigned mode = (insn >> 10) & 3;
        a->address = mode == 1 ? base : base + offset;
        a->writeback = mode & 1;
        a->base = base + offset;
        return 1;
    }
    if ((insn & 0x3B200C00u) == 0x38200800u) {
        unsigned option = (insn >> 13) & 7, shift = (insn >> 12) & 1 ? (unsigned)__builtin_ctz(a->bytes) : 0;
        uint64_t index = get_register(ss, (insn >> 16) & 31);
        if (option == 2) index = (uint32_t)index;
        else if (option == 6) index = (uint64_t)(int64_t)(int32_t)index;
        else if (option != 3 && option != 7) return 0;
        a->address = base + (index << shift);
        return 1;
    }
    if ((insn & 0x3F200C00u) == 0x19000000u) {
        a->address = base + offset;
        return 1;
    }
    return 0;
}

int low_page_access(void *context, int host)
{
    static uint32_t hits;
    if (__atomic_add_fetch(&hits, 1, __ATOMIC_RELAXED) > LOW_HITS) return 0;
    ucontext_t *uc = context;
    _STRUCT_ARM_THREAD_STATE64 *ss = &uc->uc_mcontext->__ss;
    uintptr_t pc = (uintptr_t)arm_thread_state64_get_pc(*ss);
    struct access a;
    if (!decode(ss, *(const uint32_t *)pc, &a)) return 0;
    uint64_t at = a.address - (uintptr_t)gmem_base;
    unsigned total = a.bytes * a.count;
    if (at >= GMEM_LOW || (a.load ? !host && at < GMEM_PAGE : !host || at + total > GMEM_PAGE)) return 0;
    for (unsigned k = 0; k < a.count; ++k) {
        uint8_t v[16] = {0};
        uint32_t where = (uint32_t)at + k * a.bytes;
        uint8_t *vector = (uint8_t *)&uc->uc_mcontext->__ns.__v[a.rt[k]] + (a.lane > 0 ? (unsigned)a.lane * a.bytes : 0);
        if (!a.load) {
            uint64_t x = a.vector ? 0 : get_register(ss, a.rt[k]);
            memcpy(gmem_low + where, a.vector ? (const void *)vector : (const void *)&x, a.bytes);
            continue;
        }
        low_bytes(where, v, a.bytes);
        for (int n = (int)a.bytes; n < a.repeat; ++n) v[n] = v[n - (int)a.bytes];
        if (a.vector) {
            memcpy(vector, v, a.lane >= 0 ? a.bytes : 16);
            continue;
        }
        uint64_t x;
        memcpy(&x, v, 8);
        if (a.sign) {
            unsigned shift = 64 - 8 * a.bytes;
            x = (uint64_t)((int64_t)(x << shift) >> shift);
            if (a.sign == 4) x = (uint32_t)x;
        }
        set_register(ss, a.rt[k], x, 0);
    }
    if (a.writeback) set_register(ss, a.rn, a.base, 1);
    arm_thread_state64_set_pc_fptr(*ss, (void *)(pc + 4));
    return 1;
}
#else
int low_page_access(void *context, int host) { return 0; }
#endif
