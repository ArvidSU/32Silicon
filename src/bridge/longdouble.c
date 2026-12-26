#include "bridge.h"
#include "../interp/interp.h"

#include <math.h>
#include <stdlib.h>
#include <wchar.h>

typedef long double ld;

enum {
    FE_GUEST_ALL = 0x3d,
    FE_GUEST_ROUND = 0x0c00,
    X87_DEFAULT_CW = 0x037f,
    MXCSR_DEFAULT = 0x1f80,
    MXCSR_FZ_DAZ = 0x8040,
    MXCSR_MASKS = 0x1f80,
};

static uint32_t dfl_env, dfl_denorm_env, signgam_cell;

void s32_set_signgam(int sign)
{
    if (signgam_cell) gw32(signgam_cell, (uint32_t)sign);
}

static ld ld_from(const void *bytes)
{
#if defined(__x86_64__)
    ld v = 0;
    memcpy(&v, bytes, 10);
    return v;
#else
    return f80_to_double(bytes);
#endif
}

static void ld_to(ld value, void *bytes)
{
#if defined(__x86_64__)
    memcpy(bytes, &value, 10);
#else
    double_to_f80((double)value, bytes);
#endif
}

static ld LD(const struct gcall *c, unsigned i) { return ld_from(&c->args[i]); }

static void RLD(struct gcall *c, ld v)
{
    c->fp = 1;
    c->fpv = (double)v;
#if defined(__x86_64__)
    c->fp = 2;
    memcpy(c->fpx, &v, 10);
#endif
}

static void WLD(uint32_t address, ld v) { ld_to(v, g2h(address)); }

unsigned guest_rounding(void)
{
    struct cpu_fpu f;
    if (cpu_fpu_get(&f) != 0) return 0;
    return (f.cw >> 10) & 3;
}

static ld round_guest(ld x)
{
    switch (guest_rounding()) {
    case 1: return floorl(x);
    case 2: return ceill(x);
    case 3: return truncl(x);
    }
    return rintl(x);
}

static uint32_t guest_long(ld v)
{
    if (isnan(v) || v >= 2147483648.0L || v < -2147483648.0L) return 0x80000000u;
    return (uint32_t)(int32_t)v;
}

static uint64_t guest_long_long(ld v)
{
    if (isnan(v) || v >= 9223372036854775808.0L || v < -9223372036854775808.0L) return 0x8000000000000000ull;
    return (uint64_t)(int64_t)v;
}

#define L1(name) BRIDGE(b_##name) { RLD(c, name(LD(c, 0))); }
#define L2(name) BRIDGE(b_##name) { RLD(c, name(LD(c, 0), LD(c, 4))); }

L1(acoshl) L1(acosl) L1(asinhl) L1(asinl) L1(atanhl) L1(atanl) L1(cbrtl) L1(ceill) L1(coshl) L1(cosl)
L1(erfcl) L1(erfl) L1(exp2l) L1(expl) L1(expm1l) L1(fabsl) L1(floorl) L1(log10l) L1(log1pl) L1(log2l)
L1(logbl) L1(logl) L1(roundl) L1(sinhl) L1(sinl) L1(sqrtl) L1(tanhl) L1(tanl) L1(tgammal) L1(truncl)
L2(atan2l) L2(copysignl) L2(fdiml) L2(fmaxl) L2(fminl) L2(fmodl) L2(hypotl) L2(powl) L2(remainderl)

