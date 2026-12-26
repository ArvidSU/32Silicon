#include "cpu/cpu.h"
#include "gmem.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    CODE_BASE = 0x00400000,
    CODE_SIZE = 0x00100000,
    CASE_SIZE = 512,
    DATA_BASE = 0x00600000,
    DATA_SIZE = 0x00010000,
    SCRATCH = DATA_BASE,
    SCRATCH_SIZE = 0x1000,
    STATE_IN = DATA_BASE + 0x2000,
    STATE_OUT = DATA_BASE + 0x2100,
    SAVE_ESP = DATA_BASE + 0x2200,
    STACK_TOP = DATA_BASE + 0x8000,
    XMM_IN = DATA_BASE + 0x3000,
    XMM_OUT = DATA_BASE + 0x3100,
    FPU_IN = DATA_BASE + 0x3200,
    FPU_OUT = DATA_BASE + 0x3300,
    MM_IN = DATA_BASE + 0x3400,
    MM_OUT = DATA_BASE + 0x3500,
};

enum { F_CF = 1, F_PF = 4, F_AF = 0x10, F_ZF = 0x40, F_SF = 0x80, F_DF = 0x400, F_OF = 0x800 };
#define F_ARITH (F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF)

static uint64_t rng_state;

static uint32_t rnd(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return (uint32_t)(rng_state >> 16);
}

static uint32_t pick(uint32_t n)
{
    return rnd() % n;
}

static uint32_t interesting(void)
{
    static const uint32_t values[] = {0, 1, 2, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xffff,
                                      0x10000, 0x7fffffff, 0x80000000, 0xffffffff, 0xfffffffe,
                                      0x12345678, 0x55555555, 0xaaaaaaaa, 31, 32, 33, 63, 64};
    if (pick(3) == 0) return values[pick(sizeof(values) / sizeof(values[0]))];
    if (pick(2)) return rnd();
    return rnd() & 0xff;
}

struct emitter {
    uint8_t *p;
    uint8_t *start;
    uint32_t mask;
    int uses_xmm;
    int uses_fpu;
};

static void b(struct emitter *e, uint8_t v) { *e->p++ = v; }
static void d(struct emitter *e, uint32_t v) { memcpy(e->p, &v, 4); e->p += 4; }
static void w(struct emitter *e, uint16_t v) { memcpy(e->p, &v, 2); e->p += 2; }

static const uint8_t safe_regs[] = {0, 1, 2, 3, 5, 6, 7};

static uint8_t reg_any(void)
{
    return safe_regs[pick(7)];
}

static void modrm_reg(struct emitter *e, uint8_t reg)
{
    b(e, (uint8_t)(0xc0 | (reg << 3) | reg_any()));
}

static void modrm_mem(struct emitter *e, uint8_t reg)
{
    switch (pick(4)) {
    case 0:
        b(e, (uint8_t)(0x40 | (reg << 3) | 3));
        b(e, (uint8_t)(pick(16) * 4));
        break;
    case 1:
        b(e, (uint8_t)(0x04 | (reg << 3)));
        b(e, (uint8_t)((pick(4) << 6) | (6 << 3) | 3));
        break;
    case 2:
        b(e, (uint8_t)(0x44 | (reg << 3)));
        b(e, (uint8_t)((pick(4) << 6) | (6 << 3) | 3));
        b(e, (uint8_t)pick(64));
        break;
    default:
        b(e, (uint8_t)(0x05 | (reg << 3)));
        d(e, SCRATCH + 0x800 + pick(64) * 4);
        break;
    }
}

static void modrm_any(struct emitter *e, uint8_t reg)
{
    if (pick(2)) modrm_reg(e, reg);
    else modrm_mem(e, reg);
}

static void flags_test(struct emitter *e)
{
    switch (pick(3)) {
    case 0:
        b(e, 0x0f);
        b(e, (uint8_t)(0x90 | pick(16)));
        b(e, (uint8_t)(0xc0 | pick(4)));
        break;
    case 1:
        b(e, (uint8_t)(0x70 | pick(16)));
        b(e, 2);
        b(e, 0xb4);
        b(e, (uint8_t)rnd());
        break;
    default:
        b(e, 0x0f);
        b(e, (uint8_t)(0x40 | pick(16)));
        modrm_reg(e, reg_any());
        break;
    }
}

static void gen_alu(struct emitter *e)
{
    int opsize = pick(4) == 0;
    if (opsize) b(e, 0x66);
    uint8_t kind = (uint8_t)pick(8);
    uint8_t form = (uint8_t)pick(6);
    if (form < 4 && pick(5) == 0 && (form & 2) == 0 && kind != 7) {
        b(e, 0xf0);
        b(e, (uint8_t)((kind << 3) | form));
        modrm_mem(e, reg_any());
        return;
    }
    b(e, (uint8_t)((kind << 3) | form));
    if (form < 4) modrm_any(e, reg_any());
    else if (form == 4) b(e, (uint8_t)interesting());
    else if (opsize) w(e, (uint16_t)interesting());
    else d(e, interesting());
}

static void gen_group1(struct emitter *e)
{
    int opsize = pick(4) == 0;
    if (opsize) b(e, 0x66);
    static const uint8_t ops[] = {0x80, 0x81, 0x83};
    uint8_t op = ops[pick(3)];
    b(e, op);
    modrm_any(e, (uint8_t)pick(8));
    if (op == 0x81) {
        if (opsize) w(e, (uint16_t)interesting());
        else d(e, interesting());
    } else {
        b(e, (uint8_t)interesting());
    }
}

static void gen_incdec(struct emitter *e)
{
    if (pick(4) == 0) b(e, 0x66);
    if (pick(2)) {
        b(e, (uint8_t)(0x40 | (pick(2) << 3) | reg_any()));
    } else {
        b(e, pick(2) ? 0xfe : 0xff);
        modrm_any(e, (uint8_t)pick(2));
    }
}

static void gen_group3(struct emitter *e)
{
    int opsize = pick(4) == 0;
    if (opsize) b(e, 0x66);
    uint8_t wide = (uint8_t)pick(2);
    uint8_t reg = (uint8_t)pick(6);
    b(e, wide ? 0xf7 : 0xf6);
    modrm_any(e, reg);
    if (reg == 0 || reg == 1) {
        if (!wide) b(e, (uint8_t)interesting());
        else if (opsize) w(e, (uint16_t)interesting());
        else d(e, interesting());
    }
    if (reg >= 4) e->mask = F_CF | F_OF;
}

static void gen_div(struct emitter *e)
{
    unsigned size = pick(3);
    int is_signed = (int)pick(2);
    if (size == 0) {
        b(e, 0x0f); b(e, 0xb6); b(e, 0xc0);
        if (is_signed) { b(e, 0x66); b(e, 0x98); }
        b(e, 0x80); b(e, 0xe1); b(e, 0x7f);
        b(e, 0x80); b(e, 0xc9); b(e, 0x01);
        if (!is_signed) { b(e, 0x80); b(e, 0xc9); b(e, 0x80); }
        b(e, 0xf6);
        b(e, is_signed ? 0xf9 : 0xf1);
    } else if (size == 1) {
        if (is_signed) { b(e, 0x66); b(e, 0x99); } else { b(e, 0x31); b(e, 0xd2); }
        b(e, 0x66); b(e, 0x81); b(e, 0xe1); w(e, 0x7fff);
        b(e, 0x66); b(e, 0x83); b(e, 0xc9); b(e, 0x01);
        b(e, 0x66); b(e, 0xf7); b(e, is_signed ? 0xf9 : 0xf1);
    } else {
        if (is_signed) b(e, 0x99); else { b(e, 0x31); b(e, 0xd2); }
        b(e, 0x81); b(e, 0xe1); d(e, 0x7fffffff);
        b(e, 0x83); b(e, 0xc9); b(e, 0x01);
        b(e, 0xf7); b(e, is_signed ? 0xf9 : 0xf1);
    }
    e->mask = 0;
}

static void gen_shift(struct emitter *e)
{
    int opsize = pick(4) == 0;
    if (opsize) b(e, 0x66);
    uint8_t wide = (uint8_t)pick(2);
    uint8_t kind = (uint8_t)pick(8);
    if (kind == 6) kind = 4;
    unsigned bits = !wide ? 8 : opsize ? 16 : 32;
    uint32_t count;
    switch (pick(3)) {
    case 0:
        b(e, wide ? 0xc1 : 0xc0);
        modrm_any(e, kind);
        count = pick(4) == 0 ? pick(2) : pick(40);
        b(e, (uint8_t)count);
        break;
    case 1:
        b(e, wide ? 0xd1 : 0xd0);
        modrm_any(e, kind);
        count = 1;
        break;
    default:
        count = pick(4) == 0 ? pick(2) : pick(40);
        b(e, 0xb1);
        b(e, (uint8_t)count);
        b(e, wide ? 0xd3 : 0xd2);
        modrm_any(e, kind);
        break;
    }
    count &= 31;
    if (count == 0) {
        e->mask = F_ARITH;
        return;
    }
    if (kind <= 3) {
        e->mask = F_ARITH & ~F_OF;
        if (count == 1) e->mask |= F_OF;
        return;
    }
    e->mask = F_CF | F_PF | F_ZF | F_SF;
    if (count == 1) e->mask |= F_OF;
    if (kind != 7 && count >= bits) e->mask &= ~F_CF;
}

static void gen_double_shift(struct emitter *e)
{
    int opsize = pick(5) == 0;
    uint8_t right = (uint8_t)pick(2);
    uint32_t count = opsize ? pick(17) : pick(36);
    if (pick(2)) {
        if (opsize) b(e, 0x66);
        b(e, 0x0f);
        b(e, right ? 0xac : 0xa4);
        modrm_any(e, reg_any());
        b(e, (uint8_t)count);
    } else {
        b(e, 0xb1);
        b(e, (uint8_t)count);
        if (opsize) b(e, 0x66);
        b(e, 0x0f);
        b(e, right ? 0xad : 0xa5);
        modrm_any(e, reg_any());
    }
    count &= 31;
    if (!count) {
        e->mask = F_ARITH;
        return;
    }
    e->mask = F_ARITH & ~F_AF;
    if (count != 1) e->mask &= ~F_OF;
}

static void gen_bit(struct emitter *e)
{
    int opsize = pick(4) == 0;
    switch (pick(4)) {
    case 0: {
        static const uint8_t ops[] = {0xa3, 0xab, 0xb3, 0xbb};
        if (pick(2)) {
            if (opsize) b(e, 0x66);
            b(e, 0x0f);
            b(e, ops[pick(4)]);
            modrm_reg(e, reg_any());
        } else {
            b(e, 0xb8);
            d(e, pick(96));
            if (opsize) b(e, 0x66);
            b(e, 0x0f);
            b(e, ops[pick(4)]);
            modrm_mem(e, 0);
        }
        e->mask = F_CF;
        break;
    }
    case 1:
        if (opsize) b(e, 0x66);
        b(e, 0x0f);
        b(e, 0xba);
        modrm_any(e, (uint8_t)(4 + pick(4)));
        b(e, (uint8_t)rnd());
        e->mask = F_CF;
        break;
    case 2:
        if (opsize) b(e, 0x66);
        b(e, 0x0f);
        b(e, pick(2) ? 0xbc : 0xbd);
        modrm_any(e, reg_any());
        e->mask = F_ZF;
        break;
    default:
        b(e, 0x0f);
        b(e, (uint8_t)(0xc8 | reg_any()));
        e->mask = F_ARITH;
        break;
    }
}

static void gen_move(struct emitter *e)
{
    int opsize = pick(4) == 0;
    switch (pick(9)) {
    case 0: {
        static const uint8_t ops[] = {0xb6, 0xb7, 0xbe, 0xbf};
        if (opsize) b(e, 0x66);
        b(e, 0x0f);
        b(e, ops[pick(4)]);
        modrm_any(e, reg_any());
        break;
    }
    case 1:
        if (opsize) b(e, 0x66);
        b(e, 0x8d);
        b(e, (uint8_t)((pick(3) << 6) | (reg_any() << 3) | 4));
        b(e, (uint8_t)((pick(4) << 6) | (pick(8) << 3) | reg_any()));
        if ((e->p[-2] >> 6) == 1) b(e, (uint8_t)rnd());
        else if ((e->p[-2] >> 6) == 2 || (e->p[-1] & 7) == 5) d(e, rnd());
        break;
    case 2:
        if (opsize) b(e, 0x66);
        b(e, (uint8_t)(0x86 | pick(2)));
        modrm_any(e, reg_any());
        break;
    case 3:
    case 4: {
        int locked = pick(3) == 0;
        int exchange = pick(2) == 0;
        if (opsize) b(e, 0x66);
        if (locked) b(e, 0xf0);
        b(e, 0x0f);
        b(e, (uint8_t)((exchange ? 0xb0 : 0xc0) | pick(2)));
        if (locked) modrm_mem(e, reg_any());
        else modrm_any(e, reg_any());
        if (exchange) e->mask = F_ZF;
        break;
    }
    case 5:
        b(e, 0x0f);
        b(e, 0xc7);
        modrm_mem(e, 1);
        e->mask = F_ZF;
        break;
    case 6: {
        static const uint8_t ops[] = {0x98, 0x99, 0x9e, 0x9f, 0xf8, 0xf9, 0xf5};
        if (opsize) b(e, 0x66);
        b(e, ops[pick(7)]);
        break;
    }
    case 7: {
        static const uint8_t ops[] = {0x27, 0x2f, 0x37, 0x3f};
        uint8_t op = ops[pick(4)];
        b(e, op);
        e->mask = op <= 0x2f ? (F_ARITH & ~F_OF) : (F_AF | F_CF);
        break;
    }
    default:
        b(e, pick(2) ? 0xd4 : 0xd5);
        b(e, (uint8_t)(1 + pick(255)));
        e->mask = F_SF | F_ZF | F_PF;
        break;
    }
}

