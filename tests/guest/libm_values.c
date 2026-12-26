// sdk: 10.6
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t seed;

static double between(double lo, double hi) {
    seed = seed * 1664525u + 1013904223u;
    uint32_t a = seed;
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * ((a >> 5) * 67108864.0 + (seed >> 6)) / 9007199254740992.0;
}

static uint64_t bits(double x) {
    uint64_t u;
    memcpy(&u, &x, 8);
    return x != x ? 0x7ff8000000000000ull : u;
}

static uint32_t bitsf(float x) {
    uint32_t u;
    memcpy(&u, &x, 4);
    return x != x ? 0x7fc00000u : u;
}

static const double special[] = {0.0, -0.0, 0.5, -0.5, 1.0, -1.0, 2.0, 1e-300, 1e300, 1e5, INFINITY, -INFINITY, NAN, 0.1, 3.14159265358979312, 1e22};
#define COUNT(a) (int)(sizeof(a) / sizeof *(a))

struct one { const char *name; double (*d)(double); float (*f)(float); double lo, hi; int exact; };
struct two { const char *name; double (*d)(double, double); float (*f)(float, float); double lo, hi, lo2, hi2; int exact; };

#define ONE(n, lo, hi) {#n, n, n##f, lo, hi, 0}
#define TWO(n, lo, hi, lo2, hi2) {#n, n, n##f, lo, hi, lo2, hi2, 0}
#define EXACT(n, lo, hi) {#n, n, n##f, lo, hi, 1}
#define EXACT2(n, lo, hi, lo2, hi2) {#n, n, n##f, lo, hi, lo2, hi2, 1}

static const struct one ones[] = {
    ONE(sin, -10, 10), ONE(cos, -10, 10), ONE(tan, -10, 10), ONE(asin, -1, 1), ONE(acos, -1, 1), ONE(atan, -10, 10),
    ONE(sinh, -10, 10), ONE(cosh, -10, 10), ONE(tanh, -3, 3), ONE(asinh, -10, 10), ONE(acosh, 1, 100), ONE(atanh, -1, 1),
    ONE(exp, -20, 20), ONE(exp2, -20, 20), ONE(expm1, -3, 3), ONE(log, 0, 1000), ONE(log2, 0, 1000), ONE(log10, 0, 1000),
    ONE(log1p, -1, 10), EXACT(sqrt, 0, 1000), ONE(cbrt, -1000, 1000), EXACT(floor, -1000, 1000), EXACT(ceil, -1000, 1000),
    EXACT(round, -1000, 1000), EXACT(trunc, -1000, 1000), EXACT(rint, -1000, 1000), EXACT(nearbyint, -1000, 1000), EXACT(fabs, -10, 10),
    ONE(erf, -3, 3), ONE(erfc, -3, 3), ONE(tgamma, 0, 20), ONE(lgamma, 0, 100), EXACT(logb, 0, 1000),
};
static const struct one wide[] = {ONE(sin, -1e6, 1e6), ONE(cos, -1e6, 1e6), ONE(tan, -1e6, 1e6), ONE(exp, -700, 700), ONE(log, 0, 1e-3)};
static const struct two twos[] = {
    TWO(pow, 0, 100, -5, 5), TWO(atan2, -10, 10, -10, 10), EXACT2(fmod, -1000, 1000, 0.1, 10), TWO(hypot, -100, 100, -100, 100),
    EXACT2(remainder, -1000, 1000, 0.1, 10), EXACT2(fmax, -1, 1, -1, 1), EXACT2(fmin, -1, 1, -1, 1), EXACT2(copysign, -1, 1, -1, 1),
    EXACT2(nextafter, -1, 1, -1, 1), EXACT2(fdim, -1, 1, -1, 1),
};

static void show(double x, int exact) {
    if (exact)
        printf(" %llx", bits(x));
    else
        printf(" %.11g", x);
}

static void showf(float x, int exact) {
    if (exact)
        printf(" %x", bitsf(x));
    else
        printf(" %.5g", x);
}

