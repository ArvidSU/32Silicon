/* Packed SSE through SSE4.1 for the arm64 translator. jit_arm64.h includes this file. */

static inline uint32_t v3(uint32_t base, unsigned rd, unsigned rn, unsigned rm) { return base | rm << 16 | rn << 5 | rd; }
static inline uint32_t v2(uint32_t base, unsigned rd, unsigned rn) { return base | rn << 5 | rd; }

enum { VSZ_B = 0, VSZ_H = 1u << 22, VSZ_S = 2u << 22, VSZ_D = 3u << 22, VF_D = 1u << 22 };

#define V_FADD 0x4E20D400u
#define V_FSUB 0x4EA0D400u
#define V_FMUL 0x6E20DC00u
#define V_FDIV 0x6E20FC00u
#define V_FADDP 0x6E20D400u
#define V_FCMEQ 0x4E20E400u
#define V_FCMEQ0 0x4EA0D800u
#define V_FCMGE 0x6E20E400u
#define V_FCMGT 0x6EA0E400u
#define V_FSQRT 0x6EA1F800u
#define V_SCVTF 0x4E21D800u
#define V_FCVTZS 0x4EA1B800u
#define V_FCVTNS 0x4E21A800u
#define V_FCVTL 0x0E617800u
#define V_FRINTI 0x6EA19800u
#define V_FMAX 0x4E20F400u
#define V_FMIN 0x4EA0F400u
#define V_FCVTN 0x0E616800u
#define V_ADD 0x4E208400u
#define V_SUB 0x6E208400u
#define V_SQADD 0x4E200C00u
#define V_UQADD 0x6E200C00u
#define V_SQSUB 0x4E202C00u
#define V_UQSUB 0x6E202C00u
#define V_MUL 0x4E209C00u
#define V_CMEQ 0x6E208C00u
#define V_CMGT 0x4E203400u
#define V_URHADD 0x6E201400u
#define V_SMAX 0x4E206400u
#define V_SMIN 0x4E206C00u
#define V_UMAX 0x6E206400u
#define V_UMIN 0x6E206C00u
#define V_UABD 0x6E207400u
#define V_ADDP 0x4E20BC00u
#define V_USHL 0x6E204400u
#define V_SSHL 0x4E204400u
#define V_AND 0x4E201C00u
#define V_BIC 0x4E601C00u
#define V_ORR 0x4EA01C00u
#define V_EOR 0x6E201C00u
#define V_BSL 0x6E601C00u
#define V_BIF 0x6EE01C00u
#define V_NOT 0x6E205800u
#define V_ABS 0x4E20B800u
#define V_XTN 0x0E212800u
#define V_SQXTN 0x0E214800u
#define V_SQXTUN 0x2E212800u
#define V_Q 0x40000000u
#define V_UADDLP 0x6E202800u
#define V_UMINV_S 0x6EB1A800u
#define V_SMULL 0x0E20C000u
#define V_UMULL 0x2E20C000u
#define V_UZP1 0x4E001800u
#define V_TRN1 0x4E002800u
#define V_ZIP1 0x4E003800u
#define V_UZP2 0x4E005800u
#define V_TRN2 0x4E006800u
#define V_ZIP2 0x4E007800u
#define V_REV64 0x4E200800u
#define V_TBL1 0x4E000000u

static inline uint32_t v_ins(unsigned esz, unsigned vd, unsigned di, unsigned vn, unsigned si)
{
    return 0x6E000400u | (((di << 1) | 1u) << esz) << 16 | (si << esz) << 11 | vn << 5 | vd;
}
static inline uint32_t v_dup(unsigned esz, unsigned vd, unsigned vn, unsigned i)
{
    return 0x4E000400u | (((i << 1) | 1u) << esz) << 16 | vn << 5 | vd;
}
static inline uint32_t v_dup_scalar(unsigned esz, unsigned vd, unsigned vn, unsigned i)
{
    return 0x5E000400u | (((i << 1) | 1u) << esz) << 16 | vn << 5 | vd;
}
static inline uint32_t v_umov(unsigned esz, unsigned rd, unsigned vn, unsigned i)
{
    return (esz == 3 ? 0x4E003C00u : 0x0E003C00u) | (((i << 1) | 1u) << esz) << 16 | vn << 5 | rd;
}
static inline uint32_t v_ins_gen(unsigned esz, unsigned vd, unsigned i, unsigned rn)
{
    return 0x4E001C00u | (((i << 1) | 1u) << esz) << 16 | rn << 5 | vd;
}
static inline uint32_t v_ext(unsigned vd, unsigned vn, unsigned vm, unsigned n) { return 0x6E000000u | vm << 16 | n << 11 | vn << 5 | vd; }
static inline uint32_t v_movi32(unsigned vd, unsigned imm8, unsigned shift)
{
    return 0x4F000400u | (imm8 >> 5) << 16 | (shift / 8) << 13 | (imm8 & 31u) << 5 | vd;
}
static inline uint32_t v_movi8(unsigned vd, unsigned imm8) { return 0x4F00E400u | (imm8 >> 5) << 16 | (imm8 & 31u) << 5 | vd; }
static inline uint32_t v_movi64(unsigned vd, unsigned bytes) { return 0x6F00E400u | (bytes >> 5) << 16 | (bytes & 31u) << 5 | vd; }
static inline uint32_t v_shl(unsigned esz, unsigned vd, unsigned vn, unsigned n) { return 0x4F005400u | ((8u << esz) + n) << 16 | vn << 5 | vd; }
static inline uint32_t v_ushr(unsigned esz, unsigned vd, unsigned vn, unsigned n) { return 0x6F000400u | ((16u << esz) - n) << 16 | vn << 5 | vd; }
static inline uint32_t v_sshr(unsigned esz, unsigned vd, unsigned vn, unsigned n) { return 0x4F000400u | ((16u << esz) - n) << 16 | vn << 5 | vd; }
static inline uint32_t v_usra(unsigned esz, unsigned vd, unsigned vn, unsigned n) { return 0x6F001400u | ((16u << esz) - n) << 16 | vn << 5 | vd; }
static inline uint32_t v_sxtl(unsigned esz, unsigned vd, unsigned vn) { return 0x0F00A400u | (8u << esz) << 16 | vn << 5 | vd; }
static inline uint32_t a_fcmp_s(uint32_t vec_base, int dbl, unsigned rd, unsigned rn, unsigned rm)
{
    return vec_base | 0x10000000u | (dbl ? VF_D : 0) | rm << 16 | rn << 5 | rd;
}
static inline uint32_t a_fcvtns64(int dbl, unsigned rd, unsigned rn) { return (dbl ? 0x9E600000u : 0x9E200000u) | rn << 5 | rd; }
static inline uint32_t a_frinti(int dbl, unsigned rd, unsigned rn) { return (dbl ? 0x1E67C000u : 0x1E27C000u) | rn << 5 | rd; }
static inline uint32_t a_fminmax(int dbl, int max, unsigned rd, unsigned rn, unsigned rm)
{
    return (max ? 0x1E204800u : 0x1E205800u) | (dbl ? 0x00400000u : 0) | rm << 16 | rn << 5 | rd;
}

enum { NOK = ~0u };

/* the operands of a packed SSE instruction, from a specialised uop or from op_sse's decoded instruction */
struct jv {
    const struct uop *u;
    uop_fn *fn;
    unsigned op;
    int p;
    int mem;
    int from_in;
    unsigned d, s, imm;
    unsigned k;
};

static unsigned jv_ea(struct jctx *j, const struct jv *v)
{
    return v->from_in ? j_ea_insn(j, &v->u->in) : j_ea(j, v->u);
}

static unsigned jv_cold(struct jctx *j, struct jv *v)
{
    if (v->k == NOK) v->k = j_cold(j, v->u, v->fn, 0);
    return v->k;
}

static struct jea jv_eaf(struct jctx *j, const struct jv *v, unsigned bytes, unsigned align)
{
    return v->from_in ? j_eaf_insn(j, &v->u->in, bytes, align) : j_eaf(j, v->u, bytes, align);
}

/* a 128-bit source: the cached register, or (memory forms) v1, with the 16-byte alignment check when align */
static unsigned jv_src(struct jctx *j, struct jv *v, int align)
{
    if (!v->mem) return jx_reg(j, v->s);
    struct jea e = jv_eaf(j, v, 16, align ? 16 : 0);
    if (align) j_alignf(j, v->u, e);
    j_vldf(j, e, 4, 1, 1);
    return 1;
}

/* the low 64 (size 3) or 32 (size 2) bits of the source, unaligned in memory */
static unsigned jv_src_lo(struct jctx *j, struct jv *v, unsigned size)
{
    if (!v->mem) return jx_reg_lo(j, v->s);
    j_vldf(j, jv_eaf(j, v, 1u << size, 0), size, 1, 1);
    return 1;
}

