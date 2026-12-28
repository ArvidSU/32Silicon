/* x87 arithmetic, compares, integer conversions and constants for the arm64 translator.
   jit_arm64.h includes this file. Values are x87.c's doubles; anything x87.c would round, flag or
   replace (NaN results, division by zero, empty or full stack slots, out-of-range integers) runs the
   handler instead. */

static const uint64_t jit_fconst[7][4] = {
    {0x3ff0000000000000, 0x3ff0000000000000, 0x3ff0000000000000, 0x3ff0000000000000},
    {0x400a934f0979a371, 0x400a934f0979a371, 0x400a934f0979a372, 0x400a934f0979a371},
    {0x3ff71547652b82fe, 0x3ff71547652b82fe, 0x3ff71547652b82ff, 0x3ff71547652b82fe},
    {0x400921fb54442d18, 0x400921fb54442d18, 0x400921fb54442d19, 0x400921fb54442d18},
    {0x3fd34413509f79ff, 0x3fd34413509f79fe, 0x3fd34413509f79ff, 0x3fd34413509f79fe},
    {0x3fe62e42fefa39ef, 0x3fe62e42fefa39ef, 0x3fe62e42fefa39f0, 0x3fe62e42fefa39ef},
    {0, 0, 0, 0},
};

static inline uint32_t a_frint(unsigned rmode, unsigned rd, unsigned rn) { return 0x1E644000u | rmode << 15 | rn << 5 | rd; }
enum { FR_N = 0, FR_P = 1, FR_M = 2, FR_Z = 3 };
static inline uint32_t a_fcmp0(unsigned rn) { return 0x1E602008u | rn << 5; }
static inline uint32_t a_scvtf_x(unsigned rd, unsigned rn) { return 0x9E620000u | rn << 5 | rd; }
static inline uint32_t a_fcvtzs_xd(unsigned rd, unsigned rn) { return 0x9E780000u | rn << 5 | rd; }
static inline uint32_t a_vldstr_s(unsigned vsz, int load, unsigned rt, unsigned rn, unsigned rm)
{
    return a_vldstr(vsz, load, rt, rn, rm) | 0x1000u;
}

/* the thread has a control word at translation that rounds toward zero, which only jit_fx.h does */
static int j_fchop(const struct jctx *j) { return j->t->jit_rz && (j->fx_cw & 0xe00) == 0xe00; }

/* The arithmetic fast paths need round-to-nearest, with double or extended precision or, when that is what the thread
   has at translation, with single; or rounding toward zero. The block tests the control word once, like MXCSR; when it
   does not hold, the rest of the block runs on the interpreter. */
static void j_fcwcheck(struct jctx *j)
{
    j->fsingle = !(j->fx_cw & 0x300);
    if (j->fcw_ok) return;
    j->fcw_used = 1;
    unsigned k = j_cold(j, &j->b->uops[j->uop_index], NULL, 3);
    uint32_t enc = 0;
    jw(j, a_ldst(1, 1, 0, JX, FOFS(cw)));
    bitmask_enc(j->fsingle ? 0xf00 : 0xe00, 0, &enc);
    jw(j, a_logi(0, LG_AND, 0, 0, enc));
    jw(j, a_addi(0, AS_SUBS, JZR, 0, j->fsingle ? 0 : j_fchop(j) ? 0xe00 : 0x200, 0));
    j_cold_br(j, k, CNE);
    j->nzcv = 0;
    j->fcw_ok = 1;
}

/* w1 = top, w2 = empty, x5 = &st[0]; the slow path unless st(i) holds a value for every bit i of mask */
static void j_fst_need(struct jctx *j, unsigned k, unsigned mask)
{
    jw(j, a_ldst(0, 1, 1, JX, FOFS(top)));
    jw(j, a_ldst(0, 1, 2, JX, FOFS(empty)));
    jw(j, a_logr(0, LG_ORR, 0, 6, 2, 2, SH_LSL, 8));
    jw(j, a_shv(0, 1, 6, 6, 1));
    j_mov32(j, 7, mask);
    jw(j, a_logr(0, LG_ANDS, 0, JZR, 6, 7, 0, 0));
    j_cold_br(j, k, CNE);
    j->nzcv = 0;
    jw(j, a_addi(1, AS_ADD, 5, JX, FOFS(st), 0));
}

/* w(rd) = the physical register of st(i), from w1 = top */
static unsigned j_fphys(struct jctx *j, unsigned rd, unsigned i)
{
    if (!i) return 1;
    uint32_t enc = 0;
    bitmask_enc(7, 0, &enc);
    jw(j, a_addi(0, AS_ADD, rd, 1, i, 0));
    jw(j, a_logi(0, LG_AND, rd, rd, enc));
    return rd;
}