BRIDGE(b_fmal) { RLD(c, fmal(LD(c, 0), LD(c, 4), LD(c, 8))); }
BRIDGE(b_ldexpl) { RLD(c, ldexpl(LD(c, 0), (int)A(c, 4))); }
BRIDGE(b_scalbnl) { RLD(c, scalbnl(LD(c, 0), (int)A(c, 4))); }
BRIDGE(b_scalblnl) { RLD(c, scalblnl(LD(c, 0), (long)(int32_t)A(c, 4))); }
BRIDGE(b_ilogbl) { R32(c, (uint32_t)ilogbl(LD(c, 0))); }
BRIDGE(b_frexpl)
{
    int e = 0;
    ld r = frexpl(LD(c, 0), &e);
    if (A(c, 4)) gw32(A(c, 4), (uint32_t)e);
    RLD(c, r);
}
BRIDGE(b_modfl)
{
    ld whole = 0;
    ld r = modfl(LD(c, 0), &whole);
    if (A(c, 4)) WLD(A(c, 4), whole);
    RLD(c, r);
}
BRIDGE(b_remquol)
{
    int q = 0;
    ld r = remquol(LD(c, 0), LD(c, 4), &q);
    if (A(c, 8)) gw32(A(c, 8), (uint32_t)q);
    RLD(c, r);
}
BRIDGE(b_lgammal)
{
    ld r = lgammal(LD(c, 0));
    s32_set_signgam(signgam);
    RLD(c, r);
}
BRIDGE(b_nanl) { RLD(c, nanl(AS(c, 0) ? AS(c, 0) : "")); }
BRIDGE(b_rintl) { RLD(c, round_guest(LD(c, 0))); }
BRIDGE(b_nearbyintl) { RLD(c, round_guest(LD(c, 0))); }
BRIDGE(b_lrintl) { R32(c, guest_long(round_guest(LD(c, 0)))); }
BRIDGE(b_llrintl) { R64(c, guest_long_long(round_guest(LD(c, 0)))); }
BRIDGE(b_lroundl) { R32(c, guest_long(roundl(LD(c, 0)))); }
BRIDGE(b_llroundl) { R64(c, guest_long_long(roundl(LD(c, 0)))); }

static int is_nan80(const uint8_t *b)
{
    uint16_t se;
    uint64_t m;
    memcpy(&m, b, 8);
    memcpy(&se, b + 8, 2);
    return (se & 0x7fff) == 0x7fff && (m << 1) != 0;
}

static int compare80(const uint8_t *a, const uint8_t *b)
{
    uint16_t sa, sb;
    uint64_t ma, mb;
    memcpy(&ma, a, 8);
    memcpy(&sa, a + 8, 2);
    memcpy(&mb, b, 8);
    memcpy(&sb, b + 8, 2);
    if (!(sa & 0x7fff) && !ma && !(sb & 0x7fff) && !mb) return 0;
    int na = sa >> 15, nb = sb >> 15;
    if (na != nb) return na ? -1 : 1;
    int order = (sa & 0x7fff) != (sb & 0x7fff) ? ((sa & 0x7fff) < (sb & 0x7fff) ? -1 : 1)
                : ma != mb                      ? (ma < mb ? -1 : 1)
                                                : 0;
    return na ? -order : order;
}

static double toward(double x, const uint8_t *y80, int *equal)
{
    uint8_t x80[10];
    double_to_f80(x, x80);
    *equal = 0;
    if (isnan(x) || is_nan80(y80)) return x + f80_to_double(y80);
    int order = compare80(x80, y80);
    if (!order) {
        *equal = 1;
        return x;
    }
    return nextafter(x, order < 0 ? INFINITY : -INFINITY);
}

BRIDGE(b_nexttoward)
{
    int equal;
    double r = toward(AD(c, 0), (const uint8_t *)&c->args[2], &equal);
    RD(c, equal ? f80_to_double((const uint8_t *)&c->args[2]) : r);
}

BRIDGE(b_nexttowardf)
{
    float x = AF(c, 0);
    const uint8_t *y80 = (const uint8_t *)&c->args[1];
    uint8_t x80[10];
    double_to_f80((double)x, x80);
    if (isnan(x) || is_nan80(y80)) {
        RD(c, (double)x + f80_to_double(y80));
        return;
    }
    int order = compare80(x80, y80);
    RD(c, order ? (double)nextafterf(x, order < 0 ? INFINITY : -INFINITY) : (double)x);
}

static void next_long_double(struct gcall *c)
{
#if defined(__x86_64__)
    if (cpu_current_kind() == CPU_COMPAT32) {
        RLD(c, nexttowardl(LD(c, 0), LD(c, 4)));
        return;
    }
#endif
    const uint8_t *x80 = (const uint8_t *)&c->args[0], *y80 = (const uint8_t *)&c->args[4];
    if (is_nan80(x80) || is_nan80(y80)) {
        RD(c, f80_to_double(x80) + f80_to_double(y80));
        return;
    }
    int order = compare80(x80, y80);
    double x = f80_to_double(x80);
    RD(c, order ? nextafter(x, order < 0 ? INFINITY : -INFINITY) : f80_to_double(y80));
}