static unsigned jv_nan_cold(struct jctx *j, struct jv *v)
{
    unsigned k = jv_cold(j, v);
    if (!j->fail) j->cold[k].mx = JCOLD_NAN;
    return k;
}

static void jv_nan128(struct jctx *j, struct jv *v, unsigned vr, int dbl)
{
    if (j_ah(j)) return;
    jw(j, v3(V_FCMEQ | (dbl ? VF_D : 0), 3, vr, vr));
    jw(j, v2(V_UMINV_S, 3, 3));
    jw(j, a_fmov_ws(0, 3));
    jw(j, a_addi(0, AS_ADDS, JZR, 0, 1, 0));
    j_cold_br(j, jv_nan_cold(j, v), CNE);
    j->nzcv = 0;
}

static void jv_nan1(struct jctx *j, struct jv *v, unsigned vr, int dbl)
{
    if (j_ah(j)) return;
    jw(j, a_fcmp(dbl, vr, vr));
    j_cold_br(j, jv_nan_cold(j, v), CVS);
    j->nzcv = 0;
}

static void jv_done(struct jctx *j, struct jv *v)
{
    if (v->k != NOK) j_cold_resume(j, v->k);
}

/* where a packed result goes: a NaN check that may leave it to the interpreter needs the operands kept */
static unsigned jv_to(struct jctx *j, struct jv *v) { return j_ah(j) ? XV(v->d) : 2; }

/* x86 min and max flush the operand they return, which selecting it does not */
static void jv_daz(struct jctx *j, int dbl)
{
    if (!j->gmode) return;
    jw(j, v2(V_FCMEQ0 | (dbl ? VF_D : 0), 3, 2));
    jw(j, v_ushr(dbl ? 3 : 2, 3, 3, 1));
    jw(j, v3(V_BIC, 2, 2, 3));
}

/* the result the last instruction left in v register r becomes all of xmm d */
static void jv_put(struct jctx *j, unsigned d, unsigned r)
{
    if (r != XV(d)) jw(j, a_vmov(XV(d), r));
    jx_put_full(j, d);
}

static void jv_put2(struct jctx *j, unsigned d) { jv_put(j, d, 2); }

/* D = bytes of A by ia, and where ia is 0xff, of B by ib (a tbl and a tbx) */
static void jv_tbl(struct jctx *j, unsigned D, unsigned A, unsigned B, const uint8_t ia[16], const uint8_t ib[16])
{
    uint64_t w[4];
    memcpy(w, ia, 16);
    memcpy(w + 2, ib, 16);
    j_ldlit_q(j, 3, w[0], w[1]);
    if (A == B) {
        jw(j, v3(V_TBL1, D, A, 3));
        return;
    }
    j_ldlit_q(j, 4, w[2], w[3]);
    unsigned t = B == D ? 2 : D;
    jw(j, v3(V_TBL1, t, A, 3));
    jw(j, v3(V_TBL1 | 0x1000u, t, B, 4));
    if (t != D) jw(j, a_vmov(D, t));
}

/* shufps/pshufd-style: lane k of the result is lane idx[k] of src[k], built in v2 unless the lanes allow better */
static void jv_lanes(struct jctx *j, unsigned d, const unsigned srcs[4], const unsigned idx[4])
{
    unsigned D = XV(d);
    int same = srcs[0] == srcs[1] && srcs[1] == srcs[2] && srcs[2] == srcs[3];
    if (same && idx[0] == idx[1] && idx[1] == idx[2] && idx[2] == idx[3]) {
        jw(j, v_dup(2, D, srcs[0], idx[0]));
    } else if (same && idx[0] == 0 && idx[1] == 1 && idx[2] == 2 && idx[3] == 3) {
        if (srcs[0] != D) jw(j, a_vmov(D, srcs[0]));
    } else if (same && idx[0] == 2 && idx[1] == 3 && idx[2] == 0 && idx[3] == 1) {
        jw(j, v_ext(D, srcs[0], srcs[0], 8));
    } else if (same && idx[0] == 1 && idx[1] == 0 && idx[2] == 3 && idx[3] == 2) {
        jw(j, v2(V_REV64 | VSZ_S, D, srcs[0]));
    } else if (idx[0] == 0 && idx[1] == 1 && idx[2] == 0 && idx[3] == 1 && srcs[0] == srcs[1] && srcs[2] == srcs[3]) {
        jw(j, v3(V_ZIP1 | VSZ_D, D, srcs[0], srcs[2]));
    } else if (idx[0] == 2 && idx[1] == 3 && idx[2] == 2 && idx[3] == 3 && srcs[0] == srcs[1] && srcs[2] == srcs[3]) {
        jw(j, v3(V_ZIP2 | VSZ_D, D, srcs[0], srcs[2]));
    } else if (idx[0] == 0 && idx[1] == 2 && idx[2] == 0 && idx[3] == 2 && srcs[0] == srcs[1] && srcs[2] == srcs[3]) {
        jw(j, v3(V_UZP1 | VSZ_S, D, srcs[0], srcs[2]));
    } else if (idx[0] == 1 && idx[1] == 3 && idx[2] == 1 && idx[3] == 3 && srcs[0] == srcs[1] && srcs[2] == srcs[3]) {
        jw(j, v3(V_UZP2 | VSZ_S, D, srcs[0], srcs[2]));
    } else {
        unsigned A = srcs[0], B = A;
        uint8_t ia[16], ib[16];
        for (unsigned k = 0; k < 4; ++k)
            if (srcs[k] != A) B = srcs[k];
        for (unsigned k = 0; k < 16; ++k) {
            uint8_t lane = (uint8_t)(4 * idx[k >> 2] + (k & 3));
            ia[k] = srcs[k >> 2] == A ? lane : 0xff;
            ib[k] = srcs[k >> 2] == A ? 0xff : lane;
        }
        jv_tbl(j, D, A, B, ia, ib);
    }
    jx_put_full(j, d);
}

/* a shift of every lane by the 64-bit count in the low quadword of the source */
static void jv_shift_var(struct jctx *j, unsigned d, unsigned src, unsigned esz, int kind)
{
    unsigned D = XV(d), A = jx_reg(j, d), bits = 8u << esz;
    jw(j, a_fmov_xd(0, src));
    j_mov32(j, 1, bits);
    jw(j, a_addr(1, AS_SUBS, JZR, 0, 1, 0, 0));
    jw(j, a_csel(1, 0, 0, 0, 1, CLO));
    if (kind != 2) jw(j, a_addr(0, AS_SUB, 0, JZR, 0, 0, 0));
    static const uint32_t dupg[4] = {0x4E010C00u, 0x4E020C00u, 0x4E040C00u, 0x4E080C00u};
    jw(j, dupg[esz] | 0u << 5 | 3u);
    jw(j, v3((kind == 1 ? V_SSHL : V_USHL) | esz << 22, D, A, 3));
    jx_put_full(j, d);
    j->nzcv = 0;
}

/* lane shifts by an immediate: kind 0 logical right, 1 arithmetic right, 2 left */
static void jv_shift_imm(struct jctx *j, unsigned d, unsigned esz, int kind, unsigned n)
{
    unsigned D = XV(d), bits = 8u << esz;
    if (!n) return;
    unsigned A = jx_reg(j, d);
    if (n >= bits && kind != 1) {
        jw(j, a_movi0(D));
    } else if (kind == 1) {
        jw(j, v_sshr(esz, D, A, n >= bits ? bits - 1 : n));
    } else if (kind == 0) {
        jw(j, v_ushr(esz, D, A, n));
    } else {
        jw(j, v_shl(esz, D, A, n));
    }
    jx_put_full(j, d);
}

/* cvt(t)ps2dq: x86 gives 0x80000000 for NaN and out-of-range lanes */
static void jv_cvt_ps_dq(struct jctx *j, unsigned d, unsigned src, int trunc_)
{
    if (j->gmode && !trunc_) {
        jw(j, v2(V_FRINTI, 2, src));
        jw(j, v2(V_FCVTZS, 2, 2));
    } else {
        jw(j, v2(trunc_ ? V_FCVTZS : V_FCVTNS, 2, src));
    }
    jw(j, v_movi32(3, 0x4f, 24));
    jw(j, v3(V_FCMGT, 3, 3, src));
    jw(j, v_movi32(4, 0x80, 24));
    jw(j, v3(V_BIF, 2, 4, 3));
    jv_put2(j, d);
}