/* d(rd) = a op b with x87.c's numbering: 0 add, 1 mul, 4 a-b, 5 b-a, 6 a/b, 7 b/a */
/* The end of an operation with its result in d(r): NaN results take the slow path, and with single precision the value
   is rounded to 24 bits as x87.c does it. So do ties, which the bits the double lost decide, and subnormal doubles. */
static void j_fround(struct jctx *j, unsigned k, unsigned r)
{
    if (!j->fsingle) {
        jw(j, a_fcmp(1, r, r));
        j_cold_br(j, k, CVS);
        j->nzcv = 0;
        return;
    }
    uint32_t enc = 0;
    jw(j, 0x1E260000u | r << 5);
    bitmask_enc(0x10000000, 0, &enc);
    jw(j, a_logi(0, LG_EOR, 0, 0, enc));
    bitmask_enc(0x1fffffff, 0, &enc);
    jw(j, a_logi(0, LG_AND, 0, 0, enc));
    jw(j, a_fabs_d(1, r));
    jw(j, 0x2F02E400u | 2u);
    jw(j, a_fcmp0(r));
    jw(j, 0x1E600400u | 2u << 16 | CNE << 12 | 1u << 5);
    jw(j, a_ccmpi(0, 0, 0, 4, CGE));
    j_cold_br(j, k, CEQ);
    jw(j, 0x7F632400u | r << 5 | r);
    jw(j, 0x5F5D5400u | r << 5 | r);
    j->nzcv = 0;
}

static void j_farith(struct jctx *j, unsigned k, unsigned op, unsigned rd, unsigned a, unsigned b)
{
    switch (op) {
    case 0: jw(j, a_farith(1, 2, rd, a, b)); break;
    case 1: jw(j, a_farith(1, 0, rd, a, b)); break;
    case 4: jw(j, a_farith(1, 3, rd, a, b)); break;
    case 5: jw(j, a_farith(1, 3, rd, b, a)); break;
    case 6:
        jw(j, a_fcmp0(b));
        j_cold_br(j, k, CEQ);
        jw(j, a_farith(1, 1, rd, a, b));
        break;
    default:
        jw(j, a_fcmp0(a));
        j_cold_br(j, k, CEQ);
        jw(j, a_farith(1, 1, rd, b, a));
        break;
    }
    j_fround(j, k, rd);
}

/* the memory operand of an x87 arithmetic or compare form, as a double in d17 */
static void j_fmem_operand(struct jctx *j, unsigned op, unsigned ea)
{
    switch (op) {
    case 0xd8:
        jw(j, a_vldstr(2, 1, 17, JMB, ea));
        jw(j, a_fcvt(1, 17, 17));
        break;
    case 0xdc:
        jw(j, a_vldstr(3, 1, 17, JMB, ea));
        break;
    case 0xda:
        j_ld(j, 2, 1, 0, ea);
        jw(j, a_scvtf(1, 17, 0));
        break;
    default:
        j_ld(j, 1, 2, 0, ea);
        jw(j, a_scvtf(1, 17, 0));
        break;
    }
}

/* the condition codes of compare(): C0 for less, C3 for equal; unordered values take the slow path */
static void j_fcc(struct jctx *j, unsigned k)
{
    j_cold_br(j, k, CVS);
    jw(j, a_csel(0, 1, 6, JZR, JZR, CPL));
    jw(j, a_csel(0, 1, 7, JZR, JZR, CNE));
    jw(j, a_ldst(1, 1, 4, JX, FOFS(sw)));
    j_mov32(j, 8, X87_C0 | X87_C1 | X87_C2 | X87_C3);
    jw(j, a_logr(0, LG_AND, 1, 4, 4, 8, 0, 0));
    jw(j, a_logr(0, LG_ORR, 0, 4, 4, 6, SH_LSL, 8));
    jw(j, a_logr(0, LG_ORR, 0, 4, 4, 7, SH_LSL, 14));
    jw(j, a_ldst(1, 0, 4, JX, FOFS(sw)));
    j->nzcv = 0;
}

