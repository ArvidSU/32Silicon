#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <float.h>

extern int __isnanf(float), __isfinitef(float), __isinff(float), __signbitf(float), __isnand(double), __isfinited(double), __isinfd(double), __fpclassifyd(double);
extern double __powidf2(double, int);
extern float __powisf2(float, int);
extern unsigned long long __fixunsdfdi(double), __fixunssfdi(float);
extern int finite(double);

typedef float (*one)(float);
typedef float (*two)(float, float);

int main(void)
{
    static const struct { const char *name; one f; } ones[] = {{"acosf", acosf}, {"asinf", asinf}, {"atanf", atanf}, {"cosf", cosf}, {"sinf", sinf}, {"tanf", tanf},
        {"expf", expf}, {"exp2f", exp2f}, {"expm1f", expm1f}, {"logf", logf}, {"log2f", log2f}, {"log10f", log10f}, {"log1pf", log1pf}, {"sqrtf", sqrtf},
        {"cbrtf", cbrtf}, {"sinhf", sinhf}, {"coshf", coshf}, {"tanhf", tanhf}, {"asinhf", asinhf}, {"acoshf", acoshf}, {"atanhf", atanhf}, {"ceilf", ceilf},
        {"floorf", floorf}, {"truncf", truncf}, {"rintf", rintf}, {"roundf", roundf}, {"nearbyintf", nearbyintf}, {"logbf", logbf}, {"erff", erff}, {"tgammaf", tgammaf}};
    static const struct { const char *name; two f; } twos[] = {{"atan2f", atan2f}, {"powf", powf}, {"fmodf", fmodf}, {"remainderf", remainderf}, {"hypotf", hypotf},
        {"fmaxf", fmaxf}, {"fminf", fminf}, {"fdimf", fdimf}, {"copysignf", copysignf}, {"nextafterf", nextafterf}};
    static const float values[] = {0, -0.0f, 0.5f, 1, -1, 2.5f, -2.5f, 3.14159274f, 1e-20f, 100.25f, 1e10f};
    for (int k = 0; k < 30; ++k) {
        printf("%s", ones[k].name);
        for (int v = 0; v < 11; ++v) printf(" %.7g", ones[k].f(values[v]));
        printf("\n");
    }
    for (int k = 0; k < 10; ++k) {
        printf("%s", twos[k].name);
        for (int v = 0; v < 11; ++v) printf(" %.7g", twos[k].f(values[v], values[(v * 5 + 2) % 11]));
        printf("\n");
    }
    const float inf = HUGE_VALF, none = nanf("");
    printf("float tests: nan %d %d finite %d %d %d inf %d %d sign %d %d\n", !!__isnanf(none), !!__isnanf(1), !!__isfinitef(inf), !!__isfinitef(1), !!__isfinitef(none), !!__isinff(inf),
           !!__isinff(1), !!__signbitf(-0.0f), !!__signbitf(1));
    printf("double tests: nan %d %d finite %d %d inf %d %d old finite %d %d class", !!__isnand(none), !!__isnand(1), !!__isfinited(inf), !!__isfinited(1), !!__isinfd(-inf), !!__isinfd(1),
           finite(inf), finite(2));
    printf(" %d %d %d %d %d\n", __fpclassifyd(0), __fpclassifyd(1), __fpclassifyd(inf), __fpclassifyd(none), __fpclassifyd(4e-310));
    printf("limits: %g %g %g %g", fmaxf(none, 2), fminf(none, 2), powf(0, 0), powf(-8, 3));
    printf(" %g %g %g\n", fmodf(5, inf), copysignf(3, -0.0f), logf(0));
    printf("integer powers %g %g %g %g\n", __powidf2(1.5, 10), __powidf2(2, -3), __powidf2(7, 0), (double)__powisf2(3, 5));
    printf("to unsigned %llu %llu %llu\n", __fixunsdfdi(1e19), __fixunsdfdi(3.99), __fixunssfdi(1e10f));
    double whole;
    float wholef;
    printf("parts %g %g", modf(-3.25, &whole), whole);
    printf(" %g %g", modff(5.75f, &wholef), wholef);
    int e, q;
    printf(" %g %d", frexpf(48.5f, &e), e);
    printf(" %g", ldexpf(0.75f, 6));
    printf(" %g %d", remquof(29, 3, &q), q & 7);
    printf(" %ld %ld %ld %lld\n", lrintf(2.5f), lroundf(2.5f), lrintf(-3.5f), llroundf(-2.5f));
    volatile float huge = 1e20f, nothing = NAN;
    printf("beyond %ld %ld %lld %lld %lld %lld nan %ld %lld %lld\n", lrintf(huge), lroundf(-huge), llrintf(huge), llroundf(huge), llrintf(-huge), llroundf(-huge),
           lrintf(nothing), llrintf(nothing), llroundf(nothing));
    return 0;
}
