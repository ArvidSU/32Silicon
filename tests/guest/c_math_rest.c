// sdk: 10.6
#include <complex.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int __isnormald(double), __isnormalf(float), __signbitd(double);

/* four figures of a float function, more of a long double one: the last digits differ from one library to the next */
static void f(const char *name, float complex z) { printf("%s %.4g %.4g\n", name, crealf(z) + 0.0f, cimagf(z) + 0.0f); }
static void l(const char *name, long double complex z) { printf("%s %.12Lg %.12Lg\n", name, creall(z) + 0.0L, cimagl(z) + 0.0L); }
#define F(call) f(#call, call);
#define L(call) l(#call, call);

static void complexes(void)
{
    float complex z = 0.5f + 0.25f * I, w = -1.5f + 2.0f * I;
    F(cabsf(z)) F(cargf(w)) F(conjf(z)) F(cprojf(w)) F(csqrtf(w)) F(cexpf(z)) F(clogf(w)) F(csinf(z)) F(ccosf(z)) F(ctanf(z)) F(casinf(z)) F(cacosf(z)) F(catanf(z))
    F(csinhf(z)) F(ccoshf(z)) F(ctanhf(z)) F(casinhf(z)) F(cacoshf(w)) F(catanhf(z)) F(cpowf(z, w)) F(cprojf(INFINITY + 3 * I))
    long double complex zl = 0.5L + 0.25L * I, wl = -1.5L + 2.0L * I;
    L(cabsl(zl)) L(cargl(wl)) L(conjl(zl)) L(cprojl(wl)) L(csqrtl(wl)) L(cexpl(zl)) L(clogl(wl)) L(csinl(zl)) L(ccosl(zl)) L(ctanl(zl)) L(casinl(zl)) L(cacosl(zl)) L(catanl(zl))
    L(csinhl(zl)) L(ccoshl(zl)) L(ctanhl(zl)) L(casinhl(zl)) L(cacoshl(wl)) L(catanhl(zl)) L(cpowl(zl, wl))
}