/* fist, fistp and fisttp: st(0) rounded (or chopped) to bytes, stored at ea */
static void j_fist(struct jctx *j, unsigned k, unsigned ea, unsigned bytes, int chop, int popit)
{
    j_fst_need(j, k, 1);
    jw(j, a_vldstr_s(3, 1, 16, 5, 1));
    if (chop) {
        jw(j, a_frint(FR_Z, 17, 16));
    } else {
        jw(j, a_ldst(1, 1, 4, JX, FOFS(cw)));
        jw(j, a_bfm(0, BF_UBFM, 4, 4, 10, 11));
        jw(j, a_frint(FR_N, 17, 16));
        jw(j, a_frint(FR_M, 18, 16));
        jw(j, a_frint(FR_P, 19, 16));
        jw(j, a_frint(FR_Z, 20, 16));
        jw(j, a_addi(0, AS_SUBS, JZR, 4, 1, 0));
        jw(j, a_fcsel(1, 17, 18, 17, CEQ));
        jw(j, a_addi(0, AS_SUBS, JZR, 4, 2, 0));
        jw(j, a_fcsel(1, 17, 19, 17, CEQ));
        jw(j, a_addi(0, AS_SUBS, JZR, 4, 3, 0));
        jw(j, a_fcsel(1, 17, 20, 17, CEQ));
    }
    double lim = bytes == 2 ? 32768.0 : bytes == 4 ? 2147483648.0 : 9007199254740992.0, neg = -lim;
    uint64_t bits;
    memcpy(&bits, &neg, 8);
    j_ldlit(j, 6, bits);
    jw(j, a_fmov_dx(18, 6));
    jw(j, a_fcmp(1, 17, 18));
    j_cold_br(j, k, bytes == 8 ? CLE : CLT);
    jw(j, a_fabs_d(18, 18));
    jw(j, a_fcmp(1, 17, 18));
    j_cold_br(j, k, CGE);
    jw(j, a_fcvtzs_xd(0, 17));
    jw(j, a_fabs_d(18, 17));
    jw(j, a_fabs_d(19, 16));
    jw(j, a_fcmp(1, 18, 19));
    jw(j, a_csel(0, 1, 6, JZR, JZR, CLE));
    j_st(j, bytes == 2 ? 1 : bytes == 4 ? 2 : 3, 0, ea);
    jw(j, a_ldst(1, 1, 4, JX, FOFS(sw)));
    jw(j, a_bfm(0, BF_BFM, 4, 6, 23, 0));
    jw(j, a_ldst(1, 0, 4, JX, FOFS(sw)));
    if (popit) j_fpu_pop(j);
    j->nzcv = 0;
}

/* the status word as fnstsw stores it, in w0 */
static void j_fstatus(struct jctx *j)
{
    uint32_t enc = 0;
    jw(j, a_ldst(1, 1, 0, JX, FOFS(sw)));
    jw(j, a_ldst(1, 1, 1, JX, FOFS(cw)));
    jw(j, a_ldst(0, 1, 2, JX, FOFS(top)));
    jw(j, a_logr(0, LG_AND, 1, 3, 0, 1, 0, 0));
    bitmask_enc(0x3f, 0, &enc);
    jw(j, a_logi(0, LG_ANDS, JZR, 3, enc));
    jw(j, a_csel(0, 1, 3, JZR, JZR, CEQ));
    j_mov32(j, 4, 0x3800u | 0x80u | 0x8000u);
    jw(j, a_logr(0, LG_AND, 1, 0, 0, 4, 0, 0));
    jw(j, a_logr(0, LG_ORR, 0, 0, 0, 3, SH_LSL, 7));
    jw(j, a_logr(0, LG_ORR, 0, 0, 0, 3, SH_LSL, 15));
    jw(j, a_logr(0, LG_ORR, 0, 0, 0, 2, SH_LSL, 11));
    j->nzcv = 0;
}