static int j_vec_fp(struct jctx *j, struct jv *v)
{
    unsigned b = v->op & 0xff, D = XV(v->d), R = jv_to(j, v), A, src;
    int p = v->p, dbl = p == 1 || p == 2, scalar = p >= 2;
    static const uint32_t ops[4] = {V_FADD, V_FMUL, V_FSUB, V_FDIV};
    switch (b) {
    case 0x58: case 0x59: case 0x5c: case 0x5e: {
        if (scalar) return 0;
        uint32_t base = ops[b == 0x58 ? 0 : b == 0x59 ? 1 : b == 0x5c ? 2 : 3] | (dbl ? VF_D : 0);
        j_mxcheck(j);
        jv_cold(j, v);
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        jw(j, v3(base, R, A, src));
        jv_nan128(j, v, 2, dbl);
        jv_put(j, v->d, R);
        jv_done(j, v);
        return 1;
    }
    case 0x5d: case 0x5f: {
        j_mxcheck(j);
        int mx = b == 0x5f;
        if (scalar) {
            src = jv_src_lo(j, v, dbl ? 3 : 2);
            A = jx_reg_lo(j, v->d);
            if (j_ah(j)) {
                jw(j, a_fminmax(dbl, mx, 2, A, src));
            } else {
                jw(j, a_fcmp(dbl, A, src));
                jw(j, a_fcsel(dbl, 2, A, src, mx ? CGT : CMI));
                jv_daz(j, dbl);
            }
            if (dbl) jx_put_d(j, v->d, 2);
            else jx_put_s(j, v->d, 2);
            j->nzcv = 0;
            jv_done(j, v);
            return 1;
        }
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        if (j_ah(j)) {
            jw(j, v3((mx ? V_FMAX : V_FMIN) | (dbl ? VF_D : 0), R, A, src));
        } else {
            if (mx) jw(j, v3(V_FCMGT | (dbl ? VF_D : 0), 2, A, src));
            else jw(j, v3(V_FCMGT | (dbl ? VF_D : 0), 2, src, A));
            jw(j, v3(V_BSL, 2, A, src));
            jv_daz(j, dbl);
        }
        jv_put(j, v->d, R);
        jv_done(j, v);
        return 1;
    }
    case 0x51: {
        j_mxcheck(j);
        jv_cold(j, v);
        if (scalar) {
            src = jv_src_lo(j, v, dbl ? 3 : 2);
            jw(j, a_fsqrt(dbl, 2, src));
            jv_nan1(j, v, 2, dbl);
            if (dbl) jx_put_d(j, v->d, 2);
            else jx_put_s(j, v->d, 2);
            jv_done(j, v);
            return 1;
        }
        src = jv_src(j, v, 1);
        jw(j, v2(V_FSQRT | (dbl ? VF_D : 0), R, src));
        jv_nan128(j, v, 2, dbl);
        jv_put(j, v->d, R);
        jv_done(j, v);
        return 1;
    }
    case 0xc2: {
        unsigned pr = v->imm & 7;
        uint32_t fd = dbl ? VF_D : 0;
        j_mxcheck(j);
        if (scalar) {
            src = jv_src_lo(j, v, dbl ? 3 : 2);
            A = jx_reg_lo(j, v->d);
        } else {
            src = jv_src(j, v, 1);
            A = jx_reg(j, v->d);
        }
        int turn = (pr & 3) != 3 ? pr >= 4 : pr == 3;
        R = scalar || turn ? 2 : D;
        uint32_t q = scalar ? 0x10000000u : 0;
#define CMPV(base, rd, rn, rm) jw(j, q ? a_fcmp_s(base, dbl, rd, rn, rm) : v3((base) | fd, rd, rn, rm))
        switch (pr & 3) {
        case 0: CMPV(V_FCMEQ, R, A, src); break;
        case 1: CMPV(V_FCMGT, R, src, A); break;
        case 2: CMPV(V_FCMGE, R, src, A); break;
        default:
            CMPV(V_FCMEQ, 2, A, A);
            CMPV(V_FCMEQ, 3, src, src);
            jw(j, v3(V_AND, R, 2, 3));
            break;
        }
#undef CMPV
        if (turn) {
            if (!scalar) R = D;
            jw(j, v2(V_NOT, R, 2));
        }
        if (scalar) {
            if (dbl) jx_put_d(j, v->d, 2);
            else jx_put_s(j, v->d, 2);
        } else {
            jv_put(j, v->d, R);
        }
        jv_done(j, v);
        return 1;
    }
    case 0x7c: case 0x7d: {
        if (p != 1 && p != 2) return 0;
        int d64 = p == 1;
        j_mxcheck(j);
        jv_cold(j, v);
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        if (b == 0x7c) {
            jw(j, v3(V_FADDP | (d64 ? VF_D : 0), R, A, src));
        } else {
            jw(j, v3(V_UZP1 | (d64 ? VSZ_D : VSZ_S), 3, A, src));
            jw(j, v3(V_UZP2 | (d64 ? VSZ_D : VSZ_S), 4, A, src));
            jw(j, v3(V_FSUB | (d64 ? VF_D : 0), R, 3, 4));
        }
        jv_nan128(j, v, 2, d64);
        jv_put(j, v->d, R);
        jv_done(j, v);
        return 1;
    }
    case 0xd0: {
        if (p != 1 && p != 2) return 0;
        int d64 = p == 1;
        j_mxcheck(j);
        jv_cold(j, v);
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        if (j_ah(j)) {
            jw(j, v3(V_FADD | (d64 ? VF_D : 0), 2, A, src));
            jw(j, v3(V_FSUB | (d64 ? VF_D : 0), 3, A, src));
            jw(j, v_ins(d64 ? 3 : 2, 2, 0, 3, 0));
            if (!d64) jw(j, v_ins(2, 2, 2, 3, 2));
            jv_put2(j, v->d);
            jv_done(j, v);
            return 1;
        }
        if (d64) {
            jw(j, a_movw(1, A_MOVZ, 0, 0x8000, 3));
            jw(j, a_fmov_dx(3, 0));
        } else {
            jw(j, a_movw(1, A_MOVZ, 0, 0x8000, 1));
            jw(j, 0x4E080C00u | 0u << 5 | 3u);
        }
        jw(j, v3(V_EOR, 3, 3, src));
        jw(j, v3(V_FADD | (d64 ? VF_D : 0), 2, A, 3));
        jv_nan128(j, v, 2, d64);
        jv_put2(j, v->d);
        jv_done(j, v);
        return 1;
    }
    case 0x5a:
        if (p == 0) {
            j_mxcheck(j);
            jv_cold(j, v);
            src = jv_src_lo(j, v, 3);
            jw(j, v2(V_FCVTL, R, src));
            jv_nan128(j, v, 2, 1);
            jv_put(j, v->d, R);
            jv_done(j, v);
            return 1;
        }
        if (p == 1) {
            j_mxcheck(j);
            jv_cold(j, v);
            src = jv_src(j, v, 1);
            jw(j, v2(V_FCVTN, R, src));
            jv_nan128(j, v, 2, 0);
            jv_put(j, v->d, R);
            jv_done(j, v);
            return 1;
        }
        return 0;
    case 0x5b:
        if (p == 2) return 0;
        j_mxcheck(j);
        src = jv_src(j, v, 1);
        if (p == 0) {
            jw(j, v2(V_SCVTF, D, src));
            jx_put_full(j, v->d);
        } else {
            jv_cvt_ps_dq(j, v->d, src, p == 3);
        }
        jv_done(j, v);
        return 1;
    case 0xe6:
        if (p != 3) return 0;
        src = jv_src_lo(j, v, 3);
        jw(j, v_sxtl(2, 2, src));
        jw(j, v2(V_SCVTF | VF_D, D, 2));
        jx_put_full(j, v->d);
        return 1;
    case 0x2a:
        if (p) return 0;
        j_mxcheck(j);
        if (v->mem) {
            j_vldf(j, jv_eaf(j, v, 8, 0), 3, 1, 1);
            src = 1;
        } else {
            if (!j->fxmap) return 0;
            src = jm_use(j, v->s);
            jm_enter(j);
        }
        jw(j, v2(V_SCVTF & ~V_Q, 2, src));
        jx_put_d(j, v->d, 2);
        return 1;
    case 0x2c:
    case 0x2d:
        if (!p) {
            int trunc_ = b == 0x2c;
            unsigned M = 24 + v->d;
            if (!j->fxmap) return 0;
            if (!trunc_) j_mxcheck(j);
            src = jv_src_lo(j, v, 3);
            if (j->gmode && !trunc_) {
                jw(j, v2(V_FRINTI & ~V_Q, M, src));
                jw(j, v2(V_FCVTZS & ~V_Q, M, M));
            } else {
                jw(j, v2((trunc_ ? V_FCVTZS : V_FCVTNS) & ~V_Q, M, src));
            }
            jw(j, v_movi32(3, 0x4f, 24) & ~V_Q);
            jw(j, v3(V_FCMGT & ~V_Q, 3, 3, src));
            jw(j, v_movi32(4, 0x80, 24) & ~V_Q);
            jw(j, v3(V_BIF & ~V_Q, M, 4, 3));
            jm_enter(j);
            jm_put(j, v->d);
            return 1;
        }
        if (b == 0x2c || p < 2) return 0;
        {
        int d64 = p == 2;
        j_mxcheck(j);
        unsigned s = jv_src_lo(j, v, d64 ? 3 : 2);
        if (j->gmode) {
            jw(j, a_frinti(d64, 2, s));
            jw(j, a_fcvtzs64(d64, 0, 2));
        } else {
            jw(j, a_fcvtns64(d64, 0, s));
        }
        jw(j, a_cmp_sxtw(0, 0));
        j_mov32(j, 2, 0x80000000u);
        jw(j, a_csel(0, 0, 0, 0, 2, CEQ));
        jw(j, a_fcmp(d64, s, s));
        jw(j, a_csel(0, 0, JG(v->d), 0, 2, CVC));
        j->nzcv = 0;
        return 1;
    }
    default:
        return 0;
    }
}

