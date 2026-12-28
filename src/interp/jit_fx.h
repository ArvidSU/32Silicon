/* The x87 stack and the mm registers in host registers, for the arm64 translator. jit_arm64.h includes this file.

   Inside a block, x87 slots are held in v16-v23 and v5-v7 (every result gets a register of its own, so slots may share
   one and a slow path still finds its operands) and mm r in v24+r. The top of the stack and the tags are compile-time
   constants: the first x87 instruction of a block compares them with what they were when the block was translated.
   Memory is brought up to date before exits, handlers and slow paths; the pc map does it for faults. */

#define MMX_MARK UINT64_C(0xfffdeadc0de5ab1e)

#define MOFS(r) (COFS(mm) + 8u * (unsigned)(r))

static inline uint32_t a_facgt_d(unsigned rd, unsigned rn, unsigned rm) { return 0x7EE0EC00u | rm << 16 | rn << 5 | rd; }
static inline uint32_t a_fneg_d(unsigned rd, unsigned rn) { return 0x1E614000u | rn << 5 | rd; }

static void j_ldlit_d(struct jctx *j, unsigned vt, uint64_t value)
{
    j_ldlit(j, 0, value);
    if (!j->fail) {
        j->lfix[j->nlfix - 1].adr = 3;
        j->p[-1] = 0x5C000000u | vt;
    }
}

static unsigned fx_ph(const struct jfx *f, unsigned i) { return (f->top + i) & 7u; }
static int fx_full(const struct jfx *f, unsigned i) { return !(f->empty >> fx_ph(f, i) & 1); }

static uint32_t fx_busy(const struct jfx *f)
{
    uint32_t busy = f->c1 >= C1_F32 ? 1u << f->c1reg : 0;
    for (unsigned p = 0; p < 8; ++p) busy |= 1u << f->reg[p];
    return busy;
}

/* a host register for a new value of slot p */
static unsigned fx_alloc(struct jctx *j, unsigned p)
{
    static const uint8_t pool[11] = {16, 17, 18, 19, 20, 21, 22, 23, 5, 6, 7};
    uint32_t busy = fx_busy(&j->fx);
    if (!(busy >> (16 + p) & 1)) return 16 + p;
    for (unsigned k = 0; k < sizeof(pool); ++k)
        if (!(busy >> pool[k] & 1)) return pool[k];
    j->fail = 1;
    return 16;
}

static void fx_store_mark(struct jctx *j, unsigned r, int *lit)
{
    if (!*lit) j_ldlit(j, 17, MMX_MARK);
    *lit = 1;
    jw(j, a_ldst(3, 0, 17, JX, FOFS(st) + 8u * r));
}

/* the register that holds slot p */
static unsigned fx_slot(struct jctx *j, unsigned p)
{
    struct jfx *f = &j->fx;
    if (!f->reg[p]) {
        int lit = 0;
        if (f->marks >> p & 1) {
            fx_store_mark(j, p, &lit);
            f->marks &= (uint8_t)~(1u << p);
            f->fmark |= (uint8_t)(1u << p);
        }
        unsigned r = fx_alloc(j, p);
        jw(j, a_vldst(3, 1, r, JX, FOFS(st) + 8u * p));
        f->reg[p] = (uint8_t)r;
        f->dirty &= (uint8_t)~(1u << p);
        f->quiet &= (uint8_t)~(1u << p);
    }
    return f->reg[p];
}

static unsigned fx_st(struct jctx *j, unsigned i) { return fx_slot(j, fx_ph(&j->fx, i)); }

static void fx_set(struct jctx *j, unsigned p, unsigned r, int quiet)
{
    struct jfx *f = &j->fx;
    uint8_t bit = (uint8_t)(1u << p);
    f->reg[p] = (uint8_t)r;
    f->dirty |= bit;
    f->quiet = quiet ? f->quiet | bit : f->quiet & (uint8_t)~bit;
    f->marks &= (uint8_t)~bit;
    f->fmark &= (uint8_t)~bit;
}

/* C1 becomes 0; the status word is written when something may look at it */
static void fx_c1_zero(struct jctx *j)
{
    if (j->fx.c1 != C1_ZERO) j->fx.c1 = C1_CLEAR;
}

/* C1 becomes whether rounding register r (to single, or to an integer in mode rc) gives a larger magnitude */
static void fx_c1_round(struct jctx *j, unsigned kind, unsigned r)
{
    j->fx_c1set = 1;
    j->fx.c1 = (uint8_t)kind;
    j->fx.c1reg = (uint8_t)r;
}

static void fx_sync_c1(struct jctx *j)
{
    struct jfx *f = &j->fx;
    unsigned r = f->c1reg, from = JZR;
    if (f->c1 == C1_FILE || f->c1 == C1_ZERO) return;
    if (f->c1 >= C1_F32) {
        if (f->c1 == C1_F32) {
            jw(j, a_fcvt(0, 0, r));
            jw(j, a_fcvt(1, 0, 0));
        } else {
            static const uint32_t frint[4] = {0x1E644000u, 0x1E654000u, 0x1E64C000u, 0x1E65C000u};
            jw(j, frint[f->c1 - C1_ROUND] | r << 5);
        }
        jw(j, a_facgt_d(0, 0, r));
        jw(j, a_fmov_xd(16, 0));
        from = 16;
    }
    jw(j, a_ldst(1, 1, 17, JX, FOFS(sw)));
    /* it mostly is zero, and a store would make every block wait for the one before it */
    if (f->c1 == C1_CLEAR) jw(j, a_tbz(0, 9, 12, 17));
    jw(j, a_bfm(0, BF_BFM, 17, from, 23, 0));
    jw(j, a_ldst(1, 0, 17, JX, FOFS(sw)));
    f->c1 = f->c1 == C1_CLEAR ? C1_ZERO : C1_FILE;
}

static void fx_store_tags(struct jctx *j, unsigned top, unsigned empty)
{
    if (top | empty) j_mov32(j, 17, top | empty << 8);
    jw(j, a_ldst(1, 0, top | empty ? 17 : JZR, JX, FOFS(top)));
}