BRIDGE(b_nexttowardl) { next_long_double(c); }
BRIDGE(b_nextafterl) { next_long_double(c); }

BRIDGE(b_wcstold)
{
    wchar_t *end = NULL;
    const wchar_t *text = AP(c, 0);
    ld r = text ? wcstold(text, &end) : 0;
    if (A(c, 1)) gw32(A(c, 1), end ? h2g(end) : A(c, 0));
    RLD(c, r);
}

static int fpu_get(struct cpu_fpu *f)
{
    if (cpu_fpu_get(f) == 0) return 0;
    f->cw = X87_DEFAULT_CW;
    f->sw = 0;
    f->mxcsr = MXCSR_DEFAULT;
    return -1;
}

static unsigned raised(const struct cpu_fpu *f) { return (f->sw | f->mxcsr) & FE_GUEST_ALL; }

static void set_flags(struct cpu_fpu *f, unsigned clear, unsigned set)
{
    clear &= FE_GUEST_ALL;
    set &= FE_GUEST_ALL;
    f->sw = (uint16_t)(f->sw & ~clear);
    f->mxcsr = (f->mxcsr & ~clear) | set;
}

BRIDGE(b_feclearexcept)
{
    struct cpu_fpu f;
    fpu_get(&f);
    set_flags(&f, A(c, 0), 0);
    cpu_fpu_set(&f);
    R32(c, 0);
}

BRIDGE(b_feraiseexcept)
{
    struct cpu_fpu f;
    fpu_get(&f);
    set_flags(&f, 0, A(c, 0));
    cpu_fpu_set(&f);
    R32(c, 0);
}

BRIDGE(b_fegetexceptflag)
{
    struct cpu_fpu f;
    fpu_get(&f);
    if (A(c, 0)) gw16(A(c, 0), (uint16_t)(raised(&f) & A(c, 1)));
    R32(c, 0);
}

BRIDGE(b_fesetexceptflag)
{
    struct cpu_fpu f;
    fpu_get(&f);
    unsigned mask = A(c, 1), flags = A(c, 0) ? gr16(A(c, 0)) : 0;
    set_flags(&f, mask, flags & mask);
    cpu_fpu_set(&f);
    R32(c, 0);
}

BRIDGE(b_fetestexcept)
{
    struct cpu_fpu f;
    fpu_get(&f);
    R32(c, raised(&f) & A(c, 0));
}

BRIDGE(b_fegetround)
{
    struct cpu_fpu f;
    fpu_get(&f);
    R32(c, f.cw & FE_GUEST_ROUND);
}

BRIDGE(b_fesetround)
{
    uint32_t mode = A(c, 0);
    if (mode & ~(uint32_t)FE_GUEST_ROUND) {
        R32(c, (uint32_t)-1);
        return;
    }
    struct cpu_fpu f;
    fpu_get(&f);
    f.cw = (uint16_t)((f.cw & ~FE_GUEST_ROUND) | mode);
    f.mxcsr = (f.mxcsr & ~0x6000u) | ((mode >> 10) << 13);
    cpu_fpu_set(&f);
    R32(c, 0);
}

static void write_env(uint32_t address, const struct cpu_fpu *f)
{
    gw16(address, f->cw);
    gw16(address + 2, f->sw);
    gw32(address + 4, f->mxcsr);
    memset(g2h(address + 8), 0, 8);
}

static void read_env(uint32_t address, struct cpu_fpu *f)
{
    struct cpu_fpu current;
    fpu_get(&current);
    if (address == dfl_env || address == dfl_denorm_env || !address) {
        f->cw = X87_DEFAULT_CW;
        f->sw = 0;
        f->mxcsr = MXCSR_DEFAULT | (address && address == dfl_denorm_env ? MXCSR_FZ_DAZ : 0);
    } else {
        f->cw = gr16(address);
        f->sw = gr16(address + 2);
        f->mxcsr = gr32(address + 4);
    }
    f->sw = (uint16_t)((current.sw & ~0x3fu) | (f->sw & 0x3fu));
}