/* integer ops on XMM registers (66 prefix), by second opcode byte */
static int j_vec_int(struct jctx *j, struct jv *v)
{
    unsigned b = v->op & 0xff, D = XV(v->d), A, src;
    uint32_t base = 0, sz = 0;
    if (v->op >= 0x200) {
        if (b == 0x00) {
            src = jv_src(j, v, 1);
            A = jx_reg(j, v->d);
            jw(j, v_movi8(3, 0x8f));
            jw(j, v3(V_AND, 3, src, 3));
            jw(j, v3(V_TBL1, D, A, 3));
            jx_put_full(j, v->d);
            jv_done(j, v);
            return 1;
        }
        if (b >= 0x1c && b <= 0x1e) {
            src = jv_src(j, v, 1);
            jw(j, v2(V_ABS | (b - 0x1c) << 22, D, src));
            jx_put_full(j, v->d);
            jv_done(j, v);
            return 1;
        }
        switch (b) {
        case 0x38: base = V_SMIN; sz = VSZ_B; break;
        case 0x39: base = V_SMIN; sz = VSZ_S; break;
        case 0x3a: base = V_UMIN; sz = VSZ_H; break;
        case 0x3b: base = V_UMIN; sz = VSZ_S; break;
        case 0x3c: base = V_SMAX; sz = VSZ_B; break;
        case 0x3d: base = V_SMAX; sz = VSZ_S; break;
        case 0x3e: base = V_UMAX; sz = VSZ_H; break;
        case 0x3f: base = V_UMAX; sz = VSZ_S; break;
        case 0x29: base = V_CMEQ; sz = VSZ_D; break;
        case 0x37: base = V_CMGT; sz = VSZ_D; break;
        case 0x40: base = V_MUL; sz = VSZ_S; break;
        default: break;
        }
        if (base) {
            src = jv_src(j, v, 1);
            A = jx_reg(j, v->d);
            jw(j, v3(base | sz, D, A, src));
            jx_put_full(j, v->d);
            jv_done(j, v);
            return 1;
        }
        switch (b) {
        case 0x2b: {
            src = jv_src(j, v, 1);
            A = jx_reg(j, v->d);
            unsigned R = src == D ? 2 : D;
            jw(j, v2(V_SQXTUN | VSZ_H, R, A));
            jw(j, v2(V_SQXTUN | VSZ_H | V_Q, R, src));
            if (R != D) jw(j, a_vmov(D, R));
            jx_put_full(j, v->d);
            jv_done(j, v);
            return 1;
        }
        case 0x28:
            src = jv_src(j, v, 1);
            A = jx_reg(j, v->d);
            jw(j, v2(V_XTN | VSZ_S, 3, A));
            jw(j, v2(V_XTN | VSZ_S, 4, src));
            jw(j, v3(V_SMULL | VSZ_S, D, 3, 4));
            jx_put_full(j, v->d);
            jv_done(j, v);
            return 1;
        case 0x10: case 0x14: case 0x15: {
            unsigned esz = b == 0x10 ? 0 : b == 0x14 ? 2 : 3;
            src = jv_src(j, v, 1);
            A = jx_reg(j, v->d);
            jw(j, v_sshr(esz, 2, jx_reg(j, 0), 8u << esz));
            jw(j, v3(V_BSL, 2, src, A));
            jv_put2(j, v->d);
            jv_done(j, v);
            return 1;
        }
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25:
        case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: {
            static const uint8_t from[6] = {0, 0, 0, 1, 1, 2}, steps[6] = {1, 2, 3, 1, 2, 1};
            unsigned k = b & 7, e0 = from[k], bytes = 8u >> (steps[k] - 1);
            uint32_t xtl = b < 0x30 ? 0x0F00A400u : 0x2F00A400u;
            if (!v->mem) {
                src = jx_reg_lo(j, v->s);
            } else {
                unsigned ea = jv_ea(j, v);
                if (bytes == 2) {
                    j_ld(j, 1, 1, 0, ea);
                    jw(j, a_fmov_sw(1, 0));
                } else {
                    jw(j, a_vldstr(bytes == 8 ? 3 : 2, 1, 1, JMB, ea));
                }
                src = 1;
            }
            for (unsigned s = 0; s < steps[k]; ++s) {
                jw(j, (xtl | (8u << (e0 + s)) << 16) | (s ? D : src) << 5 | D);
            }
            jx_put_full(j, v->d);
            return 1;
        }
        default:
            return 0;
        }
    }
    switch (b) {
    case 0x60: base = V_ZIP1; sz = VSZ_B; break;
    case 0x61: base = V_ZIP1; sz = VSZ_H; break;
    case 0x62: base = V_ZIP1; sz = VSZ_S; break;
    case 0x6c: base = V_ZIP1; sz = VSZ_D; break;
    case 0x68: base = V_ZIP2; sz = VSZ_B; break;
    case 0x69: base = V_ZIP2; sz = VSZ_H; break;
    case 0x6a: base = V_ZIP2; sz = VSZ_S; break;
    case 0x6d: base = V_ZIP2; sz = VSZ_D; break;
    case 0x64: case 0x65: case 0x66: base = V_CMGT; sz = (b - 0x64) << 22; break;
    case 0x74: case 0x75: case 0x76: base = V_CMEQ; sz = (b - 0x74) << 22; break;
    case 0xd4: base = V_ADD; sz = VSZ_D; break;
    case 0xfc: case 0xfd: case 0xfe: base = V_ADD; sz = (b - 0xfc) << 22; break;
    case 0xf8: case 0xf9: case 0xfa: case 0xfb: base = V_SUB; sz = (b - 0xf8) << 22; break;
    case 0xd8: case 0xd9: base = V_UQSUB; sz = (b - 0xd8) << 22; break;
    case 0xdc: case 0xdd: base = V_UQADD; sz = (b - 0xdc) << 22; break;
    case 0xe8: case 0xe9: base = V_SQSUB; sz = (b - 0xe8) << 22; break;
    case 0xec: case 0xed: base = V_SQADD; sz = (b - 0xec) << 22; break;
    case 0xd5: base = V_MUL; sz = VSZ_H; break;
    case 0xda: base = V_UMIN; sz = VSZ_B; break;
    case 0xde: base = V_UMAX; sz = VSZ_B; break;
    case 0xea: base = V_SMIN; sz = VSZ_H; break;
    case 0xee: base = V_SMAX; sz = VSZ_H; break;
    case 0xe0: base = V_URHADD; sz = VSZ_B; break;
    case 0xe3: base = V_URHADD; sz = VSZ_H; break;
    case 0xdb: base = V_AND; break;
    case 0xeb: base = V_ORR; break;
    case 0xef: base = V_EOR; break;
    case 0xdf: base = V_BIC; break;
    default: break;
    }
    if (base) {
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        if (base == V_BIC) jw(j, v3(V_BIC, D, src, A));
        else jw(j, v3(base | sz, D, A, src));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    }
    switch (b) {
    case 0x63: case 0x67: case 0x6b: {
        uint32_t n = b == 0x67 ? V_SQXTUN : V_SQXTN;
        uint32_t s2 = b == 0x6b ? VSZ_H : VSZ_B;
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        unsigned R = src == D ? 2 : D;
        jw(j, v2(n | s2, R, A));
        jw(j, v2(n | s2 | V_Q, R, src));
        if (R != D) jw(j, a_vmov(D, R));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    }
    case 0xe4: case 0xe5: {
        uint32_t m = b == 0xe4 ? V_UMULL : V_SMULL;
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        jw(j, v3(m | VSZ_H, 3, A, src));
        jw(j, v3(m | VSZ_H | V_Q, 4, A, src));
        jw(j, v3(V_UZP2 | VSZ_H, D, 3, 4));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    }
    case 0xf5:
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        jw(j, v3(V_SMULL | VSZ_H, 3, A, src));
        jw(j, v3(V_SMULL | VSZ_H | V_Q, 4, A, src));
        jw(j, v3(V_ADDP | VSZ_S, D, 3, 4));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    case 0xf4:
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        jw(j, v2(V_XTN | VSZ_S, 3, A));
        jw(j, v2(V_XTN | VSZ_S, 4, src));
        jw(j, v3(V_UMULL | VSZ_S, D, 3, 4));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    case 0xf6:
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        jw(j, v3(V_UABD, D, A, src));
        jw(j, v2(V_UADDLP | VSZ_B, D, D));
        jw(j, v2(V_UADDLP | VSZ_H, D, D));
        jw(j, v2(V_UADDLP | VSZ_S, D, D));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    case 0xd1: case 0xd2: case 0xd3: case 0xe1: case 0xe2: case 0xf1: case 0xf2: case 0xf3: {
        unsigned esz = (b & 15) == 1 ? 1 : (b & 15) == 2 ? 2 : 3;
        int kind = b >= 0xf0 ? 2 : b >= 0xe0 ? 1 : 0;
        src = jv_src(j, v, 1);
        jv_shift_var(j, v->d, src, esz, kind);
        jv_done(j, v);
        return 1;
    }
    default:
        return 0;
    }
}