static void gen_stack(struct emitter *e)
{
    switch (pick(6)) {
    case 0:
        b(e, (uint8_t)(0x50 | pick(8)));
        b(e, (uint8_t)(0x58 | reg_any()));
        break;
    case 1:
        if (pick(2)) {
            b(e, 0x68);
            d(e, rnd());
        } else {
            b(e, 0x6a);
            b(e, (uint8_t)rnd());
        }
        b(e, (uint8_t)(0x58 | reg_any()));
        break;
    case 2:
        b(e, 0xff);
        modrm_mem(e, 6);
        b(e, 0x8f);
        modrm_mem(e, 0);
        break;
    case 3:
        b(e, 0x9c);
        b(e, 0x58 | 0);
        b(e, 0x25);
        d(e, 0xffffffffu & ~0x100u);
        b(e, 0x50);
        b(e, 0x9d);
        break;
    case 4:
        b(e, 0xc8);
        w(e, (uint16_t)(pick(8) * 4));
        b(e, 0);
        b(e, 0x89);
        b(e, (uint8_t)(0xc0 | (5 << 3) | 0));
        b(e, 0xc9);
        break;
    default:
        b(e, 0x60);
        b(e, 0x61);
        break;
    }
}

static void gen_string(struct emitter *e)
{
    b(e, 0xbe);
    d(e, SCRATCH + 0x400 + pick(64));
    b(e, 0xbf);
    d(e, SCRATCH + 0x600 + pick(64));
    b(e, 0xb9);
    d(e, pick(12));
    int backwards = pick(4) == 0;
    if (backwards) b(e, 0xfd);
    static const uint8_t ops[] = {0xa4, 0xa5, 0xa6, 0xa7, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf};
    uint8_t op = ops[pick(10)];
    if (pick(4) == 0) b(e, 0x66);
    uint8_t prefix = (uint8_t)pick(3);
    if (prefix == 1) b(e, 0xf3);
    if (prefix == 2) b(e, (op == 0xa6 || op == 0xa7 || op == 0xae || op == 0xaf) ? 0xf2 : 0xf3);
    b(e, op);
    if (backwards) b(e, 0xfc);
}

static void gen_imul(struct emitter *e)
{
    int opsize = pick(4) == 0;
    if (opsize) b(e, 0x66);
    switch (pick(3)) {
    case 0:
        b(e, 0x0f);
        b(e, 0xaf);
        modrm_any(e, reg_any());
        break;
    case 1:
        b(e, 0x6b);
        modrm_any(e, reg_any());
        b(e, (uint8_t)rnd());
        break;
    default:
        b(e, 0x69);
        modrm_any(e, reg_any());
        if (opsize) w(e, (uint16_t)interesting());
        else d(e, interesting());
        break;
    }
    e->mask = F_CF | F_OF;
}


struct sse_op {
    uint8_t prefix;
    uint16_t op;
    uint8_t flags;
};

enum { SO_IMM = 1, SO_ALIGN = 2, SO_GPR_DST = 4, SO_GPR_SRC = 8, SO_STORE = 16, SO_REG_ONLY = 32,
       SO_FLAGS = 64, SO_MEM64 = 128 };

static const struct sse_op sse_ops[] = {
    {0, 0x10, 0}, {0, 0x11, SO_STORE}, {0, 0x28, SO_ALIGN}, {0, 0x29, SO_ALIGN | SO_STORE},
    {0, 0x51, SO_ALIGN}, {0, 0x54, SO_ALIGN}, {0, 0x55, SO_ALIGN}, {0, 0x56, SO_ALIGN},
    {0, 0x57, SO_ALIGN}, {0, 0x58, SO_ALIGN}, {0, 0x59, SO_ALIGN}, {0, 0x5a, SO_MEM64},
    {0, 0x5b, SO_ALIGN}, {0, 0x5c, SO_ALIGN}, {0, 0x5d, SO_ALIGN}, {0, 0x5e, SO_ALIGN},
    {0, 0x5f, SO_ALIGN}, {0, 0x14, SO_ALIGN}, {0, 0x15, SO_ALIGN}, {0, 0xc2, SO_ALIGN | SO_IMM},
    {0, 0xc6, SO_ALIGN | SO_IMM}, {0, 0x12, SO_REG_ONLY}, {0, 0x16, SO_REG_ONLY},
    {0, 0x2e, SO_FLAGS}, {0, 0x2f, SO_FLAGS}, {0, 0x50, SO_GPR_DST | SO_REG_ONLY},
    {0x66, 0x10, 0}, {0x66, 0x28, SO_ALIGN}, {0x66, 0x51, SO_ALIGN}, {0x66, 0x54, SO_ALIGN},
    {0x66, 0x57, SO_ALIGN}, {0x66, 0x58, SO_ALIGN}, {0x66, 0x59, SO_ALIGN}, {0x66, 0x5a, SO_ALIGN},
    {0x66, 0x5b, SO_ALIGN}, {0x66, 0x5c, SO_ALIGN}, {0x66, 0x5d, SO_ALIGN}, {0x66, 0x5e, SO_ALIGN},
    {0x66, 0x5f, SO_ALIGN}, {0x66, 0x14, SO_ALIGN}, {0x66, 0x15, SO_ALIGN},
    {0x66, 0xc2, SO_ALIGN | SO_IMM}, {0x66, 0xc6, SO_ALIGN | SO_IMM}, {0x66, 0xe6, SO_ALIGN},
    {0x66, 0x2e, SO_FLAGS}, {0x66, 0x2f, SO_FLAGS}, {0x66, 0x50, SO_GPR_DST | SO_REG_ONLY},
    {0x66, 0x60, SO_ALIGN}, {0x66, 0x61, SO_ALIGN}, {0x66, 0x62, SO_ALIGN}, {0x66, 0x63, SO_ALIGN},
    {0x66, 0x64, SO_ALIGN}, {0x66, 0x65, SO_ALIGN}, {0x66, 0x66, SO_ALIGN}, {0x66, 0x67, SO_ALIGN},
    {0x66, 0x68, SO_ALIGN}, {0x66, 0x69, SO_ALIGN}, {0x66, 0x6a, SO_ALIGN}, {0x66, 0x6b, SO_ALIGN},
    {0x66, 0x6c, SO_ALIGN}, {0x66, 0x6d, SO_ALIGN}, {0x66, 0x6f, SO_ALIGN}, {0x66, 0x7f, SO_ALIGN | SO_STORE},
    {0x66, 0x70, SO_ALIGN | SO_IMM}, {0x66, 0x74, SO_ALIGN}, {0x66, 0x75, SO_ALIGN}, {0x66, 0x76, SO_ALIGN},
    {0x66, 0xd1, SO_ALIGN}, {0x66, 0xd2, SO_ALIGN}, {0x66, 0xd3, SO_ALIGN}, {0x66, 0xd4, SO_ALIGN},
    {0x66, 0xd5, SO_ALIGN}, {0x66, 0xd8, SO_ALIGN}, {0x66, 0xd9, SO_ALIGN}, {0x66, 0xda, SO_ALIGN},
    {0x66, 0xdb, SO_ALIGN}, {0x66, 0xdc, SO_ALIGN}, {0x66, 0xdd, SO_ALIGN}, {0x66, 0xde, SO_ALIGN},
    {0x66, 0xdf, SO_ALIGN}, {0x66, 0xe0, SO_ALIGN}, {0x66, 0xe1, SO_ALIGN}, {0x66, 0xe2, SO_ALIGN},
    {0x66, 0xe3, SO_ALIGN}, {0x66, 0xe4, SO_ALIGN}, {0x66, 0xe5, SO_ALIGN}, {0x66, 0xe8, SO_ALIGN},
    {0x66, 0xe9, SO_ALIGN}, {0x66, 0xea, SO_ALIGN}, {0x66, 0xeb, SO_ALIGN}, {0x66, 0xec, SO_ALIGN},
    {0x66, 0xed, SO_ALIGN}, {0x66, 0xee, SO_ALIGN}, {0x66, 0xef, SO_ALIGN}, {0x66, 0xf1, SO_ALIGN},
    {0x66, 0xf2, SO_ALIGN}, {0x66, 0xf3, SO_ALIGN}, {0x66, 0xf4, SO_ALIGN}, {0x66, 0xf5, SO_ALIGN},
    {0x66, 0xf6, SO_ALIGN}, {0x66, 0xf8, SO_ALIGN}, {0x66, 0xf9, SO_ALIGN}, {0x66, 0xfa, SO_ALIGN},
    {0x66, 0xfb, SO_ALIGN}, {0x66, 0xfc, SO_ALIGN}, {0x66, 0xfd, SO_ALIGN}, {0x66, 0xfe, SO_ALIGN},
    {0x66, 0xd6, SO_STORE | SO_MEM64}, {0x66, 0xd7, SO_GPR_DST | SO_REG_ONLY},
    {0x66, 0x7e, SO_GPR_DST}, {0x66, 0x6e, SO_GPR_SRC}, {0x66, 0xc4, SO_GPR_SRC | SO_IMM},
    {0x66, 0xc5, SO_GPR_DST | SO_REG_ONLY | SO_IMM}, {0x66, 0x7c, SO_ALIGN}, {0x66, 0x7d, SO_ALIGN},
    {0x66, 0xd0, SO_ALIGN},
    {0xf3, 0x10, 0}, {0xf3, 0x11, SO_STORE}, {0xf3, 0x51, 0}, {0xf3, 0x58, 0}, {0xf3, 0x59, 0},
    {0xf3, 0x5a, 0}, {0xf3, 0x5b, SO_ALIGN}, {0xf3, 0x5c, 0}, {0xf3, 0x5d, 0}, {0xf3, 0x5e, 0},
    {0xf3, 0x5f, 0}, {0xf3, 0x2a, SO_GPR_SRC}, {0xf3, 0x2c, SO_GPR_DST}, {0xf3, 0x2d, SO_GPR_DST},
    {0xf3, 0x6f, 0}, {0xf3, 0x7f, SO_STORE}, {0xf3, 0x70, SO_ALIGN | SO_IMM}, {0xf3, 0x7e, SO_MEM64},
    {0xf3, 0xe6, SO_MEM64}, {0xf3, 0x16, SO_ALIGN}, {0xf3, 0x12, SO_ALIGN}, {0xf3, 0xc2, SO_IMM},
    {0xf2, 0x10, 0}, {0xf2, 0x11, SO_STORE}, {0xf2, 0x51, 0}, {0xf2, 0x58, 0}, {0xf2, 0x59, 0},
    {0xf2, 0x5a, 0}, {0xf2, 0x5c, 0}, {0xf2, 0x5d, 0}, {0xf2, 0x5e, 0}, {0xf2, 0x5f, 0},
    {0xf2, 0x2a, SO_GPR_SRC}, {0xf2, 0x2c, SO_GPR_DST}, {0xf2, 0x2d, SO_GPR_DST},
    {0xf2, 0x70, SO_ALIGN | SO_IMM}, {0xf2, 0xe6, SO_ALIGN}, {0xf2, 0x12, SO_MEM64},
    {0xf2, 0x7c, SO_ALIGN}, {0xf2, 0x7d, SO_ALIGN}, {0xf2, 0xd0, SO_ALIGN}, {0xf2, 0xc2, SO_IMM},
    {0x66, 0x200, SO_ALIGN}, {0x66, 0x201, SO_ALIGN}, {0x66, 0x202, SO_ALIGN}, {0x66, 0x203, SO_ALIGN},
    {0x66, 0x204, SO_ALIGN}, {0x66, 0x205, SO_ALIGN}, {0x66, 0x206, SO_ALIGN}, {0x66, 0x207, SO_ALIGN},
    {0x66, 0x208, SO_ALIGN}, {0x66, 0x209, SO_ALIGN}, {0x66, 0x20a, SO_ALIGN}, {0x66, 0x20b, SO_ALIGN},
    {0x66, 0x21c, SO_ALIGN}, {0x66, 0x21d, SO_ALIGN}, {0x66, 0x21e, SO_ALIGN},
    {0x66, 0x30f, SO_ALIGN | SO_IMM},
};

static void sse_modrm(struct emitter *e, uint8_t reg, const struct sse_op *op)
{
    if ((op->flags & SO_REG_ONLY) || pick(2)) {
        uint8_t rm = (uint8_t)pick(8);
        if (op->flags & SO_GPR_SRC) rm = (uint8_t)pick(8);
        b(e, (uint8_t)(0xc0 | (reg << 3) | rm));
        return;
    }
    if (op->flags & SO_ALIGN) {
        if (pick(2)) {
            b(e, (uint8_t)(0x40 | (reg << 3) | 3));
            b(e, (uint8_t)(pick(4) * 16));
        } else {
            b(e, (uint8_t)(0x05 | (reg << 3)));
            d(e, SCRATCH + 0x800 + pick(32) * 16);
        }
        return;
    }
    modrm_mem(e, reg);
}

static void gen_sse(struct emitter *e)
{
    const struct sse_op *op = &sse_ops[pick(sizeof(sse_ops) / sizeof(sse_ops[0]))];
    e->uses_xmm = 1;
    uint8_t reg = (uint8_t)pick(8);
    if (op->flags & SO_GPR_DST) reg = reg_any();
    if (op->prefix) b(e, op->prefix);
    b(e, 0x0f);
    if (op->op >= 0x300) {
        b(e, 0x3a);
        b(e, (uint8_t)op->op);
    } else if (op->op >= 0x200) {
        b(e, 0x38);
        b(e, (uint8_t)op->op);
    } else {
        b(e, (uint8_t)op->op);
    }
    if ((op->flags & SO_GPR_DST) && op->op == 0x7e) {
        if (pick(2)) b(e, (uint8_t)(0xc0 | (pick(8) << 3) | reg_any()));
        else modrm_mem(e, (uint8_t)pick(8));
    } else if (op->op == 0xc5) {
        b(e, (uint8_t)(0xc0 | (reg << 3) | pick(8)));
    } else {
        sse_modrm(e, reg, op);
    }
    if (op->flags & SO_IMM) {
        uint8_t imm = (uint8_t)rnd();
        if (op->op == 0xc2) imm &= 7;
        b(e, imm);
    }
}

static void gen_sse_shift_imm(struct emitter *e)
{
    static const uint8_t groups[][4] = {{0x71, 2, 4, 6}, {0x72, 2, 4, 6}, {0x73, 2, 3, 6}};
    const uint8_t *g = groups[pick(3)];
    uint8_t reg = g[1 + pick(3)];
    if (g[0] == 0x73 && pick(2)) reg = 7;
    e->uses_xmm = 1;
    b(e, 0x66);
    b(e, 0x0f);
    b(e, g[0]);
    b(e, (uint8_t)(0xc0 | (reg << 3) | pick(8)));
    b(e, (uint8_t)(pick(3) == 0 ? rnd() : pick(40)));
}