/* memory brought up to date; what is held stays held. Changes neither NZCV nor any register but x16, x17 and v0. */
static void fx_sync(struct jctx *j)
{
    struct jfx *f = &j->fx;
    int lit = 0;
    if (!j->fxmap) return;
    fx_sync_c1(j);
    for (unsigned p = 0; p < 8; ++p) {
        if (f->marks >> p & 1) fx_store_mark(j, p, &lit);
        if (f->dirty >> p & 1) jw(j, a_vldst(3, 0, f->reg[p], JX, FOFS(st) + 8u * p));
        if (f->mmd >> p & 1) jw(j, a_vldst(3, 0, 24 + p, JX, MOFS(p)));
    }
    f->fmark |= f->marks;
    f->marks = f->dirty = f->mmd = 0;
    if (f->tags == FX_KNOWN && (!f->ftags || f->ftop != f->top || f->fempty != f->empty)) {
        fx_store_tags(j, f->top, f->empty);
        f->ftags = 1;
        f->ftop = f->top;
        f->fempty = f->empty;
    }
}

/* whether fx_sync has something to do */
static int fx_pending(const struct jfx *f)
{
    return (f->c1 != C1_FILE && f->c1 != C1_ZERO) || f->marks || f->dirty || f->mmd ||
           (f->tags == FX_KNOWN && (!f->ftags || f->ftop != f->top || f->fempty != f->empty));
}

static void fx_drop(struct jctx *j)
{
    struct jfx *f = &j->fx;
    memset(f->reg, 0, sizeof(f->reg));
    f->mm = f->quiet = 0;
}

static void fx_see(struct ithread *t)
{
    t->fx_seen.top = t->cpu.fpu.top & 7;
    t->fx_seen.empty = t->cpu.fpu.empty;
    t->fx_seen.cw = t->cpu.fpu.cw;
}

/* the start of a block that has x87 or MMX instructions, when m is given */
static void fx_begin(struct jctx *j, struct jfxmap *m, unsigned cap, int ask)
{
    struct jfx *f = &j->fx;
    memset(f, 0, sizeof(*f));
    j->fxmap = m;
    j->fxmap_cap = cap;
    j->fx_cw = j->t->fx_seen.cw;
    j->fx_cwset = j->fx_c1set = j->fx_calls = j->fx_asked = 0;
    if (m) {
        m->entry = j->t->fx_seen;
        m->n = 0;
        f->tags = ask ? FX_ASK : FX_GUESS;
        f->top = m->entry.top;
        f->empty = m->entry.empty;
    }
    j->fx_first = *f;
}

/* the rest of the block handles x87 state through memory */
static void fx_leave(struct jctx *j)
{
    fx_sync(j);
    fx_drop(j);
    j->fx.tags = FX_ASK;
    j->fx.ftags = j->fx.cwk = j->fx.fmark = 0;
    j->fx.c1 = C1_FILE;
}

static void fx_load_held(struct jctx *j, const struct jfx *f)
{
    uint32_t done = 1;
    for (unsigned p = 0; p < 8; ++p) {
        if (f->reg[p] && !(done >> f->reg[p] & 1)) jw(j, a_vldst(3, 1, f->reg[p], JX, FOFS(st) + 8u * p));
        done |= 1u << f->reg[p];
        if (f->mm >> p & 1) jw(j, a_vldst(3, 1, 24 + p, JX, MOFS(p)));
    }
    if (f->c1 >= C1_F32 && !(done >> f->c1reg & 1)) jw(j, a_vldst(3, 1, f->c1reg, JX, OFS(fx_tmp)));
}

/* around a C call on one path that touches no x87 state: values only in registers survive it */
static void fx_keep_before(struct jctx *j)
{
    const struct jfx *f = &j->fx;
    if (!j->fxmap) return;
    for (unsigned p = 0; p < 8; ++p) {
        if (f->dirty >> p & 1) jw(j, a_vldst(3, 0, f->reg[p], JX, FOFS(st) + 8u * p));
        if (f->mmd >> p & 1) jw(j, a_vldst(3, 0, 24 + p, JX, MOFS(p)));
    }
    if (f->c1 >= C1_F32) jw(j, a_vldst(3, 0, f->c1reg, JX, OFS(fx_tmp)));
}

static void fx_keep_after(struct jctx *j)
{
    if (j->fxmap) fx_load_held(j, &j->fx);
}

/* what an x87 instruction does to the top of the stack and the tags; 0 when that cannot be told */
static int fx_model(const struct insn *in, struct jfx *f)
{
    enum { NONE, PUSH, POP, POP2, ST0, STRM, STRMPOP, ST1POP, ST0PUSH, XCH, FREE, FREEPOP, INC, DEC, INIT, ASK };
    static const uint8_t mem[8][8] = {
        {ST0, ST0, NONE, POP, ST0, ST0, ST0, ST0}, {PUSH, ASK, NONE, POP, ASK, NONE, NONE, NONE},
        {ST0, ST0, NONE, POP, ST0, ST0, ST0, ST0}, {PUSH, POP, NONE, POP, ASK, PUSH, ASK, POP},
        {ST0, ST0, NONE, POP, ST0, ST0, ST0, ST0}, {PUSH, POP, NONE, POP, ASK, ASK, INIT, NONE},
        {ST0, ST0, NONE, POP, ST0, ST0, ST0, ST0}, {PUSH, POP, NONE, POP, PUSH, PUSH, POP, POP},
    };
    static const uint8_t reg[8][8] = {
        {ST0, ST0, NONE, POP, ST0, ST0, ST0, ST0}, {PUSH, XCH, NONE, STRMPOP, NONE, PUSH, ASK, ASK},
        {ST0, ST0, ST0, ST0, ASK, POP2, ASK, ASK}, {ST0, ST0, ST0, ST0, NONE, NONE, NONE, ASK},
        {STRM, STRM, NONE, POP, STRM, STRM, STRM, STRM}, {FREE, XCH, STRM, STRMPOP, NONE, POP, ASK, ASK},
        {STRMPOP, STRMPOP, POP, POP2, STRMPOP, STRMPOP, STRMPOP, STRMPOP}, {FREEPOP, XCH, STRMPOP, STRMPOP, NONE, POP, POP, ASK},
    };
    static const uint8_t d9f[16] = {ST0, ST1POP, ST0PUSH, ST1POP, ST0PUSH, ST0, DEC, INC, ST0, ST1POP, ST0, ST0PUSH, ST0, ST0, ST0, ST0};
    unsigned k = in->op & 7u, g = in->reg, rm = in->rm;
    unsigned what = in->mod != 3 ? mem[k][g] : k == 1 && g >= 6 ? d9f[(g & 1) * 8 + rm] : reg[k][g];
    if (in->mod == 3 && k == 1 && g == 4 && rm < 2) what = ST0;
    if (in->mod == 3 && k == 3 && g == 4 && rm == 3) what = INIT;
    if (what == ASK) return 0;
#define FX_FILL(i) (f->empty &= (uint8_t)~(1u << fx_ph(f, i)))
    switch (what) {
    case ST0: FX_FILL(0); break;
    case STRM: case STRMPOP: FX_FILL(rm); break;
    case ST1POP: FX_FILL(1); break;
    case ST0PUSH: FX_FILL(0); break;
    case XCH: FX_FILL(0); FX_FILL(rm); break;
    case FREE: case FREEPOP: f->empty |= (uint8_t)(1u << fx_ph(f, rm)); break;
    case INC: f->top = (f->top + 1) & 7; break;
    case DEC: f->top = (f->top - 1) & 7; break;
    case INIT: f->top = 0; f->empty = 0xff; break;
    default: break;
    }
    for (unsigned n = what == POP2 ? 2 : what == POP || what == STRMPOP || what == ST1POP || what == FREEPOP; n; --n) {
        f->empty |= (uint8_t)(1u << f->top);
        f->top = (f->top + 1) & 7;
    }
    if (what == PUSH || what == ST0PUSH) {
        f->top = (f->top - 1) & 7;
        FX_FILL(0);
    }
#undef FX_FILL
    return 1;
}