/* rcp and rsqrt, for operands away from zero, infinity and the denormals. The tables in sse.c hold the quotient for the
   middle of each step of the operand, rounded to 12 bits; dividing gives the same bits. Other operands, and rcp with
   another rounding mode, are left to the interpreter. */
static int jv_approx(struct jctx *j, struct jv *v, int rsqrt)
{
    if (v->p != 0 && v->p != 3) return 0;
    int scalar = v->p == 3;
    unsigned drop = rsqrt ? 12 : 11;
    j_mxcheck(j);
    jv_cold(j, v);
    unsigned src = scalar ? jv_src_lo(j, v, 2) : jv_src(j, v, 1);
    if (!rsqrt && j->gmode) {
        jw(j, a_mrs_fpcr(0));
        jw(j, a_bfm(0, BF_UBFM, 0, 0, 22, 23));
        jw(j, a_addi(0, AS_SUBS, JZR, 0, 0, 0));
        j_cold_br(j, jv_cold(j, v), CNE);
    }
    unsigned low = rsqrt ? 0x00800000u : 0x01000000u, from = src;
    if (!rsqrt) {
        jw(j, v_shl(2, 2, src, 1));
        from = 2;
    }
    if (scalar) {
        jw(j, a_fmov_ws(0, from));
        j_mov32(j, 1, low);
        jw(j, a_addr(0, AS_SUB, 0, 0, 1, 0, 0));
    } else {
        jw(j, v_movi32(3, low >> (rsqrt ? 16 : 24), rsqrt ? 16 : 24));
        jw(j, v3(V_SUB | VSZ_S, 3, from, 3));
        jw(j, 0x6EB0A800u | 3u << 5 | 3u);
        jw(j, a_fmov_ws(0, 3));
    }
    jw(j, a_movw(1, A_MOVZ, 1, rsqrt ? 0x7f00 : 0xfc00, 1));
    jw(j, a_addr(0, AS_SUBS, JZR, 0, 1, 0, 0));
    j_cold_br(j, jv_cold(j, v), CHS);
    j->nzcv = 0;
    jw(j, v_ushr(2, 2, src, drop));
    jw(j, 0x4F001420u | 2u);
    jw(j, v_shl(2, 2, 2, drop));
    if (rsqrt) {
        jw(j, v2(V_FSQRT, 2, 2));
        jw(j, 0x4F03F600u | 3u);
    } else {
        j_mov32(j, 0, 0x3f7fffffu);
        jw(j, 0x4E040C00u | 0u << 5 | 3u);
    }
    jw(j, v3(V_FDIV, 2, 3, 2));
    jw(j, 0x6F352400u | 2u << 5 | 2u);
    if (scalar) {
        jw(j, v_shl(2, 2, 2, 11));
        jx_put_s(j, v->d, 2);
    } else {
        jw(j, v_shl(2, XV(v->d), 2, 11));
        jx_put_full(j, v->d);
    }
    jv_done(j, v);
    return 1;
}

/* maskmovdqu: the selected bytes of d stored at [edi], lowest first */
static int jv_maskmov(struct jctx *j, struct jv *v)
{
    const struct insn *in = &v->u->in;
    if (v->mem || v->p != 1 || !v->from_in || (in->pfx & PFX_67) || in->seg == S_FS || in->seg == S_GS) return 0;
    unsigned D = XV(v->d);
    jx_full(j, v->d);
    unsigned M = jx_reg(j, v->s);
    jx_flush(j, v->d);
    jw(j, v_ushr(0, 2, M, 7));
    jw(j, v_usra(1, 2, 2, 7));
    jw(j, v_usra(2, 2, 2, 14));
    jw(j, v_usra(3, 2, 2, 28));
    jw(j, v_umov(0, 0, 2, 0));
    jw(j, v_umov(0, 1, 2, 8));
    jw(j, a_logr(0, LG_ORR, 0, 0, 0, 1, SH_LSL, 8));
    uint32_t *none = j->p;
    jw(j, a_cbz(0, 0, 0));
    j_mov32(j, 1, 0xffff);
    jw(j, a_addr(0, AS_SUBS, JZR, 0, 1, 0, 0));
    uint32_t *some = j->p;
    jw(j, a_bcond(0, CNE));
    jw(j, a_vldstr(4, 0, D, JMB, JG(R_EDI)));
    uint32_t *done = j->p;
    jw(j, a_b(0));
    *some = a_bcond(jdist(some, j->p), CNE);
    jw(j, a_add_uxtw(17, JMB, JG(R_EDI)));
    uint32_t *loop = j->p;
    jw(j, a_rbit(1, 0));
    jw(j, a_clz(1, 1));
    jw(j, a_addr(1, AS_ADD, 3, JX, 1, 0, 0));
    jw(j, a_ldst(0, 1, 2, 3, XOFS(v->d)));
    jw(j, a_ldstr(0, 0, 2, 17, 1));
    jw(j, a_movw(0, A_MOVZ, 4, 1, 0));
    jw(j, a_shv(0, 0, 4, 4, 1));
    jw(j, a_logr(0, LG_AND, 1, 0, 0, 4, 0, 0));
    jw(j, a_cbz(1, jdist(j->p, loop), 0));
    *none = a_cbz(0, jdist(none, j->p), 0);
    *done = a_b(jdist(done, j->p));
    j->nzcv = 0;
    return 1;
}

static void jx_written(struct jctx *j, unsigned r)
{
    j->xs[r] = jx_has_full(j, r) ? XS_FULL_DIRTY : XS_LO_DIRTY;
}

/* the 0f 3a map: rounds, blends, extracts and inserts */
static int j_vec_3a(struct jctx *j, struct jv *v)
{
    unsigned b = v->op & 0xff, D = XV(v->d), imm = v->imm & 0xff, src, ea, from;
    if (v->p != 1 || !v->from_in) return 0;
    switch (b) {
    case 0x08: case 0x09: case 0x0a: case 0x0b: {
        static const uint32_t vec[5] = {0x4E218800u, 0x4E219800u, 0x4EA18800u, 0x4EA19800u, V_FRINTI};
        static const uint32_t one[5] = {0x1E244000u, 0x1E254000u, 0x1E24C000u, 0x1E25C000u, 0x1E27C000u};
        unsigned mode = (imm & 4) ? (j->gmode ? 4 : 0) : imm & 3;
        uint32_t dbl = (b & 1) ? VF_D : 0;
        j_mxcheck(j);
        if (b <= 0x09) {
            src = jv_src(j, v, 1);
            jw(j, v2(vec[mode] | dbl, D, src));
            jx_put_full(j, v->d);
            jv_done(j, v);
        } else {
            src = jv_src_lo(j, v, dbl ? 3 : 2);
            jw(j, v2(one[mode] | dbl, 2, src));
            if (dbl) jx_put_d(j, v->d, 2);
            else jx_put_s(j, v->d, 2);
        }
        return 1;
    }
    case 0x0c: case 0x0d: case 0x0e: {
        unsigned esz = b == 0x0c ? 2 : b == 0x0d ? 3 : 1, n = 16u >> esz, m = imm & ((1u << n) - 1);
        src = jv_src(j, v, 1);
        jx_full(j, v->d);
        if (m == (1u << n) - 1) {
            jw(j, a_vmov(D, src));
        } else {
            for (unsigned k = 0; k < n; ++k)
                if ((m >> k) & 1) jw(j, v_ins(esz, D, k, src, k));
        }
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    }
    case 0x14: case 0x15: case 0x16: case 0x17: {
        unsigned esz = b == 0x14 ? 0 : b == 0x15 ? 1 : 2, lane = imm & ((16u >> esz) - 1);
        from = (lane << esz) < 8 ? jx_reg_lo(j, v->d) : jx_reg(j, v->d);
        if (v->mem) {
            ea = jv_ea(j, v);
            jw(j, v_umov(esz, 0, from, lane));
            j_st(j, esz, 0, ea);
        } else {
            jw(j, v_umov(esz, JG(v->s), from, lane));
        }
        return 1;
    }
    case 0x20: case 0x22: {
        unsigned esz = b == 0x20 ? 0 : 2, lane = imm & ((16u >> esz) - 1), r = JG(v->s);
        if (v->mem) {
            ea = jv_ea(j, v);
            j_ld(j, esz, 1, 0, ea);
            r = 0;
        }
        if ((lane << esz) < 8) jx_lo(j, v->d);
        else jx_full(j, v->d);
        jw(j, v_ins_gen(esz, D, lane, r));
        jx_written(j, v->d);
        return 1;
    }
    case 0x21: {
        unsigned to = (imm >> 4) & 3, z = imm & 15;
        if (v->mem) {
            ea = jv_ea(j, v);
            j_ld(j, 2, 1, 0, ea);
            jx_full(j, v->d);
            jw(j, v_ins_gen(2, D, to, 0));
        } else {
            from = imm >> 6;
            src = from < 2 ? jx_reg_lo(j, v->s) : jx_reg(j, v->s);
            jx_full(j, v->d);
            jw(j, v_ins(2, D, to, src, from));
        }
        if (z == 15) {
            jw(j, a_movi0(D));
        } else {
            for (unsigned k = 0; k < 4; ++k)
                if ((z >> k) & 1) jw(j, v_ins_gen(2, D, k, JZR));
        }
        jx_put_full(j, v->d);
        return 1;
    }
    default:
        return 0;
    }
}