static void run_one(const char *label, const struct one *t) {
    double (*volatile d)(double) = t->d;
    float (*volatile f)(float) = t->f;
    printf("%s%s:", label, t->name);
    for (int i = 0; i < COUNT(special); i++)
        show(d(special[i]), t->exact);
    printf("\n%s%sf:", label, t->name);
    for (int i = 0; i < COUNT(special); i++)
        showf(f((float)special[i]), t->exact);
    seed = 1;
    for (int i = 0; i < 48; i++) {
        double x = between(t->lo, t->hi);
        if (i % 8 == 0)
            printf("\n ");
        show(d(x), t->exact);
        showf(f((float)x), t->exact);
    }
    printf("\n");
}

static void run_two(const struct two *t) {
    double (*volatile d)(double, double) = t->d;
    float (*volatile f)(float, float) = t->f;
    static const int pairs[][2] = {{0, 0}, {0, 1}, {1, 0}, {4, 0}, {12, 0}, {12, 4}, {4, 12}, {10, 0}, {11, 4}, {5, 2}, {0, 5}, {6, 10}, {2, 11}, {13, 2}};
    printf("%s:", t->name);
    for (int i = 0; i < COUNT(pairs); i++)
        show(d(special[pairs[i][0]], special[pairs[i][1]]), t->exact);
    printf("\n%sf:", t->name);
    for (int i = 0; i < COUNT(pairs); i++)
        showf(f((float)special[pairs[i][0]], (float)special[pairs[i][1]]), t->exact);
    seed = 1;
    for (int i = 0; i < 48; i++) {
        double x = between(t->lo, t->hi), x2 = between(t->lo2, t->hi2);
        if (i % 8 == 0)
            printf("\n ");
        show(d(x, x2), t->exact);
        showf(f((float)x, (float)x2), t->exact);
    }
    printf("\n");
}

int main(void) {
    for (int i = 0; i < COUNT(ones); i++)
        run_one("", &ones[i]);
    for (int i = 0; i < COUNT(wide); i++)
        run_one("wide ", &wide[i]);
    for (int i = 0; i < COUNT(twos); i++)
        run_two(&twos[i]);
    double (*volatile fr)(double, int *) = frexp;
    double (*volatile ld)(double, int) = ldexp, (*volatile sb)(double, int) = scalbn;
    double (*volatile mo)(double, double *) = modf;
    float (*volatile frf)(float, int *) = frexpf, (*volatile ldf)(float, int) = ldexpf, (*volatile mof)(float, float *) = modff;
    long (*volatile lr)(double) = lrint, (*volatile lro)(double) = lround;
    long (*volatile lrf)(float) = lrintf, (*volatile lrof)(float) = lroundf;
    int (*volatile il)(double) = ilogb;
    long long (*volatile llr)(double) = llrint, (*volatile llro)(double) = llround;
    for (int i = 0; i < COUNT(special); i++) {
        double x = special[i], whole = 9;
        float wholef = 9;
        int e = 77, ef = 77;
        uint64_t a = bits(fr(x, &e));
        uint32_t af = bitsf(frf((float)x, &ef));
        if (x != x || x - x != 0)
            e = ef = 0;
        uint64_t m = bits(mo(x, &whole));
        uint32_t mf = bitsf(mof((float)x, &wholef));
        printf("%llx: frexp %llx %d %x %d ldexp %llx %x scalbn %llx modf %llx %llx %x %x ilogb %d\n", bits(x), a, e, af, ef, bits(ld(x, 3)),
               bitsf(ldf((float)x, 3)), bits(sb(x, -4)), m, bits(whole), mf, bitsf(wholef), il(x));
        printf("  lrint %ld %ld lround %ld %ld llrint %lld llround %lld\n", lr(x), lrf((float)x), lro(x), lrof((float)x), llr(x), llro(x));
    }
    static const double halves[] = {0.5, 1.5, 2.5, -0.5, -1.5, -2.5, 2147483646.5, 2147483647.0, 2147483648.0, -2147483648.0, -2147483649.0, 0.49999999999999994};
    for (int i = 0; i < COUNT(halves); i++)
        printf("%.17g: lrint %ld lround %ld rint %g round %g\n", halves[i], lr(halves[i]), lro(halves[i]), rint(halves[i]), round(halves[i]));
    return 0;
}