static int fx_is_mmx(const struct insn *in)
{
    unsigned b = in->op & 0xff;
    if (in->op == 0x1d6) return (in->pfx & (PFX_F2 | PFX_F3)) != 0;
    if (in->pfx & PFX_66) return (in->op == 0x12a && in->mod == 3) || in->op == 0x12c || in->op == 0x12d;
    if (in->pfx & (PFX_F2 | PFX_F3)) return 0;
    if ((in->op >> 8) == 1)
        return (b >= 0x60 && b <= 0x7f && b != 0x7c && b != 0x7d) || (b >= 0xd1 && b != 0xff) || b == 0xc4 || b == 0xc5 ||
               b == 0x2c || b == 0x2d || (b == 0x2a && in->mod == 3);
    return in->op == 0x30f || ((in->op >> 8) == 2 && (b < 0x10 || (b >= 0x1c && b <= 0x1e)));
}

/* after the handler of the instruction at eip ran */
static void fx_called(struct jctx *j, uint32_t eip)
{
    struct jfx *f = &j->fx;
    struct insn in;
    if (!j->fxmap) return;
    fx_drop(j);
    if (!gmem_is_mapped(eip, 16) || interp_decode(eip, &in) <= 0) {
        fx_leave(j);
        return;
    }
    int x87 = in.op >= 0xd8 && in.op <= 0xdf;
    if (x87 ? !fx_model(&in, f) : in.op == 0x1ae) {
        fx_leave(j);
        return;
    }
    if (x87) {
        if (f->tags == FX_KNOWN) f->tags = FX_GUESS;
        j->fx_calls = 1;
        if (in.mod != 3 ? in.op == 0xd9 && in.reg >= 4 && in.reg != 7 : in.op == 0xdb && in.reg == 4 && in.rm == 3) f->cwk = 0;
        if (in.op == 0xdd && in.mod != 3 && in.reg == 6) f->cwk = 0;
        f->ftags = f->fmark = 0;
        f->c1 = C1_FILE;
    } else if (in.op == 0x177) {
        f->empty = 0xff;
        f->ftags = 0;
    } else if (fx_is_mmx(&in)) {
        f->tags = FX_GUESS;
        f->top = f->empty = f->ftags = f->fmark = 0;
        j->fx_calls = 1;
    } else if (f->c1 != C1_ZERO) {
        f->c1 = C1_FILE;
    }
}

/* whether an instruction from here on, before the control word may change, depends on it */
static int fx_wants_cw(const struct jctx *j)
{
    for (unsigned k = j->uop_index; k < j->b->nuop; ++k) {
        const struct uop *u = &j->b->uops[k];
        if ((k ? u->fn : j->b->first) != op_x87) continue;
        const struct insn *in = &u->in;
        unsigned op = in->op, g = in->reg, rm = in->rm;
        if (in->mod != 3) {
            if (op == 0xd9 && (g == 4 || g == 5)) return 0;
            if (op == 0xdd && (g == 4 || g == 6)) return 0;
            if (!(op & 1) && g != 2 && g != 3) return 1;
            if (op == 0xd9 && (g == 2 || g == 3)) return 1;
            if ((op == 0xdb || op == 0xdf) && (g == 2 || g == 3 || (op == 0xdf && g == 7))) return 1;
        } else {
            if (op == 0xdb && g == 4 && rm == 3) return 0;
            if ((op == 0xd8 || op == 0xdc || op == 0xde) && g != 2 && g != 3) return 1;
            if (op == 0xd9 && ((g == 5 && rm >= 1 && rm <= 5) || (g == 7 && (rm == 2 || rm == 4)))) return 1;
        }
    }
    return 0;
}

/* The top of the stack and the tags compared with what they are expected to be, and with them the control word when the
   block needs it; on a mismatch the rest of the block runs on the interpreter. */
static int fx_know(struct jctx *j, unsigned why)
{
    struct jfx *f = &j->fx;
    if (f->tags == FX_KNOWN) return 1;
    if (f->tags == FX_ASK) return 0;
    int wide = !f->cwk && !j->fx_cwset && fx_wants_cw(j);
    unsigned k = j_cold(j, &j->b->uops[j->uop_index], NULL, 3);
    if (j->fail) return 1;
    j->cold[k].mx = (uint8_t)why;
    j->fx_asked = 1;
    jw(j, a_ldst(wide ? 2 : 1, 1, 0, JX, FOFS(top)));
    j_mov32(j, 1, f->top | (uint32_t)f->empty << 8 | (wide ? (uint32_t)j->fx_cw << 16 : 0));
    jw(j, a_addr(0, AS_SUBS, JZR, 0, 1, 0, 0));
    j_cold_br(j, k, CNE);
    j->nzcv = 0;
    f->tags = FX_KNOWN;
    f->ftags = 1;
    f->ftop = f->top;
    f->fempty = f->empty;
    if (wide) {
        f->cwk = 1;
        f->cw = j->fx_cw;
    }
    return 1;
}