static int j_mmx(struct jctx *j, struct jv *v);

/* moves, shuffles and the rest of the 0f map */
static int j_vec(struct jctx *j, struct jv *v)
{
    unsigned b = v->op & 0xff, D = XV(v->d), A, src, ea;
    int p = v->p;
    if (v->op >= 0x300) return j_vec_3a(j, v);
    if (p == 0 && ((v->op >= 0x200 && v->op < 0x220) || (b >= 0x60 && b <= 0x7f && b != 0x77 && b != 0x7c && b != 0x7d) ||
                   (b >= 0xd1 && b != 0xd6 && b != 0xf7 && b != 0xff) || b == 0xc4 || b == 0xc5))
        return j_mmx(j, v);
    if (v->op >= 0x200) return p == 1 && j_vec_int(j, v);
    switch (b) {
    case 0x18:
        return 1;
    case 0x0d:
        return v->mem;
    case 0x12:
        if (p == 0 && !v->mem) {
            src = jx_reg(j, v->s);
            if (jx_has_full(j, v->d)) {
                jw(j, v_ins(3, D, 0, src, 1));
                j->xs[v->d] = XS_FULL_DIRTY;
            } else {
                jw(j, v_dup_scalar(3, D, src, 1));
                j->xs[v->d] = XS_LO_DIRTY;
            }
            return 1;
        }
        if (p <= 1) {
            if (!v->mem) return 0;
            struct jea e = jv_eaf(j, v, 8, 0);
            if (jx_has_full(j, v->d)) {
                j_vldf(j, e, 3, 1, 1);
                jw(j, v_ins(3, D, 0, 1, 0));
                j->xs[v->d] = XS_FULL_DIRTY;
            } else {
                j_vldf(j, e, 3, 1, D);
                j->xs[v->d] = XS_LO_DIRTY;
            }
            return 1;
        }
        if (p == 2) {
            src = jv_src_lo(j, v, 3);
            jw(j, v_dup(3, D, src, 0));
            jx_put_full(j, v->d);
            return 1;
        }
        src = jv_src(j, v, 1);
        jw(j, v3(V_TRN1 | VSZ_S, D, src, src));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    case 0x16:
        if (p == 0 && !v->mem) {
            src = jx_reg_lo(j, v->s);
            A = jx_reg_lo(j, v->d);
            jw(j, v3(V_ZIP1 | VSZ_D, D, A, src));
            jx_put_full(j, v->d);
            return 1;
        }
        if (p <= 1) {
            if (!v->mem) return 0;
            j_vldf_ord(j, jv_eaf(j, v, 8, 0), 1, 1);
            A = jx_reg_lo(j, v->d);
            jw(j, v3(V_ZIP1 | VSZ_D, D, A, 1));
            jx_put_full(j, v->d);
            return 1;
        }
        if (p == 3) {
            src = jv_src(j, v, 1);
            jw(j, v3(V_TRN2 | VSZ_S, D, src, src));
            jx_put_full(j, v->d);
            jv_done(j, v);
            return 1;
        }
        return 0;
    case 0x13:
    case 0x17:
        if (!v->mem || p > 1) return 0;
        {
            struct jea e = jv_eaf(j, v, 8, 0);
            if (b == 0x13) {
                j_vldf(j, e, 3, 0, jx_reg_lo(j, v->d));
            } else if (jx_has_full(j, v->d)) {
                jw(j, v_umov(3, 0, jx_reg(j, v->d), 1));
                j_stf(j, e, 3, 0);
            } else {
                jw(j, a_ldst(3, 1, 0, JX, XOFS(v->d) + 8));
                j_stf(j, e, 3, 0);
            }
        }
        return 1;
    case 0x14:
    case 0x15:
        if (p > 1) return 0;
        src = jv_src(j, v, 1);
        A = jx_reg(j, v->d);
        jw(j, v3((b == 0x14 ? V_ZIP1 : V_ZIP2) | (p ? VSZ_D : VSZ_S), D, A, src));
        jx_put_full(j, v->d);
        jv_done(j, v);
        return 1;
    case 0x2b:
    case 0xe7:
        if (!v->mem || (b == 0x2b ? p > 1 : p != 1)) return 0;
        {
            struct jea e = jv_eaf(j, v, 16, 16);
            j_alignf(j, v->u, e);
            j_vldf(j, e, 4, 0, jx_reg(j, v->d));
        }
        jv_done(j, v);
        return 1;
    case 0xf0:
        if (!v->mem || p != 2) return 0;
        ea = jv_ea(j, v);
        jw(j, a_vldstr(4, 1, D, JMB, ea));
        jx_put_full(j, v->d);
        return 1;
    case 0x50:
        if (v->mem || p > 1) return 0;
        src = jx_reg(j, v->s);
        if (p) {
            jw(j, v_umov(3, 0, src, 0));
            jw(j, v_umov(3, 1, src, 1));
            jw(j, a_bfm(1, BF_UBFM, 0, 0, 63, 63));
            jw(j, a_bfm(1, BF_UBFM, 1, 1, 63, 63));
            jw(j, a_logr(0, LG_ORR, 0, JG(v->d), 0, 1, SH_LSL, 1));
        } else {
            jw(j, v_ushr(2, 2, src, 31));
            jw(j, v_usra(3, 2, 2, 31));
            jw(j, v_umov(2, 0, 2, 0));
            jw(j, v_umov(2, 1, 2, 2));
            jw(j, a_logr(0, LG_ORR, 0, JG(v->d), 0, 1, SH_LSL, 2));
        }
        return 1;
    case 0xd7:
        if (v->mem || p != 1) return 0;
        src = jx_reg(j, v->s);
        jw(j, v_ushr(0, 2, src, 7));
        jw(j, v_usra(1, 2, 2, 7));
        jw(j, v_usra(2, 2, 2, 14));
        jw(j, v_usra(3, 2, 2, 28));
        jw(j, v_umov(0, 0, 2, 0));
        jw(j, v_umov(0, 1, 2, 8));
        jw(j, a_logr(0, LG_ORR, 0, JG(v->d), 0, 1, SH_LSL, 8));
        return 1;
    case 0xc4:
        if (p != 1) return 0;
        if (v->mem) {
            ea = jv_ea(j, v);
            j_ld(j, 1, 1, 0, ea);
        } else {
            jw(j, a_mov(0, 0, JG(v->s)));
        }
        jx_full(j, v->d);
        jw(j, v_ins_gen(1, D, v->imm & 7, 0));
        jx_put_full(j, v->d);
        return 1;
    case 0xc5:
        if (v->mem || p != 1) return 0;
        jw(j, v_umov(1, JG(v->d), (v->imm & 7) < 4 ? jx_reg_lo(j, v->s) : jx_reg(j, v->s), v->imm & 7));
        return 1;
    case 0x52:
    case 0x53:
        return jv_approx(j, v, b == 0x52);
    case 0xf7:
        return jv_maskmov(j, v);
    case 0xc3:
        if (!v->mem || p != 0) return 0;
        ea = jv_ea(j, v);
        j_st(j, 2, JG(v->d), ea);
        return 1;
    case 0xc6:
    case 0x70: {
        unsigned imm = v->imm, srcs[4], idx[4];
        if (b == 0xc6 && p > 1) return 0;
        if (b == 0x70 && p == 0) return 0;
        src = jv_src(j, v, 1);
        A = b == 0xc6 ? jx_reg(j, v->d) : src;
        if (b == 0xc6 && p == 1) {
            unsigned i0 = imm & 1, i1 = (imm >> 1) & 1;
            if (i0 == 0 && i1 == 0) jw(j, v3(V_ZIP1 | VSZ_D, D, A, src));
            else if (i0 == 1 && i1 == 1) jw(j, v3(V_ZIP2 | VSZ_D, D, A, src));
            else if (i0 == 1) jw(j, v_ext(D, A, src, 8));
            else if (src != A) jw(j, v_ins(3, D, 1, src, 1));
            jx_put_full(j, v->d);
        } else if (b == 0xc6) {
            for (unsigned k = 0; k < 4; ++k) {
                srcs[k] = k < 2 ? A : src;
                idx[k] = (imm >> (2 * k)) & 3;
            }
            jv_lanes(j, v->d, srcs, idx);
        } else if (p == 1) {
            for (unsigned k = 0; k < 4; ++k) {
                srcs[k] = src;
                idx[k] = (imm >> (2 * k)) & 3;
            }
            jv_lanes(j, v->d, srcs, idx);
        } else {
            unsigned half = p == 3 ? 4 : 0;
            uint8_t ia[16];
            for (unsigned k = 0; k < 16; ++k) ia[k] = (uint8_t)k;
            for (unsigned k = 0; k < 4; ++k) {
                unsigned from = half + ((imm >> (2 * k)) & 3);
                ia[2 * (half + k)] = (uint8_t)(2 * from);
                ia[2 * (half + k) + 1] = (uint8_t)(2 * from + 1);
            }
            jv_tbl(j, D, src, src, ia, ia);
            jx_put_full(j, v->d);
        }
        jv_done(j, v);
        return 1;
    }
    case 0x71: case 0x72: case 0x73: {
        if (v->mem || p != 1 || !v->from_in) return 0;
        unsigned g = v->d, dd = v->s, imm = v->imm & 0xff, DD = XV(dd);
        int kind = g == 2 ? 0 : g == 4 ? 1 : g == 6 ? 2 : -1;
        if (b == 0x71 && kind >= 0) jv_shift_imm(j, dd, 1, kind, imm);
        else if (b == 0x72 && kind >= 0) jv_shift_imm(j, dd, 2, kind, imm);
        else if (b == 0x73 && (g == 2 || g == 6)) jv_shift_imm(j, dd, 3, g == 6 ? 2 : 0, imm);
        else if (b == 0x73 && (g == 3 || g == 7)) {
            if (!imm) return 1;
            A = jx_reg(j, dd);
            if (imm >= 16) {
                jw(j, a_movi0(DD));
            } else {
                jw(j, a_movi0(2));
                if (g == 3) jw(j, v_ext(DD, A, 2, imm));
                else jw(j, v_ext(DD, 2, A, 16 - imm));
            }
            jx_put_full(j, dd);
        } else {
            return 0;
        }
        return 1;
    }
    case 0xae:
        if (p || !v->from_in) return 0;
        if (!v->mem) {
            if (v->d < 5) return 0;
            jw(j, A_DMB_ISH);
            return 1;
        }
        if (v->d == 3) {
            ea = jv_ea(j, v);
            jw(j, a_ldst(2, 1, 0, JX, COFS(mxcsr)));
            j_st(j, 2, 0, ea);
            return 1;
        }
        if (v->d == 7) return 1;
        return 0;
    default:
        break;
    }
    if (b == 0xd6 && p >= 2) {
        if (v->mem || !j->fxmap) return 0;
        if (p == 3) {
            jw(j, a_fmov_dd(D, jm_use(j, v->s)));
            jx_put_full(j, v->d);
            jm_enter(j);
        } else {
            jw(j, a_fmov_dd(24 + v->d, jx_reg_lo(j, v->s)));
            jm_enter(j);
            jm_put(j, v->d);
        }
        return 1;
    }
    if (p == 1 && sse_xmm_int_op(&v->u->in)) return j_vec_int(j, v);
    return j_vec_fp(j, v);
}