static int j_x87_more(struct jctx *j, const struct uop *u, uop_fn *fn)
{
    const struct insn *in = &u->in;
    unsigned op = in->op, reg = in->reg, rm = in->rm, ea = 0, k;
    int mem = in->mod != 3;
    j->nzcv = 0;
    if (mem) {
        if (in->seg == S_FS || in->seg == S_GS) return 0;
        if ((op == 0xd8 || op == 0xdc || op == 0xda || op == 0xde)) {
            int cmp = reg == 2 || reg == 3;
            if (!cmp && j_fchop(j)) return 0;
            if (!cmp) j_fcwcheck(j);
            k = j_cold(j, u, fn, 0);
            ea = j_ea_insn(j, in);
            j_fmem_operand(j, op, ea);
            j_fst_need(j, k, 1);
            jw(j, a_vldstr_s(3, 1, 16, 5, 1));
            if (cmp) {
                jw(j, a_fcmp(1, 16, 17));
                j_fcc(j, k);
                if (reg == 3) j_fpu_pop(j);
            } else {
                j_farith(j, k, reg, 18, 16, 17);
                jw(j, a_vldstr_s(3, 0, 18, 5, 1));
                j_fpu_clear_c1(j);
            }
            j_cold_resume(j, k);
            return 1;
        }
        int bytes = 0, chop = 0, popit = 0;
        if (op == 0xdb && reg >= 1 && reg <= 3) bytes = 4, chop = reg == 1, popit = reg != 2;
        else if (op == 0xdf && reg >= 1 && reg <= 3) bytes = 2, chop = reg == 1, popit = reg != 2;
        else if (op == 0xdf && reg == 7) bytes = 8, popit = 1;
        else if (op == 0xdd && reg == 1) bytes = 8, chop = 1, popit = 1;
        if (bytes) {
            k = j_cold(j, u, fn, 0);
            ea = j_ea_insn(j, in);
            j_fist(j, k, ea, (unsigned)bytes, chop, popit);
            j_cold_resume(j, k);
            return 1;
        }
        if (op == 0xdf && (reg == 0 || reg == 5)) {
            k = j_cold(j, u, fn, 0);
            ea = j_ea_insn(j, in);
            if (reg == 0) {
                j_ld(j, 1, 2, 0, ea);
                jw(j, a_scvtf(1, 6, 0));
            } else {
                j_ld(j, 3, 1, 0, ea);
                jw(j, a_bfm(1, BF_SBFM, 6, 0, 53, 63));
                jw(j, a_addi(1, AS_ADD, 6, 6, 1, 0));
                jw(j, a_addi(1, AS_SUBS, JZR, 6, 1, 0));
                j_cold_br(j, k, CHI);
                jw(j, a_scvtf_x(6, 0));
            }
            jw(j, a_fmov_xd(0, 6));
            j_fpu_load(j);
            j_fpu_push(j, k);
            j_fpu_clear_c1(j);
            j->nzcv = 0;
            j_cold_resume(j, k);
            return 1;
        }
        if (op == 0xd9 && reg == 5) {
            ea = j_ea_insn(j, in);
            j_ld(j, 1, 1, 0, ea);
            j_mov32(j, 1, 0x1f3f);
            jw(j, a_logr(0, LG_AND, 0, 0, 0, 1, 0, 0));
            uint32_t enc = 0;
            bitmask_enc(0x40, 0, &enc);
            jw(j, a_logi(0, LG_ORR, 0, 0, enc));
            jw(j, a_ldst(1, 0, 0, JX, FOFS(cw)));
            j->fcw_ok = 0;
            return 1;
        }
        if (op == 0xd9 && reg == 7) {
            ea = j_ea_insn(j, in);
            jw(j, a_ldst(1, 1, 0, JX, FOFS(cw)));
            j_st(j, 1, 0, ea);
            return 1;
        }
        if (op == 0xdd && reg == 7) {
            ea = j_ea_insn(j, in);
            j_fstatus(j);
            j_st(j, 1, 0, ea);
            return 1;
        }
        return 0;
    }
    if (op == 0xd8 || op == 0xdc || op == 0xde) {
        int cmp = reg == 2 || reg == 3;
        unsigned pops = op == 0xde ? 1 : 0, dst = op == 0xd8 ? 0 : rm;
        if (cmp) {
            if (op == 0xde && reg == 3 && rm != 1) return 0;
            pops = op == 0xde ? (reg == 3 ? 2 : 1) : reg == 3;
        } else {
            if (j_fchop(j)) return 0;
            j_fcwcheck(j);
        }
        k = j_cold(j, u, fn, 0);
        j_fst_need(j, k, 1u | 1u << rm);
        jw(j, a_vldstr_s(3, 1, 16, 5, 1));
        unsigned pr = j_fphys(j, 3, rm);
        jw(j, a_vldstr_s(3, 1, 17, 5, pr));
        if (cmp) {
            jw(j, a_fcmp(1, 16, 17));
            j_fcc(j, k);
        } else {
            j_farith(j, k, reg, 18, 16, 17);
            jw(j, a_vldstr_s(3, 0, 18, 5, dst ? pr : 1));
            j_fpu_clear_c1(j);
        }
        while (pops--) j_fpu_pop(j);
        j_cold_resume(j, k);
        return 1;
    }
    if ((op == 0xdd && (reg == 4 || reg == 5)) || (op == 0xda && reg == 5 && rm == 1)) {
        unsigned pops = op == 0xda ? 2 : reg == 5;
        k = j_cold(j, u, fn, 0);
        j_fst_need(j, k, 1u | 1u << rm);
        jw(j, a_vldstr_s(3, 1, 16, 5, 1));
        jw(j, a_vldstr_s(3, 1, 17, 5, j_fphys(j, 3, rm)));
        jw(j, a_fcmp(1, 16, 17));
        j_fcc(j, k);
        while (pops--) j_fpu_pop(j);
        j_cold_resume(j, k);
        return 1;
    }
    if ((op == 0xdb || op == 0xdf) && (reg == 5 || reg == 6)) {
        k = j_cold(j, u, fn, 0);
        j_fst_need(j, k, 1u | 1u << rm);
        jw(j, a_vldstr_s(3, 1, 16, 5, 1));
        jw(j, a_vldstr_s(3, 1, 17, 5, j_fphys(j, 3, rm)));
        jw(j, a_fcmp(1, 16, 17));
        j_cold_br(j, k, CVS);
        j_fpu_clear_c1(j);
        if (op == 0xdf) j_fpu_pop(j);
        j_comis_flags(j);
        j_cold_resume(j, k);
        j->cold[k].fix = 1;
        j->fk = FK_FCMP;
        j->nzcv = 1;
        return 1;
    }
    if (op == 0xdf && reg == 4 && rm == 0) {
        j_fstatus(j);
        jw(j, a_bfm(0, BF_BFM, JG(R_EAX), 0, 0, 15));
        return 1;
    }
    if (op == 0xdb && reg == 4 && (rm == 2 || rm == 3)) {
        if (rm == 3) {
            j_mov32(j, 0, 0xff00u);
            jw(j, a_ldst(1, 0, 0, JX, FOFS(top)));
            j_mov32(j, 0, 0x037f);
            jw(j, a_ldst(1, 0, 0, JX, FOFS(cw)));
            jw(j, a_ldst(1, 0, JZR, JX, FOFS(sw)));
            j->fcw_ok = 0;
        } else {
            jw(j, a_ldst(1, 1, 0, JX, FOFS(sw)));
            j_mov32(j, 1, 0x4700);
            jw(j, a_logr(0, LG_AND, 0, 0, 0, 1, 0, 0));
            jw(j, a_ldst(1, 0, 0, JX, FOFS(sw)));
        }
        return 1;
    }
    if (op != 0xd9) return 0;
    if (reg == 4 && (rm == 0 || rm == 1 || rm == 4)) {
        k = j_cold(j, u, fn, 0);
        j_fst_need(j, k, 1);
        if (rm == 4) {
            jw(j, a_vldstr_s(3, 1, 16, 5, 1));
            jw(j, a_fcmp0(16));
            j_fcc(j, k);
        } else {
            uint32_t enc = 0;
            bitmask_enc(rm == 0 ? UINT64_C(1) << 63 : ~(UINT64_C(1) << 63), 1, &enc);
            jw(j, a_ldstr_s(3, 1, 0, 5, 1));
            jw(j, a_logi(1, rm == 0 ? LG_EOR : LG_AND, 0, 0, enc));
            jw(j, a_ldstr_s(3, 0, 0, 5, 1));
            j_fpu_clear_c1(j);
        }
        j_cold_resume(j, k);
        return 1;
    }
    if (reg == 7 && rm == 2) {
        if (j_fchop(j)) return 0;
        j_fcwcheck(j);
        k = j_cold(j, u, fn, 0);
        j_fst_need(j, k, 1);
        jw(j, a_vldstr_s(3, 1, 16, 5, 1));
        jw(j, a_fsqrt(1, 18, 16));
        j_fround(j, k, 18);
        jw(j, a_vldstr_s(3, 0, 18, 5, 1));
        j_fpu_clear_c1(j);
        j->nzcv = 0;
        j_cold_resume(j, k);
        return 1;
    }
    if (reg == 5 && rm < 7) {
        k = j_cold(j, u, fn, 0);
        jw(j, a_ldst(1, 1, 4, JX, FOFS(cw)));
        jw(j, a_bfm(0, BF_UBFM, 4, 4, 10, 11));
        j_ldlit(j, 6, (uint64_t)(uintptr_t)jit_fconst[rm]);
        jw(j, a_ldstr_s(3, 1, 0, 6, 4));
        j_fpu_load(j);
        j_fpu_push(j, k);
        j_fpu_clear_c1(j);
        j->nzcv = 0;
        j_cold_resume(j, k);
        return 1;
    }
    return 0;
}