/* The control word as it is known, or as the thread had it at translation, rounds toward zero with double or extended
   precision; FPCR does that. */
static int fx_chops(uint32_t cw) { return (cw & 0xe00) == 0xe00; }

/* whether a block has x87 instructions that round to double or single */
static int fx_rounds(const struct block *b)
{
    for (unsigned k = 0; k < b->nuop; ++k) {
        if ((k ? b->uops[k].fn : b->first) != op_x87) continue;
        const struct insn *in = &b->uops[k].in;
        unsigned op = in->op, g = in->reg;
        if ((!(op & 1) && (in->mod != 3 || op != 0xda) && g != 2 && g != 3) || (op == 0xd9 && in->mod != 3 && (g == 2 || g == 3)) ||
            (op == 0xd9 && in->mod == 3 && g == 7 && in->rm == 2)) return 1;
    }
    return 0;
}

static void j_fpx(struct jctx *j)
{
    if (j->t->jit_rz && fx_chops(j->fx.cwk ? j->fx.cw : j->fx_cw)) j_fprz(j);
    else j_fpz_x87(j, 16);
}

/* Round to nearest, or toward zero in double or extended precision, as the arithmetic fast paths need: FPCR is set for
   it, and fsingle for single precision. */
static int fx_near(struct jctx *j)
{
    struct jfx *f = &j->fx;
    if (!f->cwk) {
        j->fcw_ok = 0;
        j_fcwcheck(j);
        f->cwk = 2;
        f->cw = j->fsingle ? 0x007f : j_fchop(j) ? 0x0e7f : 0x027f;
    }
    j_fpx(j);
    j->fsingle = !(f->cw & 0xf00);
    return j->fsingle || (f->cw & 0xe00) == 0x200 || j->fps == JFP_RZ;
}

static void fx_nan_check(struct jctx *j, unsigned k, unsigned r)
{
    jw(j, a_fcmp(1, r, r));
    j_cold_br(j, k, CVS);
    j->nzcv = 0;
}

/* the rounding control as one of a_frint's modes, or -1 when it is not known */
static int fx_rc(const struct jfx *f)
{
    return f->cwk ? (int)(f->cw >> 10 & 3) : -1;
}

/* st(0) as an integer of `bytes`, stored at the operand */
static int fx_fist(struct jctx *j, const struct uop *u, uop_fn *fn, unsigned bytes, int chop)
{
    static const uint32_t cvt[4] = {0x9E600000u, 0x9E700000u, 0x9E680000u, 0x9E780000u};
    struct jfx *f = &j->fx;
    int rc = chop ? 3 : fx_rc(f);
    /* a slow path would have to leave C1 as the rounding in a register gives it, which an out-of-range value does not */
    int leave = bytes != 8 && rc >= 0 && rc != 3;
    unsigned k = j_cold(j, u, leave ? NULL : fn, leave ? 3 : 0), v = fx_st(j, 0);
    j->nzcv = 0;
    if (bytes == 8) {
        jw(j, a_fabs_d(1, v));
        j_ldlit_d(j, 2, UINT64_C(0x4340000000000000));
        jw(j, a_fcmp(1, 1, 2));
        j_cold_br(j, k, CPL);
    } else {
        fx_nan_check(j, k, v);
    }
    if (rc >= 0) {
        jw(j, cvt[rc] | v << 5);
    } else {
        jw(j, a_ldst(1, 1, 4, JX, FOFS(cw)));
        jw(j, a_bfm(0, BF_UBFM, 4, 4, 10, 11));
        jw(j, a_addi(0, AS_SUB, 3, 4, 1, 0));
        jw(j, a_addi(0, AS_SUBS, JZR, 3, 2, 0));
        j_cold_br(j, k, CLO);
        jw(j, cvt[0] | v << 5);
        jw(j, cvt[3] | v << 5 | 3u);
        jw(j, a_addi(0, AS_SUBS, JZR, 4, 3, 0));
        jw(j, a_csel(1, 0, 0, 3, 0, CEQ));
    }
    if (bytes != 8) {
        jw(j, bytes == 4 ? 0xEB20C01Fu : 0xEB20A01Fu);
        j_cold_br(j, k, CNE);
    }
    struct jea e = j_eaf_insn(j, &u->in, bytes, 0);
    j_stf(j, e, bytes == 2 ? 1 : bytes == 4 ? 2 : 3, 0);
    if (rc == 3) {
        fx_c1_zero(j);
    } else if (rc >= 0) {
        fx_c1_round(j, C1_ROUND + (unsigned)rc, v);
    } else {
        jw(j, a_scvtf_x(0, 0));
        jw(j, a_facgt_d(0, 0, v));
        jw(j, a_fmov_xd(0, 0));
        jw(j, a_ldst(1, 1, 4, JX, FOFS(sw)));
        jw(j, a_bfm(0, BF_BFM, 4, 0, 23, 0));
        jw(j, a_ldst(1, 0, 4, JX, FOFS(sw)));
        j->fx_c1set = 1;
        f->c1 = C1_FILE;
    }
    return (int)k;
}

/* the condition codes of a compare of d(a) with d(b) in the status word */
static void fx_fcom(struct jctx *j, unsigned k)
{
    j_fcc(j, k);
    j->fx.c1 = C1_ZERO;
}

static void fx_status(struct jctx *j)
{
    struct jfx *f = &j->fx;
    uint32_t enc = 0;
    fx_sync_c1(j);
    jw(j, a_ldst(1, 1, 0, JX, FOFS(sw)));
    if (f->cwk != 1 || (f->cw & 0x3f) != 0x3f) {
        jw(j, a_ldst(1, 1, 1, JX, FOFS(cw)));
        jw(j, a_logr(0, LG_AND, 1, 3, 0, 1, 0, 0));
        bitmask_enc(0x3f, 0, &enc);
        jw(j, a_logi(0, LG_ANDS, JZR, 3, enc));
        jw(j, a_csel(0, 1, 3, JZR, JZR, CEQ));
        j->nzcv = 0;
    }
    j_mov32(j, 4, 0x3800u | 0x80u | 0x8000u);
    jw(j, a_logr(0, LG_AND, 1, 0, 0, 4, 0, 0));
    if (f->cwk != 1 || (f->cw & 0x3f) != 0x3f) {
        jw(j, a_logr(0, LG_ORR, 0, 0, 0, 3, SH_LSL, 7));
        jw(j, a_logr(0, LG_ORR, 0, 0, 0, 3, SH_LSL, 15));
    }
    if (f->top) {
        j_mov32(j, 4, (uint32_t)f->top << 11);
        jw(j, a_logr(0, LG_ORR, 0, 0, 0, 4, 0, 0));
    }
}