/* ---- MMX: mm r is held in v24+r; the x87 tags follow as sse.c sets them ---- */

/* the source operand: an mm register's, or v1 with 64 (or 32) bits of memory */
static unsigned jm_src(struct jctx *j, struct jv *v, int m32)
{
    if (!v->mem) return jm_use(j, v->s);
    j_vldf(j, jv_eaf(j, v, m32 ? 4 : 8, 0), m32 ? 2 : 3, 1, 1);
    return 1;
}

static int j_mmx(struct jctx *j, struct jv *v)
{
    unsigned b = v->op & 0xff, D = 24 + v->d, src;
    uint32_t base = 0, sz = 0;
    struct jea e;
    if (!v->from_in || !j->fxmap) return 0;
    if (v->op >= 0x200) {
        if (b == 0x00) {
            src = jm_src(j, v, 0);
            jm_use(j, v->d);
            jw(j, v_movi8(3, 0x87));
            jw(j, v3(V_AND & ~V_Q, 3, src, 3));
            jw(j, v3(V_TBL1 & ~V_Q, D, D, 3));
        } else if (b >= 0x1c && b <= 0x1e) {
            jw(j, v2((V_ABS & ~V_Q) | (b - 0x1c) << 22, D, jm_src(j, v, 0)));
        } else {
            return 0;
        }
        jm_enter(j);
        jm_put(j, v->d);
        return 1;
    }
    switch (b) {
    case 0x6e:
        if (v->mem) j_vldf(j, jv_eaf(j, v, 4, 0), 2, 1, D);
        else jw(j, a_fmov_sw(D, JG(v->s)));
        jm_enter(j);
        jm_put(j, v->d);
        return 1;
    case 0x7e:
        jm_use(j, v->d);
        if (v->mem) {
            e = jv_eaf(j, v, 4, 0);
            jw(j, a_fmov_ws(0, D));
            j_stf(j, e, 2, 0);
        } else {
            jw(j, a_fmov_ws(JG(v->s), D));
        }
        jm_enter(j);
        return 1;
    case 0x6f:
        if (v->mem) j_vldf(j, jv_eaf(j, v, 8, 0), 3, 1, D);
        else if (v->s != v->d) jw(j, a_fmov_dd(D, jm_use(j, v->s)));
        else jm_use(j, v->d);
        jm_enter(j);
        jm_put(j, v->d);
        return 1;
    case 0x7f:
    case 0xe7:
        if (b == 0xe7 && !v->mem) return 0;
        jm_use(j, v->d);
        if (v->mem) {
            j_vldf(j, jv_eaf(j, v, 8, 0), 3, 0, D);
            jm_enter(j);
        } else {
            if (v->s != v->d) jw(j, a_fmov_dd(24 + v->s, D));
            jm_enter(j);
            jm_put(j, v->s);
        }
        return 1;
    case 0x70: {
        uint64_t t = 0;
        for (unsigned k = 0; k < 8; ++k) t |= (uint64_t)(2 * ((v->imm >> (k & 6)) & 3) + (k & 1)) << (8 * k);
        src = jm_src(j, v, 0);
        j_ldlit_d(j, 3, t);
        jw(j, v3(V_TBL1 & ~V_Q, D, src, 3));
        jm_enter(j);
        jm_put(j, v->d);
        return 1;
    }
    case 0x71: case 0x72: case 0x73: {
        if (v->mem) return 0;
        unsigned g = v->d, r = v->s, n = v->imm & 0xff, esz = b == 0x71 ? 1 : b == 0x72 ? 2 : 3, bits = 8u << esz;
        int kind = g == 2 ? 0 : g == 4 ? 1 : g == 6 ? 2 : -1;
        if (kind < 0 || (b == 0x73 && kind == 1)) return 0;
        D = 24 + r;
        jm_use(j, r);
        if (!n) {
        } else if (n >= bits && kind != 1) {
            jw(j, a_movi0(D));
        } else if (kind == 1) {
            jw(j, v_sshr(esz, D, D, n >= bits ? bits - 1 : n));
        } else if (kind == 0) {
            jw(j, v_ushr(esz, D, D, n));
        } else {
            jw(j, v_shl(esz, D, D, n));
        }
        jm_enter(j);
        jm_put(j, r);
        return 1;
    }
    case 0xc4: {
        unsigned r = JG(v->s);
        if (v->mem) {
            j_ldf(j, jv_eaf(j, v, 2, 0), 1, 1, 0);
            r = 0;
        }
        jm_use(j, v->d);
        jw(j, v_ins_gen(1, D, v->imm & 3, r));
        jm_enter(j);
        jm_put(j, v->d);
        return 1;
    }
    case 0xc5:
        if (v->mem) return 0;
        jw(j, v_umov(1, JG(v->d), jm_use(j, v->s), v->imm & 3));
        jm_enter(j);
        return 1;
    case 0xd7:
        if (v->mem) return 0;
        jw(j, v_ushr(0, 2, jm_use(j, v->s), 7));
        jw(j, v_usra(1, 2, 2, 7));
        jw(j, v_usra(2, 2, 2, 14));
        jw(j, v_usra(3, 2, 2, 28));
        jw(j, v_umov(0, JG(v->d), 2, 0));
        jm_enter(j);
        return 1;
    default:
        break;
    }
    switch (b) {
    case 0x60: base = V_ZIP1; sz = VSZ_B; break;
    case 0x61: base = V_ZIP1; sz = VSZ_H; break;
    case 0x62: base = V_ZIP1; sz = VSZ_S; break;
    case 0x68: base = V_ZIP2; sz = VSZ_B; break;
    case 0x69: base = V_ZIP2; sz = VSZ_H; break;
    case 0x6a: base = V_ZIP2; sz = VSZ_S; break;
    case 0x64: case 0x65: case 0x66: base = V_CMGT; sz = (b - 0x64) << 22; break;
    case 0x74: case 0x75: case 0x76: base = V_CMEQ; sz = (b - 0x74) << 22; break;
    case 0xd4: base = V_ADD | V_Q; sz = VSZ_D; break;
    case 0xfb: base = V_SUB | V_Q; sz = VSZ_D; break;
    case 0xfc: case 0xfd: case 0xfe: base = V_ADD; sz = (b - 0xfc) << 22; break;
    case 0xf8: case 0xf9: case 0xfa: base = V_SUB; sz = (b - 0xf8) << 22; break;
    case 0xd8: case 0xd9: base = V_UQSUB; sz = (b - 0xd8) << 22; break;
    case 0xdc: case 0xdd: base = V_UQADD; sz = (b - 0xdc) << 22; break;
    case 0xe8: case 0xe9: base = V_SQSUB; sz = (b - 0xe8) << 22; break;
    case 0xec: case 0xed: base = V_SQADD; sz = (b - 0xec) << 22; break;
    case 0xd5: base = V_MUL; sz = VSZ_H; break;
    case 0xda: base = V_UMIN; sz = VSZ_B; break;
    case 0xde: base = V_UMAX; sz = VSZ_B; break;
    case 0xea: base = V_SMIN; sz = VSZ_H; break;
    case 0xee: base = V_SMAX; sz = VSZ_H; break;
    case 0xe0: base = V_URHADD; sz = VSZ_B; break;
    case 0xe3: base = V_URHADD; sz = VSZ_H; break;
    case 0xdb: base = V_AND; break;
    case 0xeb: base = V_ORR; break;
    case 0xef: base = V_EOR; break;
    case 0xdf: base = V_BIC; break;
    case 0x63: case 0x67: case 0x6b: case 0xe4: case 0xe5: case 0xf5: case 0xf4: case 0xf6:
    case 0xd1: case 0xd2: case 0xd3: case 0xe1: case 0xe2: case 0xf1: case 0xf2: case 0xf3:
        break;
    default:
        return 0;
    }
    if (!v->mem && v->s == v->d && (base == V_EOR || base == V_SUB || base == (V_SUB | V_Q))) {
        jw(j, a_movi0(D));
        jm_enter(j);
        jm_put(j, v->d);
        return 1;
    }
    src = jm_src(j, v, b >= 0x60 && b <= 0x62);
    jm_use(j, v->d);
    if (base) {
        uint32_t q = (base & V_Q) && sz == VSZ_D ? V_Q : 0;
        if (base == V_BIC) jw(j, v3(V_BIC & ~V_Q, D, src, D));
        else jw(j, v3((base & ~V_Q) | q | sz, D, D, src));
    } else {
        switch (b) {
        case 0x63: case 0x67: case 0x6b:
            jw(j, v3(V_ZIP1 | VSZ_D, 2, D, src));
            jw(j, v2((b == 0x67 ? V_SQXTUN : V_SQXTN) | (b == 0x6b ? VSZ_H : VSZ_B), D, 2));
            break;
        case 0xe4: case 0xe5:
            jw(j, v3((b == 0xe4 ? V_UMULL : V_SMULL) | VSZ_H, 3, D, src));
            jw(j, v3(V_UZP2 | VSZ_H, D, 3, 3));
            break;
        case 0xf5:
            jw(j, v3(V_SMULL | VSZ_H, 3, D, src));
            jw(j, v3(V_ADDP | VSZ_S, D, 3, 3));
            break;
        case 0xf4:
            jw(j, v3(V_UMULL | VSZ_S, D, D, src));
            break;
        case 0xf6:
            jw(j, v3(V_UABD & ~V_Q, 2, D, src));
            jw(j, v2(0x2E303800u, D, 2));
            break;
        default: {
            unsigned esz = (b & 15) == 1 ? 1 : (b & 15) == 2 ? 2 : 3, bits = 8u << esz;
            int kind = b >= 0xf0 ? 2 : b >= 0xe0 ? 1 : 0;
            static const uint32_t dupg[4] = {0x4E010C00u, 0x4E020C00u, 0x4E040C00u, 0x4E080C00u};
            jw(j, a_fmov_xd(0, src));
            j_mov32(j, 1, bits);
            jw(j, a_addr(1, AS_SUBS, JZR, 0, 1, 0, 0));
            jw(j, a_csel(1, 0, 0, 0, 1, CLO));
            if (kind != 2) jw(j, a_addr(0, AS_SUB, 0, JZR, 0, 0, 0));
            jw(j, dupg[esz] | 3u);
            jw(j, v3((kind == 1 ? V_SSHL : V_USHL) | esz << 22, D, D, 3));
            j->nzcv = 0;
            break;
        }
        }
    }
    jm_enter(j);
    jm_put(j, v->d);
    return 1;
}