static void reals(void)
{
    static const double x[] = {0, 0.5, 1, 2.5, 10};
    for (int k = 0; k < 5; ++k)
        printf("bessel %g: %.10g %.10g %.10g %.10g %.10g %.10g\n", x[k], j0(x[k]), j1(x[k]), jn(3, x[k]), k ? y0(x[k]) : 0, k ? y1(x[k]) : 0, k ? yn(2, x[k]) : 0);
    printf("fma %g %g erfcf %.5g %.5g lgammaf %.5g %.5g sign %d\n", fma(2, 3, 4), fma(1e308, 10, -INFINITY), erfcf(0.5f), erfcf(-2), lgammaf(4.5f), lgammaf(-0.5f), signgam);
    printf("ilogbf %d %d %d %d %d ilogb %d %d\n", ilogbf(0.75f), ilogbf(1000), ilogbf(0), ilogbf(INFINITY), ilogbf(NAN), ilogb(0), ilogb(5e-324));
    printf("scalb %g %g scalbln %g %g scalbnf %g %g scalblnf %g\n", scalb(3, 2), scalb(3, -2), scalbln(1, 1000), scalbln(1, 5000), scalbnf(1.5f, 3), scalbnf(1, -200), scalblnf(1.5f, 4));
    static const double r[] = {0.5, 1.5, 2.5, -0.5, -2.5, 2147483647.4, 2147483648.0, -2147483648.5, 3e9, 1e19, INFINITY, NAN};
    for (int k = 0; k < 12; ++k)
        printf("%g: lrint %ld %ld llrint %lld %lld lround %ld %ld llround %lld rint %g nearbyint %g\n", r[k], lrint(r[k]), lrintf((float)r[k]), llrint(r[k]), llrintf((float)r[k]), lround(r[k]), lroundf((float)r[k]),
               llround(r[k]), rint(r[k]), nearbyint(r[k]));
    static const int modes[] = {FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    for (int k = 0; k < 3; ++k) {
        fesetround(modes[k]);
        volatile double a = 1.5, b = -1.5;
        long up = lrint(a), down = lrint(b);
        long long wide = llrintf(2.5f);
        double plain = rint(a), other = nearbyint(b);
        fesetround(FE_TONEAREST);
        printf("rounding %x: %ld %ld %lld %g %g\n", modes[k], up, down, wide, plain, other);
    }
    printf("isinf %d %d %d isnormal %d %d classify %d %d %d signbit %d %d\n", isinf(INFINITY) != 0, isinf(-INFINITY) != 0, isinf(1.0), __isnormald(1) != 0, __isnormalf(1e-40f), __fpclassifyf(0), __fpclassifyf(NAN) == FP_NAN,
           __fpclassifyf(1e-40f) == FP_SUBNORMAL, __signbitd(-0.0) != 0, __signbitd(1));
}

extern long long __ashldi3(long long, int), __ashrdi3(long long, int), __lshrdi3(long long, int), __divdi3(long long, long long), __moddi3(long long, long long), __muldi3(long long, long long), __negdi2(long long), __fixdfdi(double), __fixsfdi(float);
extern unsigned long long __udivdi3(unsigned long long, unsigned long long), __umoddi3(unsigned long long, unsigned long long), __udivmoddi4(unsigned long long, unsigned long long, unsigned long long *), __fixunsdfdi(double);
extern int __clzsi2(int), __ctzsi2(int), __popcountsi2(int), __popcountdi2(long long), __cmpdi2(long long, long long), __ucmpdi2(unsigned long long, unsigned long long);
extern unsigned __fixunsdfsi(double), __fixunssfsi(float);
extern double __floatdidf(long long), __floatundidf(unsigned long long);
extern float __floatdisf(long long), __floatundisf(unsigned long long);

static void helpers(void)
{
    long long a = -1234567890123456789LL, b = 987654321;
    unsigned long long rest = 0;
    printf("shifts %llx %llx %llx %llx\n", __ashldi3(a, 7), __ashrdi3(a, 40), __lshrdi3(a, 40), __ashldi3(1, 63));
    printf("divide %lld %lld %llu %llu %llu", __divdi3(a, b), __moddi3(a, b), __udivdi3(a, b), __umoddi3(a, b), __udivmoddi4(a, b, &rest));
    printf(" rest %llu multiply %lld negate %lld\n", rest, __muldi3(a, b), __negdi2(a));
    printf("bits %d %d %d %d compare %d %d %d %d\n", __clzsi2(0x1000), __ctzsi2(0x1000), __popcountsi2(0xff0f), __popcountdi2(a), __cmpdi2(a, b), __cmpdi2(b, b), __ucmpdi2(a, b), __ucmpdi2(1, 2));
    printf("to integer %lld %lld %u %u\n", __fixdfdi(-1e15), __fixsfdi(-1e15f), __fixunsdfsi(4e9), __fixunssfsi(3e9f));
    printf("from integer %.17g %.17g %.9g %.9g\n", __floatdidf(a), __floatundidf(a), __floatdisf(a), __floatundisf(a));
}

static void randoms(void)
{
    unsigned short state[3] = {1, 2, 3}, seven[7] = {4, 5, 6, 0xe66d, 5, 0xb, 0};
    printf("erand48 %.10f nrand48 %ld jrand48 %ld", erand48(state), nrand48(state), jrand48(state));
    printf(" state %d %d %d\n", state[0], state[1], state[2]);
    srand48(42);
    printf("mrand48 %ld drand48 %.10f", mrand48(), drand48());
    lcong48(seven);
    printf(" lcong48 %ld %ld", lrand48(), mrand48());
    unsigned short *old = seed48(state);
    printf(" seed48 %d %d %d %ld\n", old[0], old[1], old[2], lrand48());
    arc4random_stir();
    unsigned char dat[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    arc4random_addrandom(dat, 8);
    sranddev();
    printf("in range %d\n", rand() >= 0);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    complexes();
    reals();
    helpers();
    randoms();
    return 0;
}