BRIDGE(b_fegetenv)
{
    struct cpu_fpu f;
    fpu_get(&f);
    if (A(c, 0)) write_env(A(c, 0), &f);
    R32(c, 0);
}

BRIDGE(b_feholdexcept)
{
    struct cpu_fpu f;
    fpu_get(&f);
    if (A(c, 0)) write_env(A(c, 0), &f);
    set_flags(&f, FE_GUEST_ALL, 0);
    f.cw |= 0x3f;
    f.mxcsr |= MXCSR_MASKS;
    cpu_fpu_set(&f);
    R32(c, 0);
}

BRIDGE(b_fesetenv)
{
    struct cpu_fpu f;
    read_env(A(c, 0), &f);
    cpu_fpu_set(&f);
    R32(c, 0);
}

BRIDGE(b_feupdateenv)
{
    struct cpu_fpu f, now;
    fpu_get(&now);
    unsigned pending = raised(&now);
    read_env(A(c, 0), &f);
    set_flags(&f, 0, pending);
    cpu_fpu_set(&f);
    R32(c, 0);
}

static void init_dfl_env(uint32_t address)
{
    dfl_env = address;
    struct cpu_fpu f = {X87_DEFAULT_CW, 0, MXCSR_DEFAULT};
    write_env(address, &f);
}

static void init_dfl_denorm_env(uint32_t address)
{
    dfl_denorm_env = address;
    struct cpu_fpu f = {X87_DEFAULT_CW, 0, MXCSR_DEFAULT | MXCSR_FZ_DAZ};
    write_env(address, &f);
}

static void init_signgam(uint32_t address) { signgam_cell = address; }

BRIDGE(b_math_errhandling) { R32(c, (uint32_t)__math_errhandling()); }

#define LFN(name) BFN("_" #name, b_##name)

static const struct bridge_def defs[] = {
    LFN(acoshl), LFN(acosl), LFN(asinhl), LFN(asinl), LFN(atanhl), LFN(atanl), LFN(cbrtl), LFN(ceill),
    LFN(coshl), LFN(cosl), LFN(erfcl), LFN(erfl), LFN(exp2l), LFN(expl), LFN(expm1l), LFN(fabsl),
    LFN(floorl), LFN(log10l), LFN(log1pl), LFN(log2l), LFN(logbl), LFN(logl), LFN(roundl), LFN(sinhl),
    LFN(sinl), LFN(sqrtl), LFN(tanhl), LFN(tanl), LFN(tgammal), LFN(truncl), LFN(atan2l), LFN(copysignl),
    LFN(fdiml), LFN(fmaxl), LFN(fminl), LFN(fmodl), LFN(hypotl), LFN(powl), LFN(remainderl), LFN(fmal),
    LFN(ldexpl), LFN(scalbnl), LFN(scalblnl), LFN(ilogbl), LFN(frexpl), LFN(modfl), LFN(remquol),
    LFN(lgammal), LFN(nanl), LFN(rintl), LFN(nearbyintl), LFN(lrintl), LFN(llrintl), LFN(lroundl),
    LFN(llroundl), LFN(nexttoward), LFN(nexttowardf), LFN(nexttowardl), LFN(nextafterl), LFN(wcstold),
    LFN(feclearexcept), LFN(feraiseexcept), LFN(fegetexceptflag), LFN(fesetexceptflag), LFN(fetestexcept),
    LFN(fegetround), LFN(fesetround), LFN(fegetenv), LFN(feholdexcept), LFN(fesetenv), LFN(feupdateenv),
    BFN("___math_errhandling", b_math_errhandling),
    BDATA("__FE_DFL_ENV", 16, init_dfl_env),
    BDATA("__FE_DFL_DISABLE_SSE_DENORMS_ENV", 16, init_dfl_denorm_env),
    BDATA("_signgam", 4, init_signgam),
};

void bridge_longdouble_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