/* the specialised packed uops and op_sse, as a jv */
static const struct { sse_vop f; uint16_t op; } *jv_vops;
static unsigned jv_nvops;

static void jv_init(void)
{
    static struct { sse_vop f; uint16_t op; } table[512];
    unsigned n = 0;
    for (unsigned map = 1; map <= 2; ++map) {
        for (unsigned b = 0; b < 256; ++b) {
            struct insn in;
            memset(&in, 0, sizeof(in));
            in.op = (uint16_t)(map << 8 | b);
            in.pfx = PFX_66;
            sse_vop f = sse_xmm_int_op(&in);
            if (f && n < 512) {
                table[n].f = f;
                table[n].op = in.op;
                n++;
            }
        }
    }
    jv_vops = (void *)table;
    jv_nvops = n;
}

static int j_vuop(struct jctx *j, const struct uop *u, uop_fn *fn, const struct jdesc *d)
{
    struct jv v;
    v.u = u;
    v.fn = fn;
    v.k = NOK;
    v.d = u->d;
    v.s = u->s;
    v.imm = u->imm;
    if (d->kind == K_VSSE) {
        const struct insn *in = &u->in;
        if (in->pfx & PFX_LOCK) return 0;
        v.op = in->op;
        v.p = (in->pfx & PFX_F3) ? 3 : (in->pfx & PFX_F2) ? 2 : (in->pfx & PFX_66) ? 1 : 0;
        v.mem = in->mod != 3;
        v.from_in = 1;
        v.d = in->reg;
        v.s = in->rm;
        v.imm = in->imm & 0xff;
        if (in->op == 0x177 && !(in->pfx & (PFX_66 | PFX_F2 | PFX_F3))) {
            if (j->fx.tags != FX_KNOWN) {
                jw(j, a_movw(0, A_MOVZ, 0, 0xff, 0));
                jw(j, a_ldst(0, 0, 0, JX, FOFS(empty)));
                j->fx.ftags = 0;
            }
            j->fx.empty = 0xff;
            return 1;
        }
        if (!in->has_modrm) return 0;
        if (v.mem && (in->seg == S_FS || in->seg == S_GS)) return 0;
        return j_vec(j, &v);
    }
    v.from_in = 0;
    v.mem = d->c;
    if (d->kind == K_VINT) {
        v.op = 0;
        for (unsigned k = 0; k < jv_nvops; ++k)
            if (jv_vops[k].f == u->vx.fn) v.op = jv_vops[k].op;
        if (!v.op) return 0;
        v.p = 1;
        return j_vec_int(j, &v);
    }
    v.op = 0x100 | d->a;
    v.p = d->b;
    return j_vec(j, &v);
}