/* a op b into a new register of slot p, with x87.c's numbering of op */
static unsigned fx_arith(struct jctx *j, unsigned k, unsigned op, unsigned p, unsigned a, unsigned b)
{
    unsigned r = fx_alloc(j, p);
    j_farith(j, k, op, r, a, b);
    return r;
}

/* An x87 instruction with the stack in host registers: 1 when it is translated, 0 for its handler, -1 to translate it
   (and the rest of the block) with the stack in memory. */
static int fx_x87(struct jctx *j, const struct uop *u, uop_fn *fn)
{
    struct jfx *f = &j->fx, next;
    const struct insn *in = &u->in;
    unsigned op = in->op, g = in->reg, rm = in->rm, k, a, b, r, p;
    int mem = in->mod != 3;
    struct jea e;
    if (!j->fxmap) return -1;
    if (mem && op == 0xd9 && g == 5) {
        e.reg = j_ea_insn(j, in);
        j_ld(j, 1, 1, 0, e.reg);
        j_mov32(j, 1, 0x1f3f);
        jw(j, a_logr(0, LG_AND, 0, 0, 0, 1, 0, 0));
        uint32_t enc = 0;
        bitmask_enc(0x40, 0, &enc);
        jw(j, a_logi(0, LG_ORR, 0, 0, enc));
        jw(j, a_ldst(1, 0, 0, JX, FOFS(cw)));
        f->cwk = 0;
        j->fx_cwset = 1;
        j->fcw_ok = 0;
        return 1;
    }
    if (!fx_know(j, j->fx_calls ? JCOLD_FXMID : JCOLD_FX)) return -1;
    next = *f;
    if (!fx_model(in, &next)) return 0;
    if (mem) {
        int push = next.top == ((f->top - 1) & 7);
        if (push ? fx_full(f, 7) : !fx_full(f, 0) && !(op == 0xd9 && g == 7) && !(op == 0xdd && g == 7)) return 0;
        if (!(op & 1)) {
            int cmp = g == 2 || g == 3;
            j_fpx(j);
            if (!cmp && !fx_near(j)) return 0;
            k = j_cold(j, u, fn, 0);
            if (op == 0xd8 || op == 0xdc) {
                e = j_eaf_insn(j, in, op == 0xd8 ? 4 : 8, 0);
                j_vldf(j, e, op == 0xd8 ? 2 : 3, 1, 1);
                if (op == 0xd8) jw(j, a_fcvt(1, 1, 1));
            } else {
                e = j_eaf_insn(j, in, op == 0xda ? 4 : 2, 0);
                j_ldf(j, e, op == 0xda ? 2 : 1, op == 0xda ? 1 : 2, 0);
                jw(j, a_scvtf(1, 1, 0));
            }
            a = fx_st(j, 0);
            p = f->top;
            if (cmp) {
                jw(j, a_fcmp(1, a, 1));
                fx_fcom(j, k);
            } else {
                r = fx_arith(j, k, g, p, a, 1);
                fx_set(j, p, r, 1);
                fx_c1_zero(j);
            }
            goto done;
        }
        p = next.top;
        if (g == 0) {
            k = j_cold(j, u, fn, 0);
            if (op == 0xd9) j_fpx(j);
            r = fx_alloc(j, p);
            if (op == 0xdd || op == 0xd9) {
                e = j_eaf_insn(j, in, op == 0xdd ? 8 : 4, 0);
                if (op == 0xdd) j_vldf_ord(j, e, 1, r);
                else j_vldf(j, e, 2, 1, r);
                if (op == 0xd9) jw(j, a_fcvt(1, r, r));
                fx_nan_check(j, k, r);
            } else {
                e = j_eaf_insn(j, in, op == 0xdb ? 4 : 2, 0);
                j_ldf(j, e, op == 0xdb ? 2 : 1, op == 0xdb ? 1 : 2, 0);
                jw(j, a_scvtf(1, r, 0));
            }
            fx_set(j, p, r, 1);
            fx_c1_zero(j);
            goto done;
        }
        if (op == 0xdf && g == 5) {
            k = j_cold(j, u, fn, 0);
            e = j_eaf_insn(j, in, 8, 0);
            j_ldf(j, e, 3, 1, 0);
            jw(j, a_bfm(1, BF_SBFM, 4, 0, 53, 63));
            jw(j, a_addi(1, AS_ADD, 4, 4, 1, 0));
            jw(j, a_addi(1, AS_SUBS, JZR, 4, 1, 0));
            j_cold_br(j, k, CHI);
            j->nzcv = 0;
            r = fx_alloc(j, p);
            jw(j, a_scvtf_x(r, 0));
            fx_set(j, p, r, 1);
            fx_c1_zero(j);
            goto done;
        }
        p = f->top;
        if ((op == 0xdd || op == 0xd9) && (g == 2 || g == 3)) {
            if (op == 0xd9 && !fx_near(j)) return 0;
            k = j_cold(j, u, fn, 0);
            a = fx_st(j, 0);
            if (!(f->quiet >> p & 1)) fx_nan_check(j, k, a);
            e = j_eaf_insn(j, in, op == 0xdd ? 8 : 4, 0);
            if (op == 0xdd) {
                j_vldf_ord(j, e, 0, a);
                fx_c1_zero(j);
            } else {
                jw(j, a_fcvt(0, 1, a));
                j_vldf(j, e, 2, 0, 1);
                if (j->fps == JFP_RZ) fx_c1_zero(j);
                else fx_c1_round(j, C1_F32, a);
            }
            goto done;
        }
        if ((op == 0xdb && g >= 1 && g <= 3) || (op == 0xdf && ((g >= 1 && g <= 3) || g == 7)) || (op == 0xdd && g == 1)) {
            j_fpx(j);
            k = (unsigned)fx_fist(j, u, fn, op == 0xdb ? 4 : op == 0xdf && g != 7 ? 2 : 8, g == 1);
            goto done;
        }
        if (op == 0xd9 && g == 7) {
            if (f->cwk == 1) j_mov32(j, 0, f->cw);
            else jw(j, a_ldst(1, 1, 0, JX, FOFS(cw)));
            j_stf(j, j_eaf_insn(j, in, 2, 0), 1, 0);
            return 1;
        }
        if (op == 0xdd && g == 7) {
            fx_status(j);
            j_stf(j, j_eaf_insn(j, in, 2, 0), 1, 0);
            return 1;
        }
        return 0;
    }
    if (op == 0xdf && g == 4) {
        if (rm) return 0;
        fx_status(j);
        jw(j, a_bfm(0, BF_BFM, JG(R_EAX), 0, 0, 15));
        return 1;
    }
    if (op == 0xdb && g == 4) {
        if (rm != 2 && rm != 3) return 0;
        if (rm == 2) {
            fx_sync_c1(j);
            jw(j, a_ldst(1, 1, 0, JX, FOFS(sw)));
            j_mov32(j, 1, 0x4700);
            jw(j, a_logr(0, LG_AND, 0, 0, 0, 1, 0, 0));
            jw(j, a_ldst(1, 0, 0, JX, FOFS(sw)));
            return 1;
        }
        j_mov32(j, 0, 0x037f);
        jw(j, a_ldst(1, 0, 0, JX, FOFS(cw)));
        jw(j, a_ldst(1, 0, JZR, JX, FOFS(sw)));
        next.cwk = 1;
        next.cw = 0x037f;
        next.c1 = C1_ZERO;
        *f = next;
        j->fcw_ok = 0;
        j->fx_cwset = 1;
        return 1;
    }
    if (op == 0xdd && g == 0) {
        *f = next;
        return 1;
    }
    if (op == 0xdf && g == 0) {
        *f = next;
        return 1;
    }
    if (op == 0xd9 && g == 6 && rm >= 6) {
        fx_c1_zero(j);
        next.c1 = f->c1;
        *f = next;
        return 1;
    }
    if (op == 0xd9 && g == 5) {
        if (rm == 7 || fx_full(f, 7)) return 0;
        p = next.top;
        r = fx_alloc(j, p);
        if (rm == 0) jw(j, 0x1E6E1000u | r);
        else if (rm == 6) jw(j, a_movi0(r));
        else if (f->cwk) j_ldlit_d(j, r, jit_fconst[rm][fx_rc(f)]);
        else {
            jw(j, a_ldst(1, 1, 4, JX, FOFS(cw)));
            jw(j, a_bfm(0, BF_UBFM, 4, 4, 10, 11));
            j_ldlit(j, 3, (uint64_t)(uintptr_t)jit_fconst[rm]);
            jw(j, a_vldstr_s(3, 1, r, 3, 4));
        }
        fx_set(j, p, r, 1);
        fx_c1_zero(j);
        next.c1 = f->c1;
        f->top = next.top;
        f->empty = next.empty;
        return 1;
    }
    if (op == 0xd9 && g == 0) {
        if (!fx_full(f, rm) || fx_full(f, 7)) return 0;
        p = fx_ph(f, rm);
        r = fx_slot(j, p);
        fx_set(j, next.top, r, f->quiet >> p & 1);
        fx_c1_zero(j);
        f->top = next.top;
        f->empty = next.empty;
        return 1;
    }
    /* from here on st(0), and st(rm) where it is read, must be there */
    if (!fx_full(f, 0)) return 0;
    if ((op == 0xd9 || op == 0xdd || op == 0xdf) && g == 1) {
        if (!fx_full(f, rm)) return 0;
        fx_c1_zero(j);
        if (!rm) return 1;
        unsigned p0 = f->top, pi = fx_ph(f, rm);
        a = fx_slot(j, p0);
        b = fx_slot(j, pi);
        int qa = f->quiet >> p0 & 1, qb = f->quiet >> pi & 1;
        fx_set(j, p0, b, qb);
        fx_set(j, pi, a, qa);
        return 1;
    }
    if ((op == 0xdd && (g == 2 || g == 3)) || (op == 0xd9 && g == 3) || (op == 0xdf && (g == 2 || g == 3))) {
        p = f->top;
        fx_c1_zero(j);
        if (rm) {
            a = fx_slot(j, p);
            fx_set(j, fx_ph(f, rm), a, f->quiet >> p & 1);
        }
        f->top = next.top;
        f->empty = next.empty;
        return 1;
    }
    if (op == 0xd9) {
        if (g == 4 && rm < 2) {
            j_fpx(j);
            k = j_cold(j, u, fn, 0);
            a = fx_st(j, 0);
            fx_nan_check(j, k, a);
            p = f->top;
            r = fx_alloc(j, p);
            jw(j, rm ? a_fabs_d(r, a) : a_fneg_d(r, a));
            fx_set(j, p, r, f->quiet >> p & 1);
            fx_c1_zero(j);
            goto done;
        }
        if (g == 4 && rm == 4) {
            j_fpx(j);
            k = j_cold(j, u, fn, 0);
            jw(j, a_fcmp0(fx_st(j, 0)));
            fx_fcom(j, k);
            goto done;
        }
        if (g == 7 && (rm == 2 || rm == 4)) {
            j_fpx(j);
            if (!f->cwk || rm == 2) {
                if (!fx_near(j)) return 0;
            }
            k = j_cold(j, u, fn, 0);
            a = fx_st(j, 0);
            p = f->top;
            r = fx_alloc(j, p);
            if (rm == 2) {
                jw(j, a_fsqrt(1, r, a));
                j_fround(j, k, r);
                fx_c1_zero(j);
            } else {
                static const uint8_t mode[4] = {FR_N, FR_M, FR_P, FR_Z};
                int rc = fx_rc(f);
                fx_nan_check(j, k, a);
                jw(j, a_frint(mode[rc], r, a));
                if (rc == 3) fx_c1_zero(j);
                else fx_c1_round(j, C1_ROUND + (unsigned)rc, a);
            }
            fx_set(j, p, r, 1);
            goto done;
        }
        return 0;
    }
    if (!fx_full(f, rm)) return 0;
    if ((op == 0xda || op == 0xdb) && g < 4) {
        static const uint8_t cc[4] = {2, 4, 6, 10};
        int cond = j_cond(j, cc[g] ^ (op == 0xdb));
        a = fx_st(j, 0);
        p = fx_ph(f, rm);
        b = fx_slot(j, p);
        int quiet = (f->quiet >> f->top & 1) && (f->quiet >> p & 1);
        p = f->top;
        fx_c1_zero(j);
        if (cond == JC_NEVER) return 1;
        r = cond == JC_ALWAYS ? b : fx_alloc(j, p);
        if (cond == JC_REG) {
            jw(j, a_addi(0, AS_SUBS, JZR, 0, 0, 0));
            j->nzcv = 0;
        }
        if (cond != JC_ALWAYS) jw(j, a_fcsel(1, r, b, a, cond == JC_REG ? CNE : (unsigned)cond));
        fx_set(j, p, r, quiet);
        return 1;
    }
    j_fpx(j);
    if ((op == 0xdb || op == 0xdf) && (g == 5 || g == 6)) {
        k = j_cold(j, u, fn, 0);
        a = fx_st(j, 0);
        b = fx_st(j, rm);
        jw(j, a_fcmp(1, a, b));
        j_cold_br(j, k, CVS);
        fx_c1_zero(j);
        j_comis_flags(j);
        f->top = next.top;
        f->empty = next.empty;
        j_cold_resume(j, k);
        j->cold[k].fix = 1;
        j->fk = FK_FCMP;
        j->nzcv = 1;
        return 1;
    }
    if (((op == 0xd8 || op == 0xdc || op == 0xde) && (g == 2 || g == 3)) || (op == 0xdd && (g == 4 || g == 5)) || (op == 0xda && g == 5)) {
        if ((op == 0xde && g == 3 && rm != 1) || (op == 0xda && rm != 1)) return 0;
        k = j_cold(j, u, fn, 0);
        a = fx_st(j, 0);
        b = fx_st(j, rm);
        jw(j, a_fcmp(1, a, b));
        fx_fcom(j, k);
        goto done;
    }
    if (op == 0xd8 || op == 0xdc || op == 0xde) {
        if (!fx_near(j)) return 0;
        k = j_cold(j, u, fn, 0);
        a = fx_st(j, 0);
        b = fx_st(j, rm);
        p = op == 0xd8 ? f->top : fx_ph(f, rm);
        r = fx_arith(j, k, g, p, a, b);
        fx_set(j, p, r, 1);
        fx_c1_zero(j);
        goto done;
    }
    return 0;
done:
    f->top = next.top;
    f->empty = next.empty;
    j_cold_resume(j, k);
    return 1;
}