static void fpu_load(struct emitter *e, unsigned slot)
{
    b(e, 0xdd);
    b(e, 0x05);
    d(e, FPU_IN + 8 * slot);
}

static void gen_x87(struct emitter *e)
{
    e->uses_fpu = 1;
    fpu_load(e, pick(4));
    fpu_load(e, pick(4));
    switch (pick(9)) {
    case 0: {
        static const uint8_t ops[] = {0xc0, 0xc8, 0xe0, 0xe8, 0xf0, 0xf8};
        b(e, pick(2) ? 0xd8 : 0xdc);
        b(e, (uint8_t)(ops[pick(6)] | 1));
        break;
    }
    case 1: {
        static const uint8_t ops[] = {0xc1, 0xc9, 0xe1, 0xe9, 0xf1, 0xf9};
        b(e, 0xde);
        b(e, ops[pick(6)]);
        break;
    }
    case 2: {
        static const uint8_t ops[] = {0xe0, 0xe1, 0xfa, 0xfc, 0xc9, 0xe4, 0xe5};
        b(e, 0xd9);
        b(e, ops[pick(7)]);
        break;
    }
    case 3:
        b(e, 0xd8);
        b(e, (uint8_t)(0x05 | (pick(8) << 3)));
        d(e, FPU_IN + 32 + 4 * pick(4));
        break;
    case 4:
        b(e, 0xdc);
        b(e, (uint8_t)(0x05 | (pick(8) << 3)));
        d(e, FPU_IN + 8 * pick(4));
        break;
    case 5:
        b(e, 0xdb);
        b(e, pick(2) ? 0xe9 : 0xf1);
        b(e, 0x9c);
        b(e, 0x59);
        break;
    case 6:
        b(e, 0xd8);
        b(e, (uint8_t)(0xd1 | (pick(2) << 3)));
        break;
    case 7:
        b(e, 0xdb);
        b(e, (uint8_t)(0x15 | (pick(2) << 3)));
        d(e, SCRATCH + 0x900 + 4 * pick(8));
        break;
    default:
        b(e, 0xdf);
        b(e, (uint8_t)(0x05 | (pick(2) ? 0x08 : 0x00)));
        d(e, SCRATCH + 0x900 + 2 * pick(8));
        b(e, 0xdd);
        b(e, 0x05);
        d(e, FPU_IN + 8 * pick(4));
        break;
    }
    b(e, 0xdf);
    b(e, 0xe0);
    b(e, 0x25);
    d(e, 0x4500);
    b(e, 0xdd);
    b(e, 0x1d);
    d(e, FPU_OUT);
    b(e, 0xdd);
    b(e, 0x1d);
    d(e, FPU_OUT + 8);
    b(e, 0xdb);
    b(e, 0xe3);
    if (e->mask == F_ARITH) e->mask = 0;
}

static const struct sse_op mmx_ops[] = {
    {0, 0x60, 0}, {0, 0x61, 0}, {0, 0x62, 0}, {0, 0x63, 0}, {0, 0x64, 0}, {0, 0x65, 0},
    {0, 0x66, 0}, {0, 0x67, 0}, {0, 0x68, 0}, {0, 0x69, 0}, {0, 0x6a, 0}, {0, 0x6b, 0},
    {0, 0x6f, 0}, {0, 0x7f, SO_STORE}, {0, 0x74, 0}, {0, 0x75, 0}, {0, 0x76, 0},
    {0, 0xd1, 0}, {0, 0xd2, 0}, {0, 0xd3, 0}, {0, 0xd4, 0}, {0, 0xd5, 0}, {0, 0xd8, 0},
    {0, 0xd9, 0}, {0, 0xda, 0}, {0, 0xdb, 0}, {0, 0xdc, 0}, {0, 0xdd, 0}, {0, 0xde, 0},
    {0, 0xdf, 0}, {0, 0xe0, 0}, {0, 0xe1, 0}, {0, 0xe2, 0}, {0, 0xe3, 0}, {0, 0xe4, 0},
    {0, 0xe5, 0}, {0, 0xe8, 0}, {0, 0xe9, 0}, {0, 0xea, 0}, {0, 0xeb, 0}, {0, 0xec, 0},
    {0, 0xed, 0}, {0, 0xee, 0}, {0, 0xef, 0}, {0, 0xf1, 0}, {0, 0xf2, 0}, {0, 0xf3, 0},
    {0, 0xf4, 0}, {0, 0xf5, 0}, {0, 0xf6, 0}, {0, 0xf8, 0}, {0, 0xf9, 0}, {0, 0xfa, 0},
    {0, 0xfb, 0}, {0, 0xfc, 0}, {0, 0xfd, 0}, {0, 0xfe, 0}, {0, 0x70, SO_IMM},
    {0, 0x6e, SO_GPR_SRC}, {0, 0x7e, SO_GPR_DST}, {0, 0xc4, SO_GPR_SRC | SO_IMM},
    {0, 0xc5, SO_GPR_DST | SO_REG_ONLY | SO_IMM}, {0, 0xd7, SO_GPR_DST | SO_REG_ONLY},
    {0, 0x200, 0}, {0, 0x201, 0}, {0, 0x202, 0}, {0, 0x203, 0}, {0, 0x204, 0}, {0, 0x205, 0},
    {0, 0x206, 0}, {0, 0x207, 0}, {0, 0x208, 0}, {0, 0x209, 0}, {0, 0x20a, 0}, {0, 0x20b, 0},
    {0, 0x21c, 0}, {0, 0x21d, 0}, {0, 0x21e, 0}, {0, 0x30f, SO_IMM},
};

static void gen_mmx(struct emitter *e)
{
    if (pick(6) == 0) {
        static const uint8_t groups[][4] = {{0x71, 2, 4, 6}, {0x72, 2, 4, 6}, {0x73, 2, 6, 2}};
        const uint8_t *g = groups[pick(3)];
        b(e, 0x0f);
        b(e, g[0]);
        b(e, (uint8_t)(0xc0 | (g[1 + pick(3)] << 3) | pick(8)));
        b(e, (uint8_t)(pick(3) == 0 ? rnd() : pick(70)));
        return;
    }
    const struct sse_op *op = &mmx_ops[pick(sizeof(mmx_ops) / sizeof(mmx_ops[0]))];
    uint8_t reg = (uint8_t)pick(8);
    if (op->flags & SO_GPR_DST) reg = reg_any();
    b(e, 0x0f);
    if (op->op >= 0x300) {
        b(e, 0x3a);
        b(e, (uint8_t)op->op);
    } else if (op->op >= 0x200) {
        b(e, 0x38);
        b(e, (uint8_t)op->op);
    } else {
        b(e, (uint8_t)op->op);
    }
    if (op->op == 0x7e) {
        if (pick(2)) b(e, (uint8_t)(0xc0 | (pick(8) << 3) | reg_any()));
        else modrm_mem(e, (uint8_t)pick(8));
    } else if (op->op == 0xc5 || op->op == 0xd7) {
        b(e, (uint8_t)(0xc0 | (reg << 3) | pick(8)));
    } else if (pick(2)) {
        b(e, (uint8_t)(0xc0 | (reg << 3) | pick(8)));
    } else {
        modrm_mem(e, reg);
    }
    if (op->flags & SO_IMM) b(e, (uint8_t)rnd());
}

static const uint8_t data_regs[] = {0, 1, 2, 5, 7};

static uint8_t reg_data(void)
{
    return data_regs[pick(5)];
}

static void abs_rm(struct emitter *e, unsigned reg, uint32_t address)
{
    b(e, (uint8_t)(0x05 | reg << 3));
    d(e, address);
}

static void aligned_mem(struct emitter *e, uint8_t reg)
{
    if (pick(2)) {
        b(e, (uint8_t)(0x40 | (reg << 3) | 3));
        b(e, (uint8_t)(pick(4) * 16));
    } else {
        abs_rm(e, reg, SCRATCH + 0x800 + pick(32) * 16);
    }
}

static uint32_t imm_size(struct emitter *e, int wide, int o16)
{
    uint32_t v = interesting();
    if (!wide) b(e, (uint8_t)v);
    else if (o16) w(e, (uint16_t)v);
    else d(e, v);
    return v;
}

static void rare_lock(struct emitter *e)
{
    int o16 = pick(4) == 0, wide = pick(2);
    switch (pick(6)) {
    case 0: {
        static const uint8_t ops[] = {0x80, 0x81, 0x82, 0x83};
        uint8_t op = ops[pick(4)];
        o16 = o16 && (op & 1);
        if (pick(2)) {
            b(e, 0xf0);
            if (o16) b(e, 0x66);
        } else {
            if (o16) b(e, 0x66);
            b(e, 0xf0);
        }
        b(e, op);
        modrm_mem(e, (uint8_t)pick(7));
        imm_size(e, op == 0x81, o16);
        break;
    }
    case 1:
        if (wide && o16) b(e, 0x66);
        b(e, 0xf0);
        b(e, wide ? 0xf7 : 0xf6);
        modrm_mem(e, (uint8_t)(2 + pick(2)));
        break;
    case 2:
        if (wide && o16) b(e, 0x66);
        b(e, 0xf0);
        b(e, wide ? 0xff : 0xfe);
        modrm_mem(e, (uint8_t)pick(2));
        break;
    case 3:
        if (pick(2)) b(e, 0xf0);
        if (wide && o16) b(e, 0x66);
        b(e, wide ? 0x87 : 0x86);
        modrm_mem(e, reg_data());
        break;
    case 4: {
        static const uint8_t ops[] = {0xab, 0xb3, 0xbb};
        b(e, 0xb8);
        d(e, pick(96));
        b(e, 0xf0);
        if (o16) b(e, 0x66);
        b(e, 0x0f);
        b(e, ops[pick(3)]);
        modrm_mem(e, 0);
        e->mask = F_CF;
        break;
    }
    default:
        b(e, 0xf0);
        if (o16) b(e, 0x66);
        b(e, 0x0f);
        b(e, 0xba);
        modrm_mem(e, (uint8_t)(5 + pick(3)));
        b(e, (uint8_t)rnd());
        e->mask = F_CF;
        break;
    }
}

static void rare_cmpxchg(struct emitter *e)
{
    uint32_t address = SCRATCH + 0x800 + (pick(4) ? pick(32) * 8 : pick(250));
    if (pick(2)) {
        if (pick(4)) {
            b(e, 0x8b);
            abs_rm(e, 0, address);
            b(e, 0x8b);
            abs_rm(e, 2, address + 4);
            if (pick(3) == 0) {
                b(e, 0x83);
                b(e, pick(2) ? 0xf0 : 0xf2);
                b(e, (uint8_t)(1u << pick(8)));
            }
        }
        if (pick(2)) b(e, 0xf0);
        b(e, 0x0f);
        b(e, 0xc7);
        abs_rm(e, 1, address);
        return;
    }
    int wide = pick(2), o16 = wide && pick(3) == 0;
    uint8_t reg = reg_data();
    if (pick(2)) {
        if (pick(4)) {
            if (o16) b(e, 0x66);
            b(e, wide ? 0x8b : 0x8a);
            abs_rm(e, 0, address);
        }
        if (pick(2)) b(e, 0xf0);
        if (o16) b(e, 0x66);
        b(e, 0x0f);
        b(e, wide ? 0xb1 : 0xb0);
        abs_rm(e, reg, address);
        e->mask = F_ZF;
    } else {
        uint8_t rm = reg_data();
        if (pick(4)) {
            if (o16) b(e, 0x66);
            b(e, wide ? 0x8b : 0x8a);
            b(e, (uint8_t)(0xc0 | rm));
        }
        if (o16) b(e, 0x66);
        b(e, 0x0f);
        b(e, wide ? 0xb1 : 0xb0);
        b(e, (uint8_t)(0xc0 | reg << 3 | rm));
        e->mask = F_ZF;
    }
}

static void rare_mov(struct emitter *e)
{
    int o16 = pick(4) == 0;
    switch (pick(5)) {
    case 0: {
        static const uint8_t ops[] = {0x88, 0x89, 0x8a, 0x8b};
        uint8_t op = ops[pick(4)];
        if (o16 && (op & 1)) b(e, 0x66);
        b(e, op);
        modrm_any(e, reg_any());
        break;
    }
    case 1: {
        int wide = pick(2);
        if (o16 && wide) b(e, 0x66);
        b(e, wide ? 0xc7 : 0xc6);
        modrm_any(e, 0);
        imm_size(e, wide, o16);
        break;
    }
    case 2:
        b(e, (uint8_t)(0xb0 | pick(8)));
        b(e, (uint8_t)interesting());
        break;
    case 3: {
        uint8_t r = (uint8_t)pick(8);
        uint32_t v = r == 4 ? STACK_TOP - pick(64) * 4 : interesting();
        if (o16) b(e, 0x66);
        b(e, (uint8_t)(0xb8 | r));
        if (o16) w(e, (uint16_t)v);
        else d(e, v);
        break;
    }
    default: {
        uint8_t op = (uint8_t)(0xa0 + pick(4));
        if (o16 && (op & 1)) b(e, 0x66);
        b(e, op);
        d(e, SCRATCH + 0x800 + pick(256));
        break;
    }
    }
}

static void rare_test_xchg(struct emitter *e)
{
    int o16 = pick(4) == 0, wide = pick(2);
    switch (pick(5)) {
    case 0:
        if (o16 && wide) b(e, 0x66);
        b(e, wide ? 0x85 : 0x84);
        modrm_any(e, reg_any());
        break;
    case 1:
        if (o16 && wide) b(e, 0x66);
        b(e, wide ? 0xa9 : 0xa8);
        imm_size(e, wide, o16);
        break;
    case 2:
        if (o16) b(e, 0x66);
        b(e, (uint8_t)(0x90 | reg_any()));
        break;
    case 3:
        b(e, 0x8d);
        b(e, 0x44);
        b(e, 0x24);
        b(e, (uint8_t)(-4 * (int)(1 + pick(16))));
        if (o16) b(e, 0x66);
        b(e, 0x94);
        break;
    default:
        b(e, pick(2) ? 0x9b : 0x90);
        break;
    }
}

