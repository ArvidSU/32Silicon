#include "interp.h"
#include "decode.h"
#include "../log.h"

#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    FM_CODE = 0x00680000,
    FM_CODE_SIZE = 0x1000,
    FM_SCR = 0x00690000,
    FM_SCR_SIZE = 0x4000,
    FM_NEXT = FM_CODE + 0x800,
    FM_SAFE = 8,
    FM_STATES = 24,
    REP_REG = 1,
    REP_RM = 0,
};

enum { MK_NONE, MK_REG, MK_MEM };
enum { PV_66 = 1, PV_F3 = 2, PV_F2 = 4, PV_LOCK = 8 };
enum { ST_REJECT, ST_OK, ST_TRAP, ST_NONDET, ST_FAULT };

static const uint8_t variants[] = {0, PV_66, PV_F3, PV_F2, PV_66 | PV_F3, PV_66 | PV_F2, PV_LOCK, PV_LOCK | PV_66};
enum { NVAR = sizeof(variants) / sizeof(variants[0]) };

struct cand {
    uint8_t map, op, reg, mk, rm, var, status, len;
    uint8_t bytes[15];
    int32_t canon;
    uint64_t sig;
};

static struct cand *cands;
static int ncands, cap;
static int32_t *table;

static unsigned slot(unsigned map, unsigned op, unsigned reg, unsigned mk, unsigned rm, unsigned var)
{
    return ((((map * 256 + op) * 8 + reg) * 3 + mk) * 8 + rm) * 16 + var;
}

static int is_group(unsigned map, unsigned op)
{
    if (map == 0) {
        switch (op) {
        case 0x80: case 0x81: case 0x82: case 0x83: case 0x8f: case 0xc0: case 0xc1: case 0xc6: case 0xc7:
        case 0xd0: case 0xd1: case 0xd2: case 0xd3: case 0xf6: case 0xf7: case 0xfe: case 0xff:
            return 1;
        default:
            return op >= 0xd8 && op <= 0xdf;
        }
    }
    if (map == 1) {
        switch (op) {
        case 0x00: case 0x01: case 0x0d: case 0x18: case 0x71: case 0x72: case 0x73: case 0xae: case 0xb9:
        case 0xba: case 0xc7:
            return 1;
        }
    }
    return 0;
}

static int rm_selects(unsigned map, unsigned op, unsigned reg)
{
    if (map == 1) return op == 0x01;
    if (map != 0) return 0;
    switch (op) {
    case 0xd9: return reg != 0 && reg != 1 && reg != 3;
    case 0xda: return reg == 5;
    case 0xdb: return reg == 4;
    case 0xde: return reg == 3;
    case 0xdf: return reg == 4;
    default: return 0;
    }
}

static int lockable(unsigned map, unsigned op, unsigned reg)
{
    if (map == 0) {
        if (op < 0x40 && (op & 7) <= 1 && (op >> 3) != 7) return 1;
        switch (op) {
        case 0x80: case 0x81: case 0x82: case 0x83: return reg != 7;
        case 0x86: case 0x87: return 1;
        case 0xf6: case 0xf7: return reg == 2 || reg == 3;
        case 0xfe: case 0xff: return reg <= 1;
        default: return 0;
        }
    }
    if (map == 1) {
        switch (op) {
        case 0xab: case 0xb3: case 0xbb: case 0xb0: case 0xb1: case 0xc0: case 0xc1: return 1;
        case 0xba: return reg >= 5;
        case 0xc7: return reg == 1;
        default: return 0;
        }
    }
    return 0;
}

static uint64_t rng = 0x243f6a8885a308d3ull;

static uint64_t rnd64(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return rng;
}

struct pstate {
    struct icpu cpu;
    uint8_t mem[FM_SCR_SIZE];
};

static struct pstate states[FM_STATES];