/* ---- mm registers ---- */

/* an MMX instruction ran: the stack's top is 0 and every slot is valid */
static void jm_enter(struct jctx *j)
{
    struct jfx *f = &j->fx;
    f->tags = FX_KNOWN;
    f->top = f->empty = 0;
}

static unsigned jm_use(struct jctx *j, unsigned r)
{
    struct jfx *f = &j->fx;
    if (!(f->mm >> r & 1)) {
        jw(j, a_vldst(3, 1, 24 + r, JX, MOFS(r)));
        f->mm |= (uint8_t)(1u << r);
    }
    return 24 + r;
}

/* mm r was written in v24+r; its x87 slot is marked as mm_set does */
static void jm_put(struct jctx *j, unsigned r)
{
    struct jfx *f = &j->fx;
    uint8_t bit = (uint8_t)(1u << r);
    f->mm |= bit;
    f->mmd |= bit;
    f->reg[r] = 0;
    f->dirty &= (uint8_t)~bit;
    f->quiet &= (uint8_t)~bit;
    if (!(f->fmark & bit)) f->marks |= bit;
}

/* ---- loops, slow paths and faults ---- */

static int fx_holds(const struct jfx *f)
{
    unsigned any = f->mm;
    for (unsigned p = 0; p < 8; ++p) any |= f->reg[p];
    return any != 0;
}