static void rare_stack(struct emitter *e)
{
    switch (pick(8)) {
    case 0:
        b(e, 0x66);
        b(e, (uint8_t)(0x50 | pick(8)));
        b(e, 0x66);
        b(e, (uint8_t)(0x58 | reg_any()));
        break;
    case 1:
        b(e, 0x66);
        if (pick(2)) {
            b(e, 0x68);
            w(e, (uint16_t)rnd());
        } else {
            b(e, 0x6a);
            b(e, (uint8_t)rnd());
        }
        b(e, 0x66);
        if (pick(2)) {
            b(e, 0x8f);
            b(e, (uint8_t)(0xc0 | reg_any()));
        } else {
            b(e, (uint8_t)(0x58 | reg_any()));
        }
        break;
    case 2:
        b(e, 0x66);
        b(e, 0xff);
        modrm_mem(e, 6);
        b(e, 0x66);
        b(e, 0x8f);
        modrm_mem(e, 0);
        break;
    case 3:
        if (pick(2)) b(e, 0x66);
        b(e, 0xff);
        b(e, (uint8_t)(0xf0 | pick(8)));
        b(e, 0x8f);
        b(e, (uint8_t)(0xc0 | reg_any()));
        break;
    case 4:
        b(e, 0x66);
        b(e, 0x9c);
        b(e, 0x66);
        b(e, (uint8_t)(0x58 | reg_any()));
        b(e, 0x66);
        b(e, 0x68);
        w(e, (uint16_t)((rnd() & 0x0cd5) | 2));
        b(e, 0x66);
        b(e, 0x9d);
        break;
    case 5:
        switch (pick(5)) {
        case 0:
            b(e, 0x54);
            b(e, 0x5c);
            break;
        case 1:
            b(e, 0x66);
            b(e, 0x54);
            b(e, 0x66);
            b(e, 0x5c);
            break;
        case 2:
            for (unsigned n = 1 + pick(4); n; --n) {
                if (pick(4) == 0) b(e, 0x66);
                b(e, pick(2) ? 0x44 : 0x4c);
            }
            break;
        case 3:
            b(e, 0x0f);
            b(e, 0xcc);
            b(e, 0x0f);
            b(e, 0xcc);
            break;
        default:
            b(e, 0x8d);
            b(e, 0x44);
            b(e, 0x24);
            b(e, (uint8_t)(-4 * (int)(1 + pick(16))));
            b(e, 0x50);
            b(e, 0x5c);
            break;
        }
        break;
    case 6: {
        int o16 = pick(2);
        if (o16) b(e, 0x66);
        b(e, 0x60);
        b(e, (uint8_t)(0x40 | pick(2) << 3 | reg_data()));
        if (o16) b(e, 0x66);
        b(e, 0x61);
        break;
    }
    default:
        b(e, 0x8d);
        b(e, 0x6c);
        b(e, 0x24);
        b(e, (uint8_t)(-4 * (int)(1 + pick(8))));
        b(e, 0xc8);
        w(e, (uint16_t)(pick(16) * 4));
        b(e, (uint8_t)pick(9));
        if (pick(2)) {
            if (pick(4) == 0) b(e, 0x66);
            b(e, 0xc9);
        }
        break;
    }
}

static void rare_subroutine(struct emitter *e, uint8_t *target, int ret_imm)
{
    b(e, 0xeb);
    uint8_t *length = e->p;
    b(e, 0);
    uint8_t *start = e->p;
    uint32_t address = h2g(start);
    if (target) memcpy(target, &address, 4);
    b(e, (uint8_t)(0x40 | pick(2) << 3 | reg_data()));
    if (ret_imm) {
        b(e, 0xc2);
        w(e, 8);
    } else {
        b(e, 0xc3);
    }
    *length = (uint8_t)(e->p - start);
}

static void rare_branch(struct emitter *e)
{
    uint8_t r = reg_data();
    uint32_t slot = SCRATCH + 0x800 + pick(64) * 4;
    uint8_t *target;
    switch (pick(9)) {
    case 0: {
        int ret_imm = pick(2);
        if (ret_imm) {
            b(e, 0x6a);
            b(e, (uint8_t)rnd());
            b(e, 0x6a);
            b(e, (uint8_t)rnd());
        }
        b(e, 0xe8);
        d(e, 2);
        rare_subroutine(e, NULL, ret_imm);
        break;
    }
    case 1:
        b(e, (uint8_t)(0xb8 | r));
        target = e->p;
        d(e, 0);
        b(e, 0xff);
        b(e, (uint8_t)(0xd0 | r));
        rare_subroutine(e, target, 0);
        break;
    case 2:
        b(e, 0xc7);
        abs_rm(e, 0, slot);
        target = e->p;
        d(e, 0);
        b(e, 0xff);
        abs_rm(e, 2, slot);
        rare_subroutine(e, target, 0);
        break;
    case 3:
    case 4: {
        if (pick(2)) {
            b(e, (uint8_t)(0xb8 | r));
            target = e->p;
            d(e, 0);
            b(e, 0xff);
            b(e, (uint8_t)(0xe0 | r));
        } else {
            b(e, 0xc7);
            abs_rm(e, 0, slot);
            target = e->p;
            d(e, 0);
            b(e, 0xff);
            abs_rm(e, 4, slot);
        }
        b(e, 0xb4);
        b(e, (uint8_t)rnd());
        uint32_t address = h2g(e->p);
        memcpy(target, &address, 4);
        break;
    }
    case 5:
        if (pick(2)) {
            b(e, 0xe9);
            d(e, 2);
        } else {
            b(e, 0xeb);
            b(e, 2);
        }
        b(e, 0xb4);
        b(e, (uint8_t)rnd());
        break;
    case 6:
        b(e, 0x0f);
        b(e, (uint8_t)(0x80 | pick(16)));
        d(e, 2);
        b(e, 0xb4);
        b(e, (uint8_t)rnd());
        break;
    case 7: {
        uint8_t op = (uint8_t)(0xe0 + pick(3));
        b(e, 0xb9);
        d(e, 1 + pick(6));
        uint8_t *top = e->p;
        b(e, 0x4a);
        if (pick(2)) b(e, 0x40);
        b(e, op);
        b(e, (uint8_t)(top - (e->p + 1)));
        break;
    }
    default:
        if (pick(2)) {
            b(e, 0x31);
            b(e, 0xc9);
        }
        b(e, 0xe3);
        b(e, 2);
        b(e, 0xb4);
        b(e, (uint8_t)rnd());
        break;
    }
}

static void rare_shift(struct emitter *e)
{
    int o16 = pick(3) == 0;
    uint8_t wide = (uint8_t)pick(2);
    uint8_t kind = (uint8_t)pick(8);
    unsigned bits = !wide ? 8 : o16 ? 16 : 32;
    uint32_t count;
    switch (pick(3)) {
    case 0:
        if (o16) b(e, 0x66);
        b(e, wide ? 0xc1 : 0xc0);
        modrm_any(e, kind);
        count = pick(4) == 0 ? pick(2) : pick(40);
        b(e, (uint8_t)count);
        break;
    case 1:
        if (o16) b(e, 0x66);
        b(e, wide ? 0xd1 : 0xd0);
        modrm_any(e, kind);
        count = 1;
        break;
    default:
        count = pick(4) == 0 ? pick(2) : pick(40);
        b(e, 0xb1);
        b(e, (uint8_t)count);
        if (o16) b(e, 0x66);
        b(e, wide ? 0xd3 : 0xd2);
        modrm_any(e, kind);
        break;
    }
    count &= 31;
    if (count == 0) return;
    if (kind <= 3) {
        e->mask = F_ARITH & ~F_OF;
        if (count == 1) e->mask |= F_OF;
        return;
    }
    e->mask = F_CF | F_PF | F_ZF | F_SF;
    if (count == 1) e->mask |= F_OF;
    if (kind != 7 && count >= bits) e->mask &= ~F_CF;
}

static void rare_cmov_set(struct emitter *e)
{
    if (pick(2)) {
        if (pick(2)) b(e, 0x66);
        b(e, 0x0f);
        b(e, (uint8_t)(0x40 | pick(16)));
        modrm_any(e, reg_any());
    } else {
        b(e, 0x0f);
        b(e, (uint8_t)(0x90 | pick(16)));
        modrm_mem(e, 0);
    }
}

static void rare_div_mem(struct emitter *e)
{
    uint32_t address = SCRATCH + 0x800 + pick(64) * 4;
    int is_signed = (int)pick(2);
    int32_t v = (int32_t)interesting();
    unsigned reg = is_signed ? 7 : 6;
    switch (pick(3)) {
    case 0: {
        int8_t m = (int8_t)v;
        if (is_signed ? (m >= -1 && m <= 1) : !m) m = (int8_t)(m < 0 ? -2 : 2);
        b(e, 0x0f);
        b(e, 0xb6);
        b(e, 0xc0);
        if (is_signed) {
            b(e, 0x66);
            b(e, 0x98);
        }
        b(e, 0xc6);
        abs_rm(e, 0, address);
        b(e, (uint8_t)m);
        b(e, 0xf6);
        abs_rm(e, reg, address);
        break;
    }
    case 1: {
        int16_t m = (int16_t)v;
        if (is_signed ? (m >= -1 && m <= 1) : !m) m = (int16_t)(m < 0 ? -2 : 2);
        b(e, 0x66);
        if (is_signed) {
            b(e, 0x99);
        } else {
            b(e, 0x31);
            b(e, 0xd2);
        }
        b(e, 0x66);
        b(e, 0xc7);
        abs_rm(e, 0, address);
        w(e, (uint16_t)m);
        b(e, 0x66);
        b(e, 0xf7);
        abs_rm(e, reg, address);
        break;
    }
    default: {
        int32_t m = v;
        if (is_signed ? (m >= -1 && m <= 1) : !m) m = m < 0 ? -2 : 2;
        if (is_signed) {
            b(e, 0x99);
        } else {
            b(e, 0x31);
            b(e, 0xd2);
        }
        b(e, 0xc7);
        abs_rm(e, 0, address);
        d(e, (uint32_t)m);
        b(e, 0xf7);
        abs_rm(e, reg, address);
        break;
    }
    }
    e->mask = 0;
}

static void rare_misc(struct emitter *e)
{
    switch (pick(9)) {
    case 0:
        if (pick(4) == 0) b(e, 0x66);
        b(e, 0xf3);
        b(e, 0x0f);
        b(e, 0xb8);
        modrm_any(e, reg_any());
        break;
    case 1:
        b(e, 0xd7);
        break;
    case 2:
        b(e, 0x0f);
        b(e, 0x0d);
        modrm_mem(e, (uint8_t)pick(3));
        break;
    case 3:
        b(e, 0x82);
        modrm_any(e, (uint8_t)pick(8));
        b(e, (uint8_t)interesting());
        break;
    case 4: {
        static const uint8_t ops[] = {0xa4, 0xa5, 0xaa, 0xab, 0xac, 0xad};
        uint8_t op = ops[pick(6)];
        b(e, 0xbe);
        d(e, SCRATCH + 0x400 + pick(64));
        b(e, 0xbf);
        d(e, SCRATCH + 0x600 + pick(64));
        b(e, 0xb9);
        d(e, pick(12));
        int backwards = pick(4) == 0;
        if (backwards) b(e, 0xfd);
        if ((op & 1) && pick(3) == 0) b(e, 0x66);
        b(e, 0xf2);
        b(e, op);
        if (backwards) b(e, 0xfc);
        break;
    }
    case 5: {
        int o16 = pick(4) == 0;
        uint8_t op = pick(2) ? 0xbc : 0xbd, dst = reg_data();
        if (pick(2)) {
            uint8_t src = reg_data();
            if (pick(4)) {
                b(e, 0x31);
                b(e, (uint8_t)(0xc0 | src << 3 | src));
            }
            if (o16) b(e, 0x66);
            b(e, 0x0f);
            b(e, op);
            b(e, (uint8_t)(0xc0 | dst << 3 | src));
        } else {
            uint32_t address = SCRATCH + 0x800 + pick(64) * 4;
            if (pick(4)) {
                b(e, 0xc7);
                abs_rm(e, 0, address);
                d(e, pick(2) ? 0 : 1u << pick(32));
            }
            if (o16) b(e, 0x66);
            b(e, 0x0f);
            b(e, op);
            abs_rm(e, dst, address);
        }
        e->mask = F_ZF;
        break;
    }
    case 6: {
        static const uint8_t ops[] = {0x1a, 0x1b, 0x1f};
        uint8_t op = ops[pick(3)];
        b(e, 0x0f);
        b(e, op);
        if (op == 0x1f) modrm_mem(e, (uint8_t)pick(8));
        else modrm_any(e, (uint8_t)pick(8));
        break;
    }
    case 7:
        b(e, 0x0f);
        b(e, 0x18);
        b(e, (uint8_t)(0xc8 | pick(8)));
        break;
    default:
        b(e, pick(2) ? 0x90 : 0x9b);
        break;
    }
}

static void x87_tail(struct emitter *e, uint32_t swmask)
{
    b(e, 0xdf);
    b(e, 0xe0);
    b(e, 0x25);
    d(e, swmask);
    b(e, 0xdd);
    b(e, 0x1d);
    d(e, FPU_OUT);
    b(e, 0xdd);
    b(e, 0x1d);
    d(e, FPU_OUT + 8);
    b(e, 0xdb);
    b(e, 0xe3);
    e->mask = 0;
}

static void x87_env_clean(struct emitter *e, uint32_t a)
{
    b(e, 0x66);
    b(e, 0xc7);
    abs_rm(e, 0, a + 2);
    w(e, 0);
    b(e, 0x66);
    b(e, 0x81);
    abs_rm(e, 4, a + 4);
    w(e, 0x7d00);
    b(e, 0x66);
    b(e, 0xc7);
    abs_rm(e, 0, a + 6);
    w(e, 0);
    for (uint32_t k = 8; k < 28; k += 4) {
        b(e, 0xc7);
        abs_rm(e, 0, a + k);
        d(e, 0);
    }
}