static void make_states(void)
{
    static const double specials[] = {0.0, -0.0, 1.0, -1.5, 1e300, -1e-300, 0.5, 3.0};
    for (int s = 0; s < FM_STATES; ++s) {
        struct icpu *c = &states[s].cpu;
        memset(c, 0, sizeof(*c));
        x87_reset(&c->fpu);
        c->mxcsr = 0x1f80;
        c->eflags = 0x202;
        c->r[R_EBX] = FM_SCR + 0x2000;
        c->r[R_ESP] = FM_SCR + 0x3000;
        c->r[R_EBP] = FM_SCR + 0x2800;
        c->r[R_ESI] = FM_SCR + 0x1000;
        c->r[R_EDI] = FM_SCR + 0x1800;
        c->seg_sel[S_CS] = 0x1b;
        c->seg_sel[S_DS] = c->seg_sel[S_ES] = c->seg_sel[S_SS] = 0x23;
        c->eip = FM_CODE;
        c->insn_eip = FM_CODE;
        if (s == 0) continue;
        for (unsigned k = 0; k < FM_SCR_SIZE; k += 8) {
            uint64_t v = rnd64();
            memcpy(states[s].mem + k, &v, 8);
        }
        c->r[R_EAX] = (uint32_t)rnd64();
        c->r[R_ECX] = s < 4 ? (uint32_t)(rnd64() % 15) + 1 : (uint32_t)rnd64() & 0x7fff;
        c->r[R_EDX] = (uint32_t)rnd64();
        if (s == 2 || s == 5) {
            c->r[R_EAX] = s == 2 ? 0x1ff : (uint32_t)rnd64() & 0xffff;
            c->r[R_EDX] = 0;
        }
        c->eflags = 0x202 | ((uint32_t)rnd64() & F_ARITH) | (s == 3 || s == 6 ? F_DF : 0);
        for (int x = 0; x < 8; ++x) {
            for (int q = 0; q < 2; ++q) c->xmm[x].q[q] = rnd64();
            c->mm[x] = rnd64();
        }
        c->fpu.top = (uint8_t)(rnd64() & 7);
        c->fpu.empty = s == 1 || s == 4 ? 0 : s == 2 ? 0xf0 : (uint8_t)rnd64();
        for (int k = 0; k < 8; ++k) {
            c->fpu.st[k] = s == 3 ? specials[k] : (double)(int64_t)rnd64() / (double)(1 + (rnd64() & 0xffff));
        }
        if (s == 7) c->fpu.cw = (uint16_t)(0x37f | (rnd64() & 0xc00));
        c->fpu.sw = (uint16_t)(c->fpu.top << 11);
        if (s >= FM_SAFE) {
            for (int r = 0; r < 8; ++r) c->r[r] = (uint32_t)rnd64();
            c->r[R_ECX] &= 0xfffff;
            for (int r = 3; r < 8; ++r) c->r[r] = (0x10000000u + (uint32_t)(rnd64() % 0xdfff0000u)) & ~15u;
            c->eflags = 0x202 | ((uint32_t)rnd64() & (F_ARITH | F_DF));
        }
    }
}

static sigjmp_buf host_jump;
static volatile sig_atomic_t host_armed;