/* The state a block that branches to itself starts each round from: the registers it ended with, when the stack is as
   it was at the start. */
static void fx_plan_loop(struct jctx *j)
{
    const struct jfx *e = &j->fx_end;
    struct jfx *l = &j->fx_loop;
    *l = j->fx_first;
    if (!j->fxmap || (j->b->jfx & JFX_NOLOOP)) return;
    l->mm = l->mmd = e->mm;
    if (!j->fx_asked || e->tags != FX_KNOWN || e->top != l->top || e->empty != l->empty) return;
    l->tags = FX_KNOWN;
    l->ftags = 1;
    l->ftop = l->top;
    l->fempty = l->empty;
    l->c1 = j->fx_c1set ? C1_FILE : C1_ZERO;
    if (e->cwk == 1 && e->cw == j->fx_cw && !j->fx_cwset) {
        l->cwk = 1;
        l->cw = e->cw;
    }
    uint32_t used = 1;
    for (unsigned p = 0; p < 8; ++p) {
        unsigned r = e->reg[p];
        if (!r) continue;
        if (used >> r & 1) {
            for (r = 16; used >> r & 1; ++r) {}
            for (unsigned q = 0; q < 8; ++q)
                if (e->reg[q] == r) r = 0;
            if (!r || r > 23) continue;
        }
        used |= 1u << r;
        l->reg[p] = (uint8_t)r;
        l->dirty |= (uint8_t)(1u << p);
        if (!(l->empty >> p & 1)) l->quiet |= e->quiet & (uint8_t)(1u << p);
    }
}