static void rare_x87(struct emitter *e)
{
    const uint32_t s = SCRATCH + 0xa00 + pick(8) * 16;
    uint32_t swmask = 0x4500;
    unsigned kind = pick(14);
    e->uses_fpu = 1;
    for (unsigned n = kind == 13 ? 8 : 2; n; --n) fpu_load(e, pick(4));
    switch (kind) {
    case 0:
        b(e, 0xd9);
        abs_rm(e, 3, s);
        b(e, 0xd9);
        abs_rm(e, 0, s);
        b(e, 0xd9);
        abs_rm(e, 2, s + 4);
        b(e, 0xdd);
        abs_rm(e, 2, s + 8);
        break;
    case 1:
        b(e, 0xdb);
        abs_rm(e, 7, s);
        b(e, 0xdb);
        abs_rm(e, 5, s);
        break;
    case 2:
        b(e, 0xdb);
        abs_rm(e, 0, FPU_IN + 32 + 4 * pick(4));
        b(e, 0xdf);
        abs_rm(e, 7, s);
        b(e, 0xdf);
        abs_rm(e, 5, s);
        break;
    case 3: {
        static const uint8_t ops[][2] = {{0xdf, 2}, {0xdf, 3}, {0xdf, 1}, {0xdb, 1}, {0xdd, 1}, {0xdf, 7}};
        unsigned j = pick(6);
        b(e, ops[j][0]);
        abs_rm(e, ops[j][1], s);
        if (pick(2)) {
            j = pick(6);
            b(e, ops[j][0]);
            abs_rm(e, ops[j][1], s + 8);
        }
        break;
    }
    case 4:
        b(e, 0xdb);
        abs_rm(e, 0, FPU_IN + 32 + 4 * pick(4));
        b(e, 0xdf);
        abs_rm(e, 6, s);
        b(e, 0xdf);
        abs_rm(e, 4, s);
        break;
    case 5:
        b(e, 0xda);
        abs_rm(e, pick(8), FPU_IN + 32 + 4 * pick(4));
        break;
    case 6:
        b(e, 0xde);
        abs_rm(e, pick(8), FPU_IN + 32 + 4 * pick(4));
        break;
    case 7: {
        static const uint8_t ops[][2] = {{0xd9, 0xc0}, {0xdd, 0xd0}, {0xdd, 0xd8}, {0xdd, 0xc0},
                                         {0xdd, 0xe0}, {0xdd, 0xe8}, {0xda, 0xe9}, {0xde, 0xd9}, {0xd9, 0xd0}};
        unsigned j = pick(9);
        b(e, ops[j][0]);
        b(e, (uint8_t)(ops[j][1] | (j == 3 ? pick(8) : j < 6 ? pick(2) : 0)));
        break;
    }
    case 8:
        if (pick(2)) {
            static const uint8_t ops[][2] = {{0xdf, 0xe8}, {0xdf, 0xf0}, {0xdb, 0xe8}, {0xdb, 0xf0}};
            unsigned j = pick(4);
            b(e, ops[j][0]);
            b(e, (uint8_t)(ops[j][1] | 1));
            b(e, 0x9c);
            b(e, 0x5e);
            b(e, 0x81);
            b(e, 0xe6);
            d(e, 0x8d5);
        } else {
            b(e, pick(2) ? 0xda : 0xdb);
            b(e, (uint8_t)(0xc0 | pick(4) << 3 | 1));
        }
        break;
    case 9: {
        static const uint8_t ops[] = {0xf4, 0xf5, 0xf8, 0xfd};
        b(e, 0xd9);
        b(e, ops[pick(4)]);
        break;
    }
    case 10:
        if (pick(2)) {
            b(e, 0xd9);
            b(e, (uint8_t)(0xe8 + pick(7)));
        } else {
            int down = pick(2);
            b(e, 0xd9);
            b(e, down ? 0xf6 : 0xf7);
            b(e, 0xd9);
            b(e, down ? 0xf7 : 0xf6);
        }
        break;
    case 11: {
        static const uint8_t ops[][2] = {{0xde, 0xc9}, {0xde, 0xf9}, {0xde, 0xc1}, {0xd9, 0xfa}, {0xd9, 0xfc}};
        uint16_t cw = (uint16_t)(0x037f | pick(4) << 10);
        unsigned pc = pick(3);
        cw = (uint16_t)((cw & ~0x300u) | (pc == 0 ? 0 : pc == 1 ? 0x200 : 0x300));
        unsigned j = pick(5);
        b(e, 0xd9);
        abs_rm(e, 7, s);
        b(e, 0x66);
        b(e, 0xc7);
        abs_rm(e, 0, s + 2);
        w(e, cw);
        b(e, 0xd9);
        abs_rm(e, 5, s + 2);
        b(e, ops[j][0]);
        b(e, ops[j][1]);
        b(e, 0xd9);
        abs_rm(e, 7, s + 4);
        break;
    }
    case 12:
        b(e, 0xd9);
        b(e, 0xe8);
        b(e, 0xd9);
        b(e, 0xee);
        b(e, 0xde);
        b(e, 0xf9);
        switch (pick(3)) {
        case 0:
            b(e, 0xdb);
            b(e, 0xe2);
            break;
        case 1:
            b(e, 0xdb);
            b(e, (uint8_t)(0xe0 + pick(2)));
            break;
        default:
            break;
        }
        b(e, 0xdd);
        abs_rm(e, 7, s);
        b(e, 0x66);
        b(e, 0x81);
        abs_rm(e, 4, s);
        w(e, 0x4545);
        swmask = 0x4545;
        break;
    default: {
        const uint32_t a = SCRATCH + 0xa00;
        if (pick(2)) {
            b(e, 0xd9);
            abs_rm(e, 6, a);
            x87_env_clean(e, a);
            b(e, 0x66);
            b(e, 0xc7);
            abs_rm(e, 0, a + 8);
            w(e, 0xffff);
            b(e, 0x66);
            b(e, 0xc7);
            abs_rm(e, 0, a);
            w(e, (uint16_t)(0x037f | pick(4) << 10));
            b(e, 0xd9);
            abs_rm(e, 4, a);
            fpu_load(e, pick(4));
            fpu_load(e, pick(4));
            b(e, 0xde);
            b(e, pick(2) ? 0xc9 : 0xf9);
        } else {
            b(e, 0xdd);
            abs_rm(e, 6, a);
            x87_env_clean(e, a);
            b(e, 0xdd);
            abs_rm(e, 4, a);
        }
        break;
    }
    }
    x87_tail(e, swmask);
}

static void rare_sse(struct emitter *e)
{
    uint8_t x = (uint8_t)pick(8);
    e->uses_xmm = 1;
    switch (pick(7)) {
    case 0:
        b(e, 0x0f);
        b(e, (uint8_t)(0x12 + pick(2) + (pick(2) ? 4 : 0)));
        modrm_mem(e, x);
        break;
    case 1:
        switch (pick(4)) {
        case 0:
            b(e, 0x0f);
            b(e, 0x2b);
            aligned_mem(e, x);
            break;
        case 1:
            b(e, 0x66);
            b(e, 0x0f);
            b(e, 0xe7);
            aligned_mem(e, x);
            break;
        case 2:
            b(e, 0x0f);
            b(e, 0xc3);
            modrm_mem(e, reg_any());
            break;
        default:
            b(e, 0xf2);
            b(e, 0x0f);
            b(e, 0xf0);
            modrm_mem(e, x);
            break;
        }
        break;
    case 2: {
        int scalar = pick(2);
        if (scalar) b(e, 0xf3);
        b(e, 0x0f);
        b(e, pick(2) ? 0x52 : 0x53);
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | pick(8)));
        else if (scalar) modrm_mem(e, x);
        else aligned_mem(e, x);
        break;
    }
    case 3: {
        static const uint8_t ops[][3] = {{0x00, 0x58, 0}, {0x00, 0x59, 0}, {0xf2, 0x5e, 0}, {0x66, 0x5b, 0},
                                         {0x00, 0x51, 0}, {0xf3, 0x2d, 1}, {0xf2, 0x2d, 1}};
        uint32_t s = SCRATCH + 0xb00 + pick(16) * 4;
        uint32_t mx = 0x1f80 | pick(4) << 13 | (pick(2) ? 0x8000u : 0) | pick(64);
        unsigned j = pick(7);
        b(e, 0xc7);
        abs_rm(e, 0, s);
        d(e, mx);
        b(e, 0x0f);
        b(e, 0xae);
        abs_rm(e, 2, s);
        if (ops[j][0]) b(e, ops[j][0]);
        b(e, 0x0f);
        b(e, ops[j][1]);
        b(e, (uint8_t)(0xc0 | (ops[j][2] ? reg_data() : x) << 3 | pick(8)));
        b(e, 0x0f);
        b(e, 0xae);
        abs_rm(e, 3, s + 0x40);
        b(e, 0x81);
        abs_rm(e, 4, s + 0x40);
        d(e, ~0x3fu);
        b(e, 0xc7);
        abs_rm(e, 0, s);
        d(e, 0x1f80);
        b(e, 0x0f);
        b(e, 0xae);
        abs_rm(e, 2, s);
        break;
    }
    case 4:
        switch (pick(4)) {
        case 0:
            b(e, 0x0f);
            b(e, 0xae);
            b(e, (uint8_t)(0xe8 + pick(24)));
            break;
        case 1:
            b(e, 0x0f);
            b(e, 0x18);
            modrm_mem(e, (uint8_t)pick(4));
            break;
        case 2:
            b(e, 0x0f);
            b(e, 0x0d);
            modrm_mem(e, 1);
            break;
        default:
            b(e, 0x0f);
            b(e, 0xae);
            modrm_mem(e, 7);
            break;
        }
        break;
    case 5:
        b(e, 0xbf);
        d(e, SCRATCH + 0x900 + pick(64));
        b(e, 0x66);
        b(e, 0x0f);
        b(e, 0xf7);
        b(e, (uint8_t)(0xc0 | x << 3 | pick(8)));
        break;
    default: {
        const uint32_t fx = SCRATCH + 0xee0;
        b(e, 0x0f);
        b(e, 0xae);
        abs_rm(e, 0, fx);
        if (pick(2)) {
            b(e, 0x66);
            b(e, 0xc7);
            abs_rm(e, 0, fx);
            w(e, (uint16_t)(0x037f | pick(4) << 10));
            b(e, 0xc7);
            abs_rm(e, 0, fx + 24);
            d(e, 0x1f80 | pick(4) << 13 | (pick(2) ? 0x8000u : 0));
            for (unsigned k = 0; k < 2; ++k) {
                b(e, 0xc7);
                abs_rm(e, 0, fx + 160 + 4 * pick(32));
                d(e, rnd());
            }
            b(e, 0x0f);
            b(e, 0xae);
            abs_rm(e, 1, fx);
            b(e, 0xd9);
            abs_rm(e, 7, SCRATCH + 0xb80);
            b(e, 0x0f);
            b(e, 0xae);
            abs_rm(e, 3, SCRATCH + 0xb84);
            b(e, 0x81);
            abs_rm(e, 4, SCRATCH + 0xb84);
            d(e, ~0x3fu);
            b(e, 0xdb);
            b(e, 0xe3);
            b(e, 0xc7);
            abs_rm(e, 0, SCRATCH + 0xb88);
            d(e, 0x1f80);
            b(e, 0x0f);
            b(e, 0xae);
            abs_rm(e, 2, SCRATCH + 0xb88);
        } else {
            b(e, 0x8b);
            abs_rm(e, 6, fx);
            b(e, 0x81);
            b(e, 0xe6);
            d(e, 0x7d00ffff);
            b(e, 0x0f);
            b(e, 0xb6);
            abs_rm(e, 5, fx + 4);
            b(e, 0x8b);
            abs_rm(e, 2, fx + 24);
            b(e, 0x83);
            b(e, 0xe2);
            b(e, 0xc0);
        }
        b(e, 0xbf);
        d(e, fx);
        b(e, 0xb9);
        d(e, 72);
        b(e, 0x31);
        b(e, 0xc0);
        b(e, 0xf3);
        b(e, 0xab);
        break;
    }
    }
}

static void rare_mmx(struct emitter *e)
{
    uint8_t m = (uint8_t)pick(8), n = (uint8_t)pick(8), x = (uint8_t)pick(8);
    b(e, 0x0f);
    b(e, 0x6e);
    b(e, (uint8_t)(0xc0 | m << 3 | reg_data()));
    b(e, 0x0f);
    b(e, 0x6f);
    b(e, (uint8_t)(0x40 | n << 3 | 3));
    b(e, (uint8_t)(pick(16) * 8));
    switch (pick(7)) {
    case 0:
        if (pick(2)) b(e, 0x66);
        b(e, 0x0f);
        b(e, 0x2a);
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | n));
        else modrm_mem(e, x);
        break;
    case 1: {
        int pd = pick(2);
        if (pd) b(e, 0x66);
        b(e, 0x0f);
        b(e, pick(2) ? 0x2c : 0x2d);
        if (pick(2)) b(e, (uint8_t)(0xc0 | m << 3 | x));
        else if (pd) aligned_mem(e, m);
        else modrm_mem(e, m);
        break;
    }
    case 2:
        b(e, 0xf3);
        b(e, 0x0f);
        b(e, 0xd6);
        b(e, (uint8_t)(0xc0 | x << 3 | n));
        break;
    case 3:
        b(e, 0xf2);
        b(e, 0x0f);
        b(e, 0xd6);
        b(e, (uint8_t)(0xc0 | m << 3 | x));
        break;
    case 4:
        b(e, 0xbf);
        d(e, SCRATCH + 0x900 + pick(64));
        b(e, 0x0f);
        b(e, 0xf7);
        b(e, (uint8_t)(0xc0 | m << 3 | n));
        break;
    case 5:
        b(e, 0x0f);
        b(e, 0xe7);
        modrm_mem(e, n);
        break;
    default:
        b(e, 0x0f);
        b(e, 0x77);
        break;
    }
    b(e, 0x0f);
    b(e, 0x7f);
    abs_rm(e, m, SCRATCH + 0xc00);
    b(e, 0x0f);
    b(e, 0x7f);
    abs_rm(e, n, SCRATCH + 0xc08);
    b(e, 0x0f);
    b(e, 0x77);
}

static void gen_rare(struct emitter *e)
{
    static void (*const gens[])(struct emitter *) = {rare_lock, rare_cmpxchg, rare_mov, rare_test_xchg, rare_stack,
                                                    rare_branch, rare_shift, rare_cmov_set, rare_div_mem, rare_misc,
                                                    rare_x87, rare_x87, rare_sse, rare_mmx};
    gens[pick(sizeof(gens) / sizeof(gens[0]))](e);
}