static void host_fault(int sig)
{
    if (host_armed) {
        host_armed = 0;
        siglongjmp(host_jump, sig);
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static uint64_t mix(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t k = 0; k < n; ++k) h = (h ^ b[k]) * 1099511628211ull;
    return h;
}

static uint64_t mix_words(uint64_t h, const uint8_t *p, size_t n)
{
    for (size_t k = 0; k < n; k += 8) {
        uint64_t v;
        memcpy(&v, p + k, 8);
        h = (h ^ v) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 29;
    }
    return h;
}

static uint64_t run_state(const struct insn *in, int s, int *exc)
{
    static struct icpu c;
    c = states[s].cpu;
    memcpy(g2h(FM_SCR), states[s].mem, FM_SCR_SIZE);
    struct insn i = *in;
    i.next = FM_NEXT;
    c.eip = FM_NEXT;
    int e;
    int sig = sigsetjmp(host_jump, 1);
    if (!sig) {
        host_armed = 1;
        e = interp_exec_probe(&c, &i);
        host_armed = 0;
    } else {
        e = 0x1000 + sig;
    }
    *exc = e;
    if (e == -1) c.eflags = interp_flags(&c);
    uint64_t h = 1469598103934665603ull;
    h = mix(h, &e, sizeof(e));
    h = mix(h, c.r, sizeof(c.r));
    h = mix(h, &c.eip, 4);
    uint32_t fl = c.eflags & (F_ARITH | F_DF | F_ID);
    h = mix(h, &fl, 4);
    h = mix(h, c.fpu.st, sizeof(c.fpu.st));
    h = mix(h, &c.fpu.top, 1);
    h = mix(h, &c.fpu.empty, 1);
    h = mix(h, &c.fpu.cw, 2);
    h = mix(h, &c.fpu.sw, 2);
    h = mix(h, c.xmm, sizeof(c.xmm));
    h = mix(h, c.mm, sizeof(c.mm));
    h = mix(h, &c.mxcsr, 4);
    h = mix(h, c.seg_sel, sizeof(c.seg_sel));
    return mix_words(h, g2h(FM_SCR), FM_SCR_SIZE);
}

static int build(uint8_t *out, unsigned map, unsigned op, int modrm, uint8_t modrm_byte, unsigned var)
{
    static const uint8_t pattern[8] = {0x0a, 0x09, 0x69, 0x00, 0x0a, 0x09, 0x69, 0x00};
    int n = 0;
    if (var & PV_LOCK) out[n++] = 0xf0;
    if (var & PV_66) out[n++] = 0x66;
    if (var & PV_F3) out[n++] = 0xf3;
    if (var & PV_F2) out[n++] = 0xf2;
    if (map) out[n++] = 0x0f;
    if (map == 2) out[n++] = 0x38;
    if (map == 3) out[n++] = 0x3a;
    out[n++] = (uint8_t)op;
    if (modrm) out[n++] = modrm_byte;
    memcpy(out + n, pattern, 8);
    return n + 8;
}

static void probe(unsigned map, unsigned op, int has_modrm, unsigned reg, unsigned mk, unsigned rm, unsigned var)
{
    if (ncands == cap) {
        cap = cap ? cap * 2 : 4096;
        cands = realloc(cands, (size_t)cap * sizeof(*cands));
    }
    struct cand *k = &cands[ncands];
    memset(k, 0, sizeof(*k));
    k->map = (uint8_t)map;
    k->op = (uint8_t)op;
    k->reg = (uint8_t)reg;
    k->mk = (uint8_t)mk;
    k->rm = (uint8_t)rm;
    k->var = (uint8_t)var;
    k->canon = -1;
    uint8_t modrm = mk == MK_REG ? (uint8_t)(0xc0 | reg << 3 | rm) : (uint8_t)(reg << 3 | 3);
    uint8_t bytes[32];
    int n = build(bytes, map, op, has_modrm, modrm, var);
    memset(g2h(FM_CODE), 0xcc, 64);
    memcpy(g2h(FM_CODE), bytes, (size_t)n);
    struct insn in;
    int len = interp_decode(FM_CODE, &in);
    if (len <= 0) {
        k->status = ST_REJECT;
    } else {
        k->len = (uint8_t)len;
        memcpy(k->bytes, bytes, (size_t)len);
        int excs[FM_STATES], ran = 0, ud = 0, faults = 0;
        uint64_t sig = (uint64_t)(len - __builtin_popcount(var)) * 0x100000001b3ull;
        for (int s = 0; s < FM_STATES; ++s) {
            uint64_t h = run_state(&in, s, &excs[s]);
            sig = (sig ^ h) * 1099511628211ull;
            if (s >= FM_SAFE) continue;
            if (excs[s] == EXC_UD) ++ud;
            else if (excs[s] == -1) ++ran;
            else if (excs[s] >= 0x1000) ++faults;
        }
        int again;
        uint64_t first = run_state(&in, 1, &again), second = run_state(&in, 1, &again);
        if (ud == FM_SAFE) k->status = ST_REJECT;
        else if (first != second) k->status = ST_NONDET;
        else if (ran) k->status = ST_OK;
        else if (faults) k->status = ST_FAULT;
        else k->status = ST_TRAP;
        k->sig = sig;
    }
    table[slot(map, op, reg, mk, rm, var)] = ncands;
    ++ncands;
}

static int twin_of(int begin, int end, unsigned var)
{
    for (int k = begin; k < end; ++k)
        if (cands[k].var == var) return k;
    return -1;
}

static int same(const struct cand *a, const struct cand *b)
{
    return a->status == b->status && (a->sig == b->sig || a->status == ST_NONDET);
}

static void canonicalize(int begin, int end, int twin_begin, int twin_end)
{
    for (int a = begin; a < end; ++a) {
        struct cand *k = &cands[a];
        if (k->status == ST_REJECT) continue;
        k->canon = a;
        int lock_form = (k->var & PV_LOCK) && k->mk == MK_MEM && lockable(k->map, k->op, k->reg);
        int kt = twin_of(twin_begin, twin_end, k->var);
        for (int b = begin; b < a; ++b) {
            const struct cand *o = &cands[b];
            if (o->canon != b || !same(o, k)) continue;
            if ((o->var & k->var) != o->var) continue;
            if (lock_form && !(o->var & PV_LOCK)) continue;
            if (kt >= 0 && cands[kt].status != ST_REJECT) {
                int ot = twin_of(twin_begin, twin_end, o->var);
                if (ot < 0 || !same(&cands[ot], &cands[kt])) continue;
            }
            k->canon = b;
            break;
        }
    }
}

static void probe_all(void)
{
    table = malloc(sizeof(*table) * (size_t)4 * 256 * 8 * 3 * 8 * 16);
    for (size_t k = 0; k < (size_t)4 * 256 * 8 * 3 * 8 * 16; ++k) table[k] = -1;
    make_states();
    struct sigaction sa, old_segv, old_bus, old_fpe, old_ill;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = host_fault;
    sa.sa_flags = SA_NODEFER;
    sigaction(SIGSEGV, &sa, &old_segv);
    sigaction(SIGBUS, &sa, &old_bus);
    sigaction(SIGFPE, &sa, &old_fpe);
    sigaction(SIGILL, &sa, &old_ill);
    for (unsigned map = 0; map < 4; ++map) {
        for (unsigned op = 0; op < 256; ++op) {
            if (map == 0) {
                switch (op) {
                case 0x0f: case 0x26: case 0x2e: case 0x36: case 0x3e: case 0x64: case 0x65: case 0x66:
                case 0x67: case 0xf0: case 0xf2: case 0xf3:
                    continue;
                }
            }
            if (map == 1 && (op == 0x38 || op == 0x3a)) continue;
            uint8_t bytes[32];
            int n = build(bytes, map, op, 1, 0, 0);
            memcpy(g2h(FM_CODE), bytes, (size_t)n);
            struct insn in;
            if (interp_decode(FM_CODE, &in) <= 0) continue;
            int has_modrm = in.has_modrm;
            int group = is_group(map, op);
            for (unsigned reg = 0; reg < (group ? 8u : 1u); ++reg) {
                unsigned r = group ? reg : (has_modrm ? (unsigned)REP_REG : 0u);
                if (!has_modrm) {
                    int begin = ncands;
                    for (unsigned v = 0; v < NVAR; ++v)
                        if (!(variants[v] & PV_LOCK)) probe(map, op, 0, 0, MK_NONE, 0, variants[v]);
                    canonicalize(begin, ncands, 0, 0);
                    continue;
                }
                int rmsel = rm_selects(map, op, r);
                int reg_begin = ncands;
                for (unsigned rm = 0; rm < (rmsel ? 8u : 1u); ++rm) {
                    int begin = ncands;
                    for (unsigned v = 0; v < NVAR; ++v)
                        if (!(variants[v] & PV_LOCK)) probe(map, op, 1, r, MK_REG, rmsel ? rm : (unsigned)REP_RM, variants[v]);
                    if (rmsel) canonicalize(begin, ncands, 0, 0);
                }
                int reg_end = ncands, mem_begin = ncands;
                for (unsigned v = 0; v < NVAR; ++v) probe(map, op, 1, r, MK_MEM, 3, variants[v]);
                int mem_end = ncands;
                if (rmsel) {
                    canonicalize(mem_begin, mem_end, 0, 0);
                } else {
                    canonicalize(reg_begin, reg_end, 0, 0);
                    canonicalize(mem_begin, mem_end, reg_begin, reg_end);
                }
            }
        }
    }
    sigaction(SIGSEGV, &old_segv, NULL);
    sigaction(SIGBUS, &old_bus, NULL);
    sigaction(SIGFPE, &old_fpe, NULL);
    sigaction(SIGILL, &old_ill, NULL);
}

static void form_key(const struct cand *k, char *out)
{
    char *p = out;
    if (k->var & PV_LOCK) p += sprintf(p, "lock ");
    if (k->var & PV_66) p += sprintf(p, "66 ");
    if (k->var & PV_F3) p += sprintf(p, "f3 ");
    if (k->var & PV_F2) p += sprintf(p, "f2 ");
    if (k->map) p += sprintf(p, "0f ");
    if (k->map == 2) p += sprintf(p, "38 ");
    if (k->map == 3) p += sprintf(p, "3a ");
    p += sprintf(p, "%02x", k->op);
    if (k->mk == MK_REG && rm_selects(k->map, k->op, k->reg)) {
        sprintf(p, " %02x", 0xc0 | k->reg << 3 | k->rm);
        return;
    }
    if (k->mk == MK_NONE) return;
    if (is_group(k->map, k->op)) p += sprintf(p, " /%u", k->reg);
    sprintf(p, k->mk == MK_REG ? " r" : " m");
}

static const char *status_name(int status)
{
    switch (status) {
    case ST_OK: return "ok";
    case ST_TRAP: return "trap";
    case ST_NONDET: return "nondet";
    case ST_FAULT: return "hostfault";
    default: return "rejected";
    }
}

static int lookup(const struct insn *in)
{
    if (in->pfx & PFX_67) return -1;
    unsigned map = in->op >> 8, op = in->op & 0xff;
    unsigned mk = !in->has_modrm ? MK_NONE : in->mod == 3 ? MK_REG : MK_MEM;
    unsigned reg = 0, rm = 0;
    if (mk != MK_NONE) {
        reg = is_group(map, op) ? in->reg : (unsigned)REP_REG;
        rm = mk == MK_MEM ? 3u : rm_selects(map, op, reg) ? in->rm : (unsigned)REP_RM;
    }
    unsigned var = 0;
    if (in->pfx & PFX_LOCK) var |= PV_LOCK;
    if (in->pfx & PFX_66) var |= PV_66;
    if (in->pfx & PFX_F3) var |= PV_F3;
    if (in->pfx & PFX_F2) var |= PV_F2;
    int index = table[slot(map, op, reg, mk, rm, var)];
    if (index < 0) return -1;
    return cands[index].canon;
}

static int hexval(int ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static void decode_lines(void)
{
    char line[8192];
    char key[64];
    while (fgets(line, sizeof(line), stdin)) {
        uint8_t *code = g2h(FM_CODE);
        unsigned n = 0;
        memset(code, 0x90, FM_CODE_SIZE);
        for (char *p = line; hexval(p[0]) >= 0 && hexval(p[1]) >= 0 && n < FM_CODE_SIZE - 32; p += 2)
            code[n++] = (uint8_t)(hexval(p[0]) << 4 | hexval(p[1]));
        unsigned at = 0;
        int first = 1;
        while (at < n) {
            struct insn in;
            int len = interp_decode(FM_CODE + at, &in);
            if (!first) putchar(',');
            first = 0;
            if (len <= 0 || at + (unsigned)len > n) {
                putchar('!');
                for (unsigned k = at; k < n; ++k) printf("%02x", code[k]);
                break;
            }
            int form = lookup(&in);
            if (form < 0) {
                putchar('?');
                for (int k = 0; k < len; ++k) printf("%02x", code[at + (unsigned)k]);
            } else {
                form_key(&cands[form], key);
                fputs(key, stdout);
            }
            at += (unsigned)len;
        }
        putchar('\n');
    }
}

int interp_forms_main(int argc, char **argv)
{
    if (!gmem_map(FM_CODE, FM_CODE_SIZE, GPROT_RWX, 1) || !gmem_map(FM_SCR, FM_SCR_SIZE, GPROT_RW, 1)) {
        s32_error("forms: could not map the probe regions");
        return 1;
    }
    probe_all();
    if (argc >= 1 && !strcmp(argv[0], "decode")) {
        decode_lines();
        fflush(stdout);
        return 0;
    }
    char key[64];
    int counts[ST_FAULT + 1] = {0};
    for (int k = 0; k < ncands; ++k) {
        const struct cand *c = &cands[k];
        if (c->status == ST_REJECT || c->canon != k) continue;
        ++counts[c->status];
        form_key(c, key);
        printf("%s\t%s\t", key, status_name(c->status));
        for (int b = 0; b < c->len; ++b) printf("%02x", c->bytes[b]);
        printf("\n");
    }
    fprintf(stderr, "forms: %d encodings probed; %d ok, %d trap, %d nondet, %d hostfault\n", ncands, counts[ST_OK],
            counts[ST_TRAP], counts[ST_NONDET], counts[ST_FAULT]);
    fflush(stdout);
    return 0;
}