static void fx_enter_loop(struct jctx *j)
{
    const struct jfx *l = &j->fx_loop;
    if (!j->fxmap) return;
    if (l->tags == FX_KNOWN) {
        j->uop_index = 0;
        fx_know(j, JCOLD_FXLOOP);
        if (j->fail || (l->cwk && j->fx.cwk != 1)) {
            j->fail = 1;
            return;
        }
        if (l->c1 == C1_ZERO || l->quiet) {
            unsigned k = j_cold(j, &j->b->uops[0], NULL, 3);
            if (j->fail) return;
            j->cold[k].mx = JCOLD_FXVALUE;
            if (l->c1 == C1_ZERO) {
                uint32_t enc = 0;
                bitmask_enc(X87_C1, 0, &enc);
                jw(j, a_ldst(1, 1, 0, JX, FOFS(sw)));
                jw(j, a_logi(0, LG_ANDS, JZR, 0, enc));
                j_cold_br(j, k, CNE);
            }
            fx_load_held(j, l);
            for (unsigned p = 0; p < 8 && !j->fail; ++p) {
                if (!(l->quiet >> p & 1)) continue;
                if (j->cold[k].nsite == 4) k = j_cold(j, &j->b->uops[0], NULL, 3);
                if (j->fail) return;
                j->cold[k].mx = JCOLD_FXVALUE;
                fx_nan_check(j, k, l->reg[p]);
            }
        } else {
            fx_load_held(j, l);
        }
    } else {
        fx_load_held(j, l);
    }
    j->fx = *l;
    j->nzcv = 0;
}

/* at the branch back: the state fx_enter_loop left */
static void fx_reconcile(struct jctx *j)
{
    struct jfx *f = &j->fx;
    const struct jfx *l = &j->fx_loop;
    if (!j->fxmap) return;
    if (l->tags == FX_KNOWN && (f->tags != FX_KNOWN || f->top != l->top || f->empty != l->empty || (l->cwk && f->cwk != 1))) {
        j->fail = 1;
        return;
    }
    uint8_t dirty = f->dirty, mmd = f->mmd;
    for (unsigned p = 0; p < 8; ++p) {
        if (l->reg[p] && f->reg[p]) dirty &= (uint8_t)~(1u << p);
        if (l->mm >> p & f->mm >> p & 1) mmd &= (uint8_t)~(1u << p);
    }
    f->dirty = dirty;
    f->mmd = mmd;
    if (l->c1 == C1_ZERO && f->c1 == C1_FILE) j->fail = 1;
    fx_sync(j);
    /* the slots' registers, as moves done at once: ready ones first, then what is left are cycles through v0 */
    uint8_t from[32], to[8];
    unsigned n = 0;
    for (unsigned p = 0; p < 8; ++p)
        if (l->reg[p] && f->reg[p] && l->reg[p] != f->reg[p]) {
            to[n++] = l->reg[p];
            from[l->reg[p]] = f->reg[p];
        }
    while (n) {
        unsigned k = 0;
        for (; k < n; ++k) {
            int read = 0;
            for (unsigned q = 0; q < n; ++q) read |= q != k && from[to[q]] == to[k];
            if (!read) break;
        }
        if (k == n) {
            jw(j, a_vmov(0, to[0]));
            for (unsigned q = 0; q < n; ++q)
                if (from[to[q]] == to[0]) from[to[q]] = 0;
            continue;
        }
        jw(j, a_vmov(to[k], from[to[k]]));
        to[k] = to[--n];
    }
    for (unsigned p = 0; p < 8; ++p) {
        if (l->reg[p] && !f->reg[p]) jw(j, a_vldst(3, 1, l->reg[p], JX, FOFS(st) + 8u * p));
        if ((l->mm & ~f->mm) >> p & 1) jw(j, a_vldst(3, 1, 24 + p, JX, MOFS(p)));
    }
    *f = *l;
}

/* A slow path is about to call its handler, and has: what the fast path left in registers is loaded again. C1 that
   was still to be computed before the instruction is still so after it; the handlers of the instructions that round
   leave it 0 for the values their fast paths do not take. */
static int fx_same_c1(const struct jfx *at, const struct jfx *after)
{
    return after->c1 >= C1_F32 && at->c1 == after->c1 && at->c1reg == after->c1reg;
}

static void fx_cold_before(struct jctx *j, const struct jfx *at, const struct jfx *after)
{
    if (j->fxmap && fx_same_c1(at, after)) jw(j, a_vldst(3, 0, at->c1reg, JX, OFS(fx_tmp)));
}

static void fx_cold_after(struct jctx *j, const struct jfx *at, const struct jfx *after)
{
    if (!j->fxmap) return;
    if (after->c1 >= C1_F32 && !fx_same_c1(at, after)) jw(j, a_ldst(3, 0, JZR, JX, OFS(fx_tmp)));
    if (after->tags == FX_KNOWN && after->ftags && (after->ftop != after->top || after->fempty != after->empty))
        fx_store_tags(j, after->ftop, after->fempty);
    fx_load_held(j, after);
}

static void fx_note(struct jctx *j)
{
    struct jfxmap *m = j->fxmap;
    if (!m || (m->n && !memcmp(&m->e[m->n - 1].fx, &j->fx, sizeof(j->fx)))) return;
    if (m->n >= j->fxmap_cap) {
        j->fail = 1;
        return;
    }
    m->e[m->n].off = j_off(j);
    m->e[m->n].fx = j->fx;
    m->n++;
}

/* the x87 and mm state a fault at instruction off of the block finds in registers */
static void fx_fault(struct icpu *c, const struct jfxmap *m, uint32_t off, const void *vregs)
{
    const __uint128_t *v = vregs;
    unsigned k = 0;
    if (!m) return;
    while (k < m->n && m->e[k].off <= off) ++k;
    if (!k) return;
    const struct jfx *f = &m->e[k - 1].fx;
    if (f->tags == FX_KNOWN) {
        c->fpu.top = f->top;
        c->fpu.empty = f->empty;
    }
    uint64_t mark = MMX_MARK;
    for (unsigned p = 0; p < 8; ++p) {
        if (f->dirty >> p & 1) memcpy(&c->fpu.st[p], &v[f->reg[p]], 8);
        if (f->marks >> p & 1) memcpy(&c->fpu.st[p], &mark, 8);
        if (f->mmd >> p & 1) memcpy(&c->mm[p], &v[24 + p], 8);
    }
    if (f->c1 == C1_CLEAR) {
        c->fpu.sw &= (uint16_t)~X87_C1;
    } else if (f->c1 >= C1_F32) {
        double x, r;
        memcpy(&x, &v[f->c1reg], 8);
        r = f->c1 == C1_F32 ? (double)(float)x : f->c1 == C1_ROUND ? __builtin_roundeven(x) : f->c1 == C1_ROUND + 1 ? floor(x) : ceil(x);
        c->fpu.sw = (uint16_t)((c->fpu.sw & ~X87_C1) | (fabs(r) > fabs(x) ? X87_C1 : 0));
    }
}