static const uint32_t sse4_f32[] = {
    0x00000000, 0x80000000, 0x3f000000, 0xbf000000, 0x3fc00000, 0xbfc00000, 0x40200000, 0xc0200000,
    0x3effffff, 0xbeffffff, 0x3f000001, 0x3f7fffff, 0xbf7fffff, 0x3f800000, 0xbf800000, 0x4b000000,
    0x4affffff, 0xcaffffff, 0x4b7fffff, 0x7f800000, 0xff800000, 0x7fc00000, 0xffc00000, 0x7fc12345,
    0x7f800001, 0xff812345, 0x7fbfffff, 0x00000001, 0x80000001, 0x007fffff, 0x807fffff, 0x00800000,
    0x80800000, 0x7f7fffff, 0xff7fffff, 0x60ad78ec, 0x1e3ce508, 0x9e3ce508, 0x20000000, 0x1f800000,
};

static const uint64_t sse4_f64[] = {
    0x0000000000000000ull, 0x8000000000000000ull, 0x3fe0000000000000ull, 0xbfe0000000000000ull,
    0x3ff8000000000000ull, 0xbff8000000000000ull, 0x4004000000000000ull, 0xc004000000000000ull,
    0x3fdfffffffffffffull, 0xbfdfffffffffffffull, 0x3fe0000000000001ull, 0x3fefffffffffffffull,
    0x3ff0000000000000ull, 0xbff0000000000000ull, 0x4330000000000000ull, 0x432fffffffffffffull,
    0xc32fffffffffffffull, 0x433fffffffffffffull, 0x7ff0000000000000ull, 0xfff0000000000000ull,
    0x7ff8000000000000ull, 0xfff8000000000000ull, 0x7ff8000012345678ull, 0x7ff0000000000001ull,
    0xfff0000012345678ull, 0x7ff7ffffffffffffull, 0x0000000000000001ull, 0x8000000000000001ull,
    0x000fffffffffffffull, 0x0010000000000000ull, 0x7fefffffffffffffull, 0xffefffffffffffffull,
    0x5fe0000000000000ull, 0x1ff0000000000000ull, 0x9ff0000000000000ull, 0x2000000000000000ull,
};

static uint32_t sse4_float(void)
{
    float f;
    uint32_t u;
    switch (pick(5)) {
    case 0:
    case 1:
        return sse4_f32[pick(sizeof(sse4_f32) / sizeof(sse4_f32[0]))];
    case 2:
        f = (float)((int32_t)(rnd() % 200001) - 100000) / (float)(1u << pick(12));
        break;
    case 3:
        f = (float)((int32_t)(rnd() % 4001) - 2000) * 0.5f + (float)pick(4) * 0.25f;
        break;
    default:
        return rnd();
    }
    memcpy(&u, &f, 4);
    return u;
}

static uint64_t sse4_double(void)
{
    double f;
    uint64_t u;
    switch (pick(6)) {
    case 0:
    case 1:
        return sse4_f64[pick(sizeof(sse4_f64) / sizeof(sse4_f64[0]))];
    case 2:
        f = (double)((int32_t)(rnd() % 2000001) - 1000000) / (double)(1u << pick(20));
        break;
    case 3:
        f = (double)((int32_t)(rnd() % 4001) - 2000) * 0.5 + (double)pick(4) * 0.25;
        break;
    case 4:
        f = (double)(((uint64_t)rnd() << 19) | pick(1u << 19)) + (double)pick(4) * 0.25;
        if (pick(2)) f = -f;
        break;
    default:
        return (uint64_t)rnd() << 32 | rnd();
    }
    memcpy(&u, &f, 8);
    return u;
}

static void put_dword(struct emitter *e, uint32_t address, uint32_t v)
{
    b(e, 0xc7);
    abs_rm(e, 0, address);
    d(e, v);
}

/* four dwords at address: kind 0 random bits, 1 singles, 2 doubles */
static void sse4_values(struct emitter *e, uint32_t address, unsigned kind)
{
    for (unsigned k = 0; k < 4; k += kind == 2 ? 2 : 1) {
        if (kind == 2) {
            uint64_t v = sse4_double();
            put_dword(e, address + 4 * k, (uint32_t)v);
            put_dword(e, address + 4 * k + 4, (uint32_t)(v >> 32));
        } else {
            put_dword(e, address + 4 * k, kind ? sse4_float() : rnd());
        }
    }
}

static void sse4_xmm(struct emitter *e, unsigned x, unsigned kind)
{
    uint32_t address = SCRATCH + 0xd00 + 16 * x;
    sse4_values(e, address, kind);
    b(e, 0x0f);
    b(e, 0x10);
    abs_rm(e, x, address);
}

static int sse4_mxcsr(struct emitter *e)
{
    if (pick(2)) return 0;
    put_dword(e, SCRATCH + 0xe00, 0x1f80 | pick(4) << 13 | (pick(2) ? 0x8000u : 0) | (pick(3) ? 0 : 0x40u));
    b(e, 0x0f);
    b(e, 0xae);
    abs_rm(e, 2, SCRATCH + 0xe00);
    return 1;
}

static void sse4_mxcsr_reset(struct emitter *e, int set)
{
    if (!set) return;
    put_dword(e, SCRATCH + 0xe00, 0x1f80);
    b(e, 0x0f);
    b(e, 0xae);
    abs_rm(e, 2, SCRATCH + 0xe00);
}

static void sse4_op(struct emitter *e, unsigned map, uint8_t op)
{
    b(e, 0x66);
    b(e, 0x0f);
    b(e, map == 2 ? 0x38 : 0x3a);
    b(e, op);
}

static void gen_sse4(struct emitter *e)
{
    static const uint8_t vec38[] = {0x10, 0x14, 0x15, 0x17, 0x28, 0x29, 0x2b, 0x37, 0x38, 0x39, 0x3a, 0x3b,
                                    0x3c, 0x3d, 0x3e, 0x3f, 0x40, 0x41};
    static const uint8_t mov38[] = {0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35};
    unsigned x = pick(8);
    int mx;
    e->uses_xmm = 1;
    switch (pick(13)) {
    case 0:
    case 1: {
        uint8_t op = vec38[pick(sizeof(vec38))];
        if (op == 0x17) e->mask = F_ZF | F_CF;
        if (op == 0x17 && pick(2)) {
            unsigned s = pick(8), how = pick(5), mem = pick(2);
            uint32_t a[4], v[4], va = SCRATCH + 0xd00 + 16 * x, vb = mem ? SCRATCH + 0xd80 + 16 * pick(4) : SCRATCH + 0xd00 + 16 * s;
            for (unsigned k = 0; k < 4; ++k) {
                a[k] = pick(3) ? rnd() : 0;
                v[k] = how == 0 ? a[k] : how == 1 ? ~a[k] : how == 2 ? a[k] & rnd() : how == 3 ? ~a[k] & rnd() : 0;
                put_dword(e, va + 4 * k, a[k]);
            }
            b(e, 0x0f);
            b(e, 0x10);
            abs_rm(e, x, va);
            if (mem || s != x) {
                for (unsigned k = 0; k < 4; ++k) put_dword(e, vb + 4 * k, v[k]);
            }
            if (!mem && s != x) {
                b(e, 0x0f);
                b(e, 0x10);
                abs_rm(e, s, vb);
            }
            sse4_op(e, 2, op);
            if (mem) abs_rm(e, x, vb);
            else b(e, (uint8_t)(0xc0 | x << 3 | s));
            break;
        }
        if (op == 0x2b || op == 0x41) {
            static const uint32_t small[] = {0, 1, 5, 0xffff, 0x10000, 0xffffffff, 0x7fffffff, 0x80000000, 0xffff8000, 0x8000};
            uint32_t address = SCRATCH + 0xd00 + 16 * x;
            for (unsigned k = 0; k < 4; ++k)
                put_dword(e, address + 4 * k, pick(2) ? small[pick(10)] : op == 0x41 ? small[pick(10)] | small[pick(10)] << 16 : rnd());
            b(e, 0x0f);
            b(e, 0x10);
            abs_rm(e, x, address);
        }
        sse4_op(e, 2, op);
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | pick(8)));
        else aligned_mem(e, (uint8_t)x);
        break;
    }
    case 2:
        sse4_op(e, 2, mov38[pick(sizeof(mov38))]);
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | pick(8)));
        else modrm_mem(e, (uint8_t)x);
        break;
    case 3:
        if (pick(4) == 0) {
            sse4_op(e, 2, 0x2a);
            aligned_mem(e, (uint8_t)x);
            break;
        }
        sse4_op(e, 3, (uint8_t)(0x0c + pick(3)));
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | pick(8)));
        else aligned_mem(e, (uint8_t)x);
        b(e, (uint8_t)rnd());
        break;
    case 4: {
        int dbl = pick(2);
        mx = sse4_mxcsr(e);
        sse4_xmm(e, x, dbl ? 2 : 1);
        if (pick(2)) {
            unsigned s = pick(8);
            if (s != x) sse4_xmm(e, s, dbl ? 2 : 1);
            sse4_op(e, 3, (uint8_t)(0x08 + dbl));
            b(e, (uint8_t)(0xc0 | x << 3 | s));
        } else {
            uint32_t address = SCRATCH + 0xd80 + 16 * pick(4);
            sse4_values(e, address, dbl ? 2 : 1);
            sse4_op(e, 3, (uint8_t)(0x08 + dbl));
            abs_rm(e, x, address);
        }
        b(e, (uint8_t)rnd());
        sse4_mxcsr_reset(e, mx);
        break;
    }
    case 5: {
        int dbl = pick(2);
        mx = sse4_mxcsr(e);
        if (pick(2)) {
            unsigned s = pick(8);
            sse4_xmm(e, s, dbl ? 2 : 1);
            sse4_op(e, 3, (uint8_t)(0x0a + dbl));
            b(e, (uint8_t)(0xc0 | x << 3 | s));
        } else {
            uint32_t address = SCRATCH + 0xd80 + pick(48);
            if (dbl) {
                uint64_t v = sse4_double();
                put_dword(e, address, (uint32_t)v);
                put_dword(e, address + 4, (uint32_t)(v >> 32));
            } else {
                put_dword(e, address, sse4_float());
            }
            sse4_op(e, 3, (uint8_t)(0x0a + dbl));
            abs_rm(e, x, address);
        }
        b(e, (uint8_t)rnd());
        sse4_mxcsr_reset(e, mx);
        break;
    }
    case 6: {
        uint8_t op = (uint8_t)(0x14 + pick(4));
        sse4_op(e, 3, op);
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | reg_any()));
        else modrm_mem(e, (uint8_t)x);
        b(e, (uint8_t)rnd());
        break;
    }
    case 7: {
        uint8_t op = (uint8_t)(0x20 + pick(3));
        sse4_op(e, 3, op);
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | pick(8)));
        else modrm_mem(e, (uint8_t)x);
        b(e, (uint8_t)rnd());
        break;
    }
    case 8:
    case 9: {
        int dbl = pick(2);
        mx = sse4_mxcsr(e);
        sse4_xmm(e, x, dbl ? 2 : 1);
        if (pick(2)) {
            unsigned s = pick(8);
            if (s != x) sse4_xmm(e, s, dbl ? 2 : 1);
            sse4_op(e, 3, (uint8_t)(0x40 + dbl));
            b(e, (uint8_t)(0xc0 | x << 3 | s));
        } else {
            uint32_t address = SCRATCH + 0xd80 + 16 * pick(4);
            sse4_values(e, address, dbl ? 2 : 1);
            sse4_op(e, 3, (uint8_t)(0x40 + dbl));
            abs_rm(e, x, address);
        }
        b(e, (uint8_t)rnd());
        sse4_mxcsr_reset(e, mx);
        break;
    }
    case 12: {
        static const uint16_t alphabet[] = {0x41, 0x42, 0x43, 0x61, 0x7a, 0x01, 0x7f, 0x80, 0xff, 0x30,
                                            0x4142, 0x7fff, 0x8000, 0xffff, 0x0100, 0x8080};
        static const uint32_t lengths[] = {0, 1, 2, 3, 5, 7, 8, 9, 15, 16, 17, 100, 0xffffffff, 0xfffffff8,
                                           0xfffffff0, 0xffffffef, 0x80000000, 0x7fffffff};
        unsigned imm = rnd() & 0x7f, words = imm & 1, n = words ? 8 : 16, s = pick(8), mem = pick(2);
        uint8_t op = (uint8_t)(0x60 + pick(4));
        uint8_t str[2][16];
        for (unsigned v = 0; v < 2; ++v) {
            for (unsigned k = 0; k < n; ++k) {
                uint16_t c = pick(8) == 0 ? 0 : alphabet[pick(words ? 16 : 10)];
                if (words) memcpy(str[v] + 2 * k, &c, 2);
                else str[v][k] = (uint8_t)c;
            }
        }
        if (pick(3) == 0) {
            unsigned at = pick(n), len = 1 + pick(4);
            for (unsigned k = 0; k < len && at + k < n; ++k) {
                if (words) memcpy(str[1] + 2 * (at + k), str[0] + 2 * k, 2);
                else str[1][at + k] = str[0][k];
            }
        }
        uint32_t va = SCRATCH + 0xd00 + 16 * x, vb = mem ? SCRATCH + 0xd80 + 16 * pick(4) + (pick(2) ? pick(16) : 0) : SCRATCH + 0xd00 + 16 * s;
        for (unsigned k = 0; k < 4; ++k) {
            uint32_t w0, w1;
            memcpy(&w0, str[0] + 4 * k, 4);
            memcpy(&w1, str[1] + 4 * k, 4);
            put_dword(e, va + 4 * k, w0);
            if (mem || s != x) put_dword(e, vb + 4 * k, w1);
        }
        b(e, 0x0f);
        b(e, 0x10);
        abs_rm(e, x, va);
        if (!mem && s != x) {
            b(e, 0x0f);
            b(e, 0x10);
            abs_rm(e, s, vb);
        }
        if (op <= 0x61) {
            b(e, 0xb8);
            d(e, pick(2) ? lengths[pick(18)] : pick(n + 1));
            b(e, 0xba);
            d(e, pick(2) ? lengths[pick(18)] : pick(n + 1));
        }
        sse4_op(e, 3, op);
        if (mem) abs_rm(e, x, vb);
        else b(e, (uint8_t)(0xc0 | x << 3 | s));
        b(e, (uint8_t)imm);
        break;
    }
    case 10:
        sse4_op(e, 3, 0x42);
        if (pick(2)) b(e, (uint8_t)(0xc0 | x << 3 | pick(8)));
        else aligned_mem(e, (uint8_t)x);
        b(e, (uint8_t)rnd());
        break;
    default: {
        unsigned form = pick(5);
        uint8_t dst = reg_any();
        if (form == 4) {
            if (pick(4) == 0) b(e, 0x66);
            b(e, 0xf3);
            b(e, 0x0f);
            b(e, 0xb8);
        } else {
            if (form >= 2) b(e, 0x66);
            b(e, 0xf2);
            b(e, 0x0f);
            b(e, 0x38);
            b(e, form == 0 || form == 3 ? 0xf0 : 0xf1);
        }
        if (pick(2)) b(e, (uint8_t)(0xc0 | dst << 3 | pick(8)));
        else modrm_mem(e, dst);
        break;
    }
    }
}

/* MXCSR modes: FTZ and DAZ alone and together under each rounding mode, weighted to the ones games set */
static uint32_t mx_mode(void)
{
    static const uint32_t modes[] = {0x9fc0, 0x9fc0, 0x9fc0, 0x9f80, 0x9f80, 0x1fc0, 0x1fc0, 0x1f80,
                                     0x3f80, 0x5f80, 0x7f80, 0xbfc0, 0xdfc0, 0xffc0, 0xbf80, 0x5fc0};
    if (pick(4) == 0) return 0x1f80 | pick(4) << 13 | (pick(2) ? 0x8000u : 0) | (pick(2) ? 0x40u : 0);
    return modes[pick(sizeof(modes) / sizeof(modes[0]))];
}

/* singles around the denormal range and FLT_MIN, with the sse4 specials and ordinary values */
static uint32_t mx_float(void)
{
    uint32_t s = pick(2) << 31;
    switch (pick(11)) {
    case 0: case 1: return s | (1 + pick(0x7fffff));
    case 2: return s | (0x00800000u - 8 + pick(16));
    case 3: return s | (pick(2) ? 0x007ffff0u : 0) | pick(16);
    case 4: return s | (1 + pick(24)) << 23 | (rnd() & 0x7fffff);
    case 5: return s | (115 + pick(24)) << 23 | (rnd() & 0x7fffff);
    case 6: return s | (230 + pick(24)) << 23 | (rnd() & 0x7fffff);
    case 7: return sse4_f32[pick(sizeof(sse4_f32) / sizeof(sse4_f32[0]))];
    case 8: return sse4_float();
    default: return rnd();
    }
}

static uint64_t mx_double(void)
{
    uint64_t s = (uint64_t)pick(2) << 63, m = ((uint64_t)rnd() << 32 | rnd()) & 0xfffffffffffffull;
    switch (pick(12)) {
    case 0: case 1: return s | (m ? m : 1);
    case 2: return s | (0x0010000000000000ull - 8 + pick(16));
    case 3: return s | (uint64_t)(1 + pick(40)) << 52 | m;
    case 4: return s | (uint64_t)(1015 + pick(16)) << 52 | m;
    case 5: return s | (uint64_t)(896 + pick(3)) << 52 | (pick(2) ? m : m >> 20);
    case 6: return s | (uint64_t)(873 + pick(25)) << 52 | m;
    case 7: return s | (uint64_t)(1100 + pick(940)) << 52 | m;
    case 8: return sse4_f64[pick(sizeof(sse4_f64) / sizeof(sse4_f64[0]))];
    case 9: return sse4_double();
    default: return (uint64_t)rnd() << 32 | rnd();
    }
}

static uint32_t mx_int(void)
{
    static const uint32_t ints[] = {0, 1, 0xffffffff, 0x7fffffff, 0x80000000, 0x01000001, 0x00ffffff, 0xfeffffff,
                                    0x7fffffc0, 0x7fffff80, 0x80000001, 0x40000001, 0x00800001};
    if (pick(2)) return ints[pick(sizeof(ints) / sizeof(ints[0]))];
    return pick(2) ? rnd() : rnd() >> pick(31);
}

/* x (op) y lands within a few units of FLT_MIN, so the result is tiny before or after rounding */
static void mx_pair32(int div, uint32_t *x, uint32_t *y)
{
    uint32_t sx = 0x800000u | (rnd() & 0x7fffff), sy, ex, ey;
    if (!div) {
        ex = 100 + pick(27);
        ey = 127 - ex;
        sy = (uint32_t)(((1ull << 47) + sx / 2) / sx) + pick(7) - 3;
    } else {
        ey = 127 + pick(60);
        ex = ey - 126;
        sy = sx;
        sx = sx + pick(7) - 3;
    }
    if (sx > 0xffffff) sx = 0xffffff;
    if (sy > 0xffffff) sy = 0xffffff;
    if (sx < 0x800000) sx = 0x800000;
    if (sy < 0x800000) sy = 0x800000;
    *x = pick(2) << 31 | ex << 23 | (sx & 0x7fffff);
    *y = pick(2) << 31 | ey << 23 | (sy & 0x7fffff);
}

static void mx_pair64(int div, uint64_t *x, uint64_t *y)
{
    const uint64_t one = 1ull << 52;
    uint64_t sx = one | (((uint64_t)rnd() << 32 | rnd()) & (one - 1)), sy, ex, ey;
    if (!div) {
        ex = 900 + pick(123);
        ey = 1023 - ex;
        sy = (uint64_t)((((unsigned __int128)1 << 105) + sx / 2) / sx) + pick(7) - 3;
    } else {
        ey = 1023 + pick(200);
        ex = ey - 1022;
        sy = sx;
        sx = sx + pick(7) - 3;
    }
    if (sx >= 2 * one) sx = 2 * one - 1;
    if (sy >= 2 * one) sy = 2 * one - 1;
    if (sx < one) sx = one;
    if (sy < one) sy = one;
    *x = (uint64_t)pick(2) << 63 | ex << 52 | (sx & (one - 1));
    *y = (uint64_t)pick(2) << 63 | ey << 52 | (sy & (one - 1));
}

enum { MX_IMM = 1, MX_CMP = 2, MX_ROUND = 4, MX_GPR = 8, MX_GSRC = 16, MX_HALF = 32, MX_PAIR = 64, MX_DIV = 128 };

struct mx_op {
    uint8_t pfx, map, op, kind, flags;
};

/* kind: the source values, 0 ps, 1 pd, 2 ss, 3 sd, 4 an integer, 5 packed integers */
static const struct mx_op mx_ops[] = {
    {0x00, 1, 0x58, 0, 0}, {0x66, 1, 0x58, 1, 0}, {0xf3, 1, 0x58, 2, 0}, {0xf2, 1, 0x58, 3, 0},
    {0x00, 1, 0x5c, 0, 0}, {0x66, 1, 0x5c, 1, 0}, {0xf3, 1, 0x5c, 2, 0}, {0xf2, 1, 0x5c, 3, 0},
    {0x00, 1, 0x59, 0, MX_PAIR}, {0x66, 1, 0x59, 1, MX_PAIR}, {0xf3, 1, 0x59, 2, MX_PAIR}, {0xf2, 1, 0x59, 3, MX_PAIR},
    {0x00, 1, 0x59, 0, MX_PAIR}, {0x66, 1, 0x59, 1, MX_PAIR}, {0xf3, 1, 0x59, 2, MX_PAIR}, {0xf2, 1, 0x59, 3, MX_PAIR},
    {0x00, 1, 0x5e, 0, MX_PAIR | MX_DIV}, {0x66, 1, 0x5e, 1, MX_PAIR | MX_DIV},
    {0xf3, 1, 0x5e, 2, MX_PAIR | MX_DIV}, {0xf2, 1, 0x5e, 3, MX_PAIR | MX_DIV},
    {0x00, 1, 0x5d, 0, 0}, {0x66, 1, 0x5d, 1, 0}, {0xf3, 1, 0x5d, 2, 0}, {0xf2, 1, 0x5d, 3, 0},
    {0x00, 1, 0x5f, 0, 0}, {0x66, 1, 0x5f, 1, 0}, {0xf3, 1, 0x5f, 2, 0}, {0xf2, 1, 0x5f, 3, 0},
    {0x00, 1, 0x51, 0, 0}, {0x66, 1, 0x51, 1, 0}, {0xf3, 1, 0x51, 2, 0}, {0xf2, 1, 0x51, 3, 0},
    {0x00, 1, 0xc2, 0, MX_IMM | MX_CMP}, {0x66, 1, 0xc2, 1, MX_IMM | MX_CMP},
    {0xf3, 1, 0xc2, 2, MX_IMM | MX_CMP}, {0xf2, 1, 0xc2, 3, MX_IMM | MX_CMP},
    {0x00, 1, 0x2e, 2, 0}, {0x00, 1, 0x2f, 2, 0}, {0x66, 1, 0x2e, 3, 0}, {0x66, 1, 0x2f, 3, 0},
    {0x00, 1, 0x5a, 0, MX_HALF}, {0x66, 1, 0x5a, 1, 0}, {0xf3, 1, 0x5a, 2, 0}, {0xf2, 1, 0x5a, 3, 0},
    {0xf2, 1, 0x5a, 3, 0}, {0x66, 1, 0x5a, 1, 0},
    {0x00, 1, 0x5b, 5, 0}, {0x66, 1, 0x5b, 0, 0}, {0xf3, 1, 0x5b, 0, 0},
    {0xf3, 1, 0x2d, 2, MX_GPR}, {0xf2, 1, 0x2d, 3, MX_GPR}, {0xf3, 1, 0x2c, 2, MX_GPR}, {0xf2, 1, 0x2c, 3, MX_GPR},
    {0xf3, 1, 0x2a, 4, MX_GSRC}, {0xf2, 1, 0x2a, 4, MX_GSRC},
    {0xf2, 1, 0xe6, 1, 0}, {0x66, 1, 0xe6, 1, 0}, {0xf3, 1, 0xe6, 5, MX_HALF},
    {0xf2, 1, 0x7c, 0, 0}, {0xf2, 1, 0x7d, 0, 0}, {0x66, 1, 0x7c, 1, 0}, {0x66, 1, 0x7d, 1, 0},
    {0xf2, 1, 0xd0, 0, 0}, {0x66, 1, 0xd0, 1, 0},
    {0x00, 1, 0x52, 0, 0}, {0x00, 1, 0x53, 0, 0}, {0xf3, 1, 0x52, 2, 0}, {0xf3, 1, 0x53, 2, 0},
    {0x66, 3, 0x08, 0, MX_IMM | MX_ROUND}, {0x66, 3, 0x09, 1, MX_IMM | MX_ROUND},
    {0x66, 3, 0x0a, 2, MX_IMM | MX_ROUND}, {0x66, 3, 0x0b, 3, MX_IMM | MX_ROUND},
    {0x66, 3, 0x40, 0, MX_IMM}, {0x66, 3, 0x41, 1, MX_IMM},
};

/* lanes of a destination and a source of kind; multiplies and divides often pair them so the result lands
   within a few units of the smallest normal */
static void mx_lanes(unsigned kind, unsigned flags, uint32_t d[4], uint32_t s[4])
{
    int dbl = kind == 1 || kind == 3;
    for (unsigned k = 0; k < 4; k += dbl ? 2 : 1) {
        uint64_t x, y;
        if (dbl) {
            if ((flags & MX_PAIR) && pick(3)) {
                mx_pair64(flags & MX_DIV, &x, &y);
            } else {
                x = mx_double();
                y = mx_double();
            }
            d[k] = (uint32_t)x;
            d[k + 1] = (uint32_t)(x >> 32);
            s[k] = (uint32_t)y;
            s[k + 1] = (uint32_t)(y >> 32);
        } else if ((flags & MX_PAIR) && pick(3)) {
            mx_pair32(flags & MX_DIV, &d[k], &s[k]);
        } else {
            d[k] = mx_float();
            s[k] = kind >= 4 ? mx_int() : mx_float();
        }
    }
}

static void mx_xmm(struct emitter *e, unsigned x, const uint32_t v[4])
{
    uint32_t address = SCRATCH + 0xd00 + 16 * x;
    for (unsigned k = 0; k < 4; ++k) put_dword(e, address + 4 * k, v[k]);
    b(e, 0x0f);
    b(e, 0x10);
    abs_rm(e, x, address);
}

static void mx_opcode(struct emitter *e, const struct mx_op *op)
{
    if (op->pfx) b(e, op->pfx);
    b(e, 0x0f);
    if (op->map == 3) b(e, 0x3a);
    b(e, op->op);
}

static void mx_imm(struct emitter *e, const struct mx_op *op)
{
    if (!(op->flags & MX_IMM)) return;
    if (op->flags & MX_CMP) b(e, (uint8_t)pick(8));
    else if (op->flags & MX_ROUND) b(e, (uint8_t)(pick(16) | (pick(2) ? 4 : 0)));
    else b(e, (uint8_t)rnd());
}

static const struct mx_op *mx_pick(int xmm_only)
{
    for (;;) {
        const struct mx_op *op = &mx_ops[pick(sizeof(mx_ops) / sizeof(mx_ops[0]))];
        if (!xmm_only || !(op->flags & (MX_GPR | MX_GSRC))) return op;
    }
}

/* SSE arithmetic, compares, conversions and rounds after ldmxcsr of a non-default mode, on denormals and values
   around FLT_MIN and DBL_MIN; half the time a branch first ends the block, so the translator starts a new one in
   that mode. Some cases chain a second operation on the result, after a rep stos long enough to leave the
   translation for its handler and come back, or after multiplying denormals on the x87 (exactly, so the 80-bit and
   the interpreter's double result round once to the same stored value), which MXCSR must not affect. */
static void gen_mxcsr(struct emitter *e)
{
    const struct mx_op *op = mx_pick(0);
    uint32_t dv[4], sv[4];
    unsigned x = pick(8), s = pick(8), gpr = reg_any(), mem = pick(2), packed = op->kind <= 1 || op->kind == 5;
    e->uses_xmm = 1;
    put_dword(e, SCRATCH + 0xe00, mx_mode());
    b(e, 0x0f);
    b(e, 0xae);
    abs_rm(e, 2, SCRATCH + 0xe00);
    if (pick(2)) {
        b(e, 0x74);
        b(e, 0x00);
    }
    mx_lanes(op->kind, op->flags, dv, sv);
    if (!(op->flags & MX_GPR)) mx_xmm(e, x, dv);
    uint32_t address = SCRATCH + 0xd80 + (packed && !(op->flags & MX_HALF) ? 16 * pick(4) : 4 * pick(12));
    if (op->flags & MX_GSRC) {
        if (mem) {
            put_dword(e, address, sv[0]);
        } else {
            b(e, (uint8_t)(0xb8 + gpr));
            d(e, sv[0]);
        }
    } else if (mem) {
        unsigned n = (op->flags & MX_HALF) || op->kind == 3 ? 2 : packed ? 4 : 1;
        for (unsigned k = 0; k < n; ++k) put_dword(e, address + 4 * k, sv[k]);
    } else if (s != x || (op->flags & MX_GPR)) {
        mx_xmm(e, s, sv);
    }
    mx_opcode(e, op);
    unsigned reg = (op->flags & MX_GPR) ? gpr : x;
    if (mem) abs_rm(e, reg, address);
    else b(e, (uint8_t)(0xc0 | reg << 3 | ((op->flags & MX_GSRC) ? gpr : s)));
    mx_imm(e, op);
    unsigned extra = (op->flags & MX_GPR) ? 3 : pick(4);
    if (extra == 0) {
        put_dword(e, SCRATCH + 0xe10, mx_float());
        put_dword(e, SCRATCH + 0xe14, mx_float());
        b(e, 0xd9);
        abs_rm(e, 0, SCRATCH + 0xe10);
        b(e, 0xd9);
        abs_rm(e, 0, SCRATCH + 0xe14);
        b(e, 0xde);
        b(e, 0xc9);
        b(e, pick(2) ? 0xd9 : 0xdd);
        abs_rm(e, 3, SCRATCH + 0xe18);
        if (pick(2)) {
            const struct mx_op *next = mx_pick(1);
            mx_opcode(e, next);
            b(e, (uint8_t)(0xc0 | x << 3 | x));
            mx_imm(e, next);
        }
    } else if (extra == 1) {
        const struct mx_op *next = mx_pick(1);
        b(e, 0xb9);
        d(e, 17 + pick(16));
        b(e, 0xbf);
        d(e, SCRATCH + 0xa00);
        b(e, 0xf3);
        b(e, 0xab);
        mx_opcode(e, next);
        b(e, (uint8_t)(0xc0 | x << 3 | x));
        mx_imm(e, next);
    } else if (extra == 2) {
        const struct mx_op *next = mx_pick(1);
        unsigned y = pick(8);
        mx_lanes(next->kind, next->flags, dv, sv);
        if (y != x) mx_xmm(e, y, dv);
        mx_opcode(e, next);
        b(e, (uint8_t)(0xc0 | y << 3 | x));
        mx_imm(e, next);
    }
    put_dword(e, SCRATCH + 0xe00, 0x1f80);
    b(e, 0x0f);
    b(e, 0xae);
    abs_rm(e, 2, SCRATCH + 0xe00);
}

typedef void (*generator)(struct emitter *e);

static int fuzz_families;

static unsigned choose_family(void)
{
    unsigned family = pick(4);
    if (!(fuzz_families & (1u << family))) {
        for (family = 0; family < 4 && !(fuzz_families & (1u << family)); ++family) {}
    }
    if (family == 4 && (fuzz_families & 32) && !(fuzz_families & 16)) family = 5;
    if (family == 4 && (fuzz_families & 64) && !(fuzz_families & 48)) family = 6;
    return family;
}

static void emit_case(struct emitter *e, unsigned family)
{
    static const generator integer[] = {gen_alu, gen_alu, gen_group1, gen_incdec, gen_group3,
                                        gen_div, gen_shift, gen_shift, gen_double_shift,
                                        gen_bit, gen_move, gen_move, gen_stack, gen_string,
                                        gen_imul};
    static const generator vector[] = {gen_sse, gen_sse, gen_sse, gen_sse_shift_imm};
    e->mask = F_ARITH;
    if (family == 0) integer[pick(sizeof(integer) / sizeof(integer[0]))](e);
    else if (family == 1) vector[pick(sizeof(vector) / sizeof(vector[0]))](e);
    else if (family == 2) gen_x87(e);
    else if (family == 4) gen_rare(e);
    else if (family == 5) gen_sse4(e);
    else if (family == 6) gen_mxcsr(e);
    else gen_mmx(e);
    if (family == 0 && e->mask == F_ARITH && pick(3) == 0) flags_test(e);
}

static void emit_harness(struct emitter *e, unsigned family)
{
    b(e, 0x60);
    b(e, 0x9c);
    b(e, 0x89); b(e, 0x25); d(e, SAVE_ESP);
    b(e, 0xbc); d(e, STACK_TOP);
    b(e, 0xff); b(e, 0x35); d(e, STATE_IN + 32);
    b(e, 0x9d);
    static const uint8_t loads[8] = {0x05, 0x0d, 0x15, 0x1d, 0x00, 0x2d, 0x35, 0x3d};
    for (int r = 0; r < 8; ++r) {
        if (r == 4) continue;
        b(e, 0x8b); b(e, loads[r]); d(e, STATE_IN + 4 * (uint32_t)r);
    }
    for (uint8_t x = 0; x < 8; ++x) {
        b(e, 0xf3); b(e, 0x0f); b(e, 0x6f); b(e, (uint8_t)(0x05 | (x << 3))); d(e, XMM_IN + 16u * x);
    }
    if (family == 3) {
        for (uint8_t x = 0; x < 8; ++x) {
            b(e, 0x0f); b(e, 0x6f); b(e, (uint8_t)(0x05 | (x << 3))); d(e, MM_IN + 8u * x);
        }
    }
}

static void emit_epilogue(struct emitter *e, unsigned family)
{
    static const uint8_t stores[8] = {0x05, 0x0d, 0x15, 0x1d, 0x25, 0x2d, 0x35, 0x3d};
    for (int r = 0; r < 8; ++r) {
        b(e, 0x89); b(e, stores[r]); d(e, STATE_OUT + 4 * (uint32_t)r);
    }
    b(e, 0x9c);
    b(e, 0x8f); b(e, 0x05); d(e, STATE_OUT + 32);
    for (uint8_t x = 0; x < 8; ++x) {
        b(e, 0xf3); b(e, 0x0f); b(e, 0x7f); b(e, (uint8_t)(0x05 | (x << 3))); d(e, XMM_OUT + 16u * x);
    }
    if (family == 3) {
        for (uint8_t x = 0; x < 8; ++x) {
            b(e, 0x0f); b(e, 0x7f); b(e, (uint8_t)(0x05 | (x << 3))); d(e, MM_OUT + 8u * x);
        }
        b(e, 0x0f); b(e, 0x77);
    }
    b(e, 0x8b); b(e, 0x25); d(e, SAVE_ESP);
    b(e, 0x9d);
    b(e, 0x61);
    b(e, 0xc3);
}

static uint64_t fnv(const uint8_t *bytes, size_t length)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t k = 0; k < length; ++k) h = (h ^ bytes[k]) * 1099511628211ull;
    return h;
}

static void print_code(unsigned k)
{
    const uint8_t *code = g2h(CODE_BASE + k * CASE_SIZE);
    unsigned start = 1 + 1 + 6 + 5 + 6 + 1 + 7 * 6 + 8 * 8;
    if (code[start] == 0x0f && code[start + 1] == 0x6f) start += 8 * 7;
    for (unsigned n = start; n < CASE_SIZE && !(code[n] == 0x89 && code[n + 1] == 0x05 &&
                                                gr32(CODE_BASE + k * CASE_SIZE + n + 2) == STATE_OUT); ++n) {
        printf("%02x", code[n]);
    }
}

static int fuzz(uint64_t seed, unsigned count, int dump)
{
    if (!gmem_map(CODE_BASE, CODE_SIZE, GPROT_RWX, 1) || !gmem_map(DATA_BASE, DATA_SIZE, GPROT_RW, 1)) {
        s32_error("selftest: could not map the test regions");
        return 1;
    }
    const unsigned per_batch = CODE_SIZE / CASE_SIZE;
    uint32_t masks[CODE_SIZE / CASE_SIZE];
    uint32_t states[CODE_SIZE / CASE_SIZE][9];
    uint8_t *initial_scratch = malloc(SCRATCH_SIZE);
    for (unsigned done = 0; done < count;) {
        unsigned batch = count - done < per_batch ? count - done : per_batch;
        rng_state = seed * 0x9e3779b97f4a7c15ull + done + 1;
        for (unsigned k = 0; k < batch; ++k) {
            struct emitter e = {g2h(CODE_BASE + k * CASE_SIZE), NULL, F_ARITH, 0, 0};
            e.start = e.p;
            memset(e.p, 0xcc, CASE_SIZE);
            unsigned family = choose_family();
            emit_harness(&e, family);
            emit_case(&e, family);
            emit_epilogue(&e, family);
            masks[k] = e.mask;
            for (int r = 0; r < 8; ++r) states[k][r] = interesting();
            states[k][3] = SCRATCH + 0x100;
            states[k][6] = pick(32);
            states[k][4] = STACK_TOP;
            states[k][8] = (rnd() & F_ARITH) | 0x202;
        }
        if (dump == 2) {
            for (unsigned k = 0; k < batch; ++k) {
                printf("%u ", done + k);
                print_code(k);
                printf("\n");
            }
            done += batch;
            continue;
        }
        cpu_flush_code(CODE_BASE, CODE_SIZE);
        for (unsigned k = 0; k < batch; ++k) {
            rng_state = seed ^ (0x51ed270b2ull * (done + k + 1));
            for (unsigned n = 0; n < SCRATCH_SIZE; ++n) initial_scratch[n] = (uint8_t)rnd();
            memcpy(g2h(SCRATCH), initial_scratch, SCRATCH_SIZE);
            memcpy(g2h(STATE_IN), states[k], 36);
            for (unsigned n = 0; n < 32; ++n) {
                static const uint32_t specials[] = {0x7fc00000, 0xffc00000, 0x7f800000, 0xff800000,
                                                    0x00000001, 0x80000000, 0x3f800000, 0x4f000000,
                                                    0xcf000000, 0x7f7fffff, 0x00800000, 0x3effffff};
                uint32_t v = pick(4) == 0 ? specials[pick(12)] : rnd();
                gw32(XMM_IN + 4 * n, v);
            }
            for (unsigned n = 0; n < 4; ++n) {
                static const double values[] = {0.0, -0.0, 1.0, -1.5, 3.141592653589793, 1e300, -1e-300,
                                                2147483647.5, -2147483648.5, 65535.25, 0.5, 2.5};
                double v = pick(3) == 0 ? values[pick(12)] : ((double)(int32_t)rnd() / (1 + pick(1000)));
                memcpy(g2h(FPU_IN + 8 * n), &v, 8);
            }
            for (unsigned n = 0; n < 4; ++n) gw32(FPU_IN + 32 + 4 * n, rnd() % 2000 - 1000);
            memset(g2h(XMM_OUT), 0, 128);
            memset(g2h(MM_OUT), 0, 64);
            for (unsigned n = 0; n < 16; ++n) gw32(MM_IN + 4 * n, interesting());
            memset(g2h(FPU_OUT), 0, 16);
            cpu_call(CODE_BASE + k * CASE_SIZE, NULL, 0);
            uint32_t out[9];
            memcpy(out, g2h(STATE_OUT), 36);
            uint64_t h = fnv(g2h(SCRATCH), SCRATCH_SIZE) ^ (fnv(g2h(XMM_OUT), 128) * 31) ^
                         (fnv(g2h(FPU_OUT), 16) * 131) ^ (fnv(g2h(MM_OUT), 64) * 257);
            printf("%u %08x %08x %08x %08x %08x %08x %08x %08x %08x %016llx", done + k, out[0], out[1],
                   out[2], out[3], out[4], out[5], out[6], out[7], out[8] & masks[k], (unsigned long long)h);
            if (dump) {
                printf(" code=");
                print_code(k);
                printf(" in=");
                for (int r = 0; r < 9; ++r) printf("%08x%s", states[k][r], r < 8 ? "," : "");
                printf(" fpu=%016llx,%016llx", (unsigned long long)gr64(FPU_OUT), (unsigned long long)gr64(FPU_OUT + 8));
                printf(" fin=%016llx,%016llx,%016llx,%016llx", (unsigned long long)gr64(FPU_IN),
                       (unsigned long long)gr64(FPU_IN + 8), (unsigned long long)gr64(FPU_IN + 16),
                       (unsigned long long)gr64(FPU_IN + 24));
            }
            printf("\n");
        }
        done += batch;
    }
    free(initial_scratch);
    fflush(stdout);
#if defined(__x86_64__)
    extern void compat32_mode_guard_report(void);
    if (cpu_current_kind() == CPU_COMPAT32) compat32_mode_guard_report();
#endif
    return 0;
}

int interp_forms_main(int argc, char **argv);

static int family_named(const char *list, const char *name)
{
    size_t n = strlen(name);
    for (const char *p = list; (p = strstr(p, name)) != NULL; p += n) {
        int before = p > list && ((p[-1] >= 'a' && p[-1] <= 'z') || (p[-1] >= '0' && p[-1] <= '9'));
        int after = (p[n] >= 'a' && p[n] <= 'z') || (p[n] >= '0' && p[n] <= '9');
        if (!before && !after) return 1;
    }
    return 0;
}

int s32_selftest_main(int argc, char **argv)
{
    if (argc >= 1 && !strcmp(argv[0], "forms")) return interp_forms_main(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "fuzz")) {
        uint64_t seed = argc >= 2 ? strtoull(argv[1], NULL, 0) : 1;
        unsigned count = argc >= 3 ? (unsigned)strtoul(argv[2], NULL, 0) : 1000;
        int dump = argc >= 4 && !strcmp(argv[3], "dump") ? 1 : argc >= 4 && !strcmp(argv[3], "code") ? 2 : 0;
        const char *families = getenv("S32_FUZZ");
        fuzz_families = 0;
        if (!families || family_named(families, "int")) fuzz_families |= 1;
        if (!families || family_named(families, "sse")) fuzz_families |= 2;
        if (!families || family_named(families, "x87")) fuzz_families |= 4;
        if (!families || family_named(families, "mmx")) fuzz_families |= 8;
        if (families && family_named(families, "rare")) fuzz_families |= 16;
        if (families && family_named(families, "sse4")) fuzz_families |= 32;
        if (families && family_named(families, "mxcsr")) fuzz_families |= 64;
        return fuzz(seed, count, dump);
    }
    s32_error("usage: 32silicon [--cpu=...] --selftest fuzz <seed> <count> [dump|code] | forms [decode]");
    return 64;
}
