// sdk: 10.6
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static volatile long double one = 1.0L, two = 2.0L, half = 0.5L, third = 1.0L / 3.0L;

typedef long double (*f1_t)(long double);
typedef long double (*f2_t)(long double, long double);

#define SHOW1(f, x) do { f1_t volatile p = f; printf("%-10s %.12Lg\n", #f, p(x)); } while (0)
#define SHOW2(f, x, y) do { f2_t volatile p = f; printf("%-10s %.12Lg\n", #f, p(x, y)); } while (0)
#define CALL(f) (*(__typeof__(&f) volatile *)&(__typeof__(&f)){f})

int main(void)
{
    SHOW1(acoshl, two); SHOW1(acosl, half); SHOW1(asinhl, two); SHOW1(asinl, half);
    SHOW1(atanhl, half); SHOW1(atanl, two); SHOW1(cbrtl, 27.0L); SHOW1(ceill, -2.5L);
    SHOW1(coshl, one); SHOW1(cosl, one); SHOW1(erfcl, half); SHOW1(erfl, half);
    SHOW1(exp2l, 10.0L); SHOW1(expl, one); SHOW1(expm1l, 1e-10L); SHOW1(fabsl, -3.25L);
    SHOW1(floorl, -2.5L); SHOW1(log10l, 1000.0L); SHOW1(log1pl, 1.5L); SHOW1(log2l, 1024.0L);
    SHOW1(logbl, 1000.0L); SHOW1(logl, 10.0L); SHOW1(roundl, 2.5L); SHOW1(sinhl, one);
    SHOW1(sinl, one); SHOW1(sqrtl, two); SHOW1(tanhl, half); SHOW1(tanl, one);
    SHOW1(tgammal, 5.5L); SHOW1(truncl, -2.75L);
    SHOW2(atan2l, one, two); SHOW2(copysignl, 3.0L, -one); SHOW2(fdiml, 5.0L, two);
    SHOW2(fmaxl, one, two); SHOW2(fminl, one, two); SHOW2(fmodl, 10.0L, 3.0L);
    SHOW2(hypotl, 3.0L, 4.0L); SHOW2(powl, two, 0.5L); SHOW2(remainderl, 10.0L, 3.0L);
    printf("%-10s %.12Lg\n", "fmal", CALL(fmal)(two, 3.0L, one));
    printf("%-10s %.12Lg\n", "ldexpl", CALL(ldexpl)(3.0L, 4));
    printf("%-10s %.12Lg\n", "scalbnl", CALL(scalbnl)(3.0L, -2));
    printf("%-10s %.12Lg\n", "scalblnl", CALL(scalblnl)(3.0L, 3L));
    printf("%-10s %d\n", "ilogbl", CALL(ilogbl)(1000.0L));
    int e = 0;
    long double m = CALL(frexpl)(48.0L, &e);
    printf("frexpl     %.12Lg %d\n", m, e);
    long double whole = 0;
    long double frac = CALL(modfl)(-7.25L, &whole);
    printf("modfl      %.12Lg %.12Lg\n", frac, whole);
    int quo = 0;
    long double rem = CALL(remquol)(29.0L, 3.0L, &quo);
    printf("remquol    %.12Lg %d\n", rem, quo & 7);
    printf("lgammal    %.12Lg sign %d\n", CALL(lgammal)(-2.5L), signgam);
    printf("lgammal    %.12Lg sign %d\n", CALL(lgammal)(4.0L), signgam);
    printf("nanl       %d\n", isnan(CALL(nanl)("")));
    printf("lroundl    %ld %ld\n", CALL(lroundl)(2.5L), CALL(lroundl)(-2.5L));
    printf("llroundl   %lld\n", CALL(llroundl)(-12345678901.5L));
    printf("lrintl big %ld\n", CALL(lrintl)(1e20L));

    printf("rounding default: %.1Lf %.1Lf %ld %lld\n", CALL(rintl)(2.5L), CALL(nearbyintl)(-3.5L), CALL(lrintl)(2.5L), CALL(llrintl)(3.5L));
    CALL(fesetround)(FE_UPWARD);
    printf("rounding up: %d %.1Lf %.1Lf %ld %lld\n", CALL(fegetround)() == FE_UPWARD, CALL(rintl)(2.1L), CALL(nearbyintl)(-3.5L),
           CALL(lrintl)(-2.5L), CALL(llrintl)(3.1L));
    CALL(fesetround)(FE_DOWNWARD);
    printf("rounding down: %d %.1Lf %ld\n", CALL(fegetround)() == FE_DOWNWARD, CALL(rintl)(2.9L), CALL(lrintl)(-2.1L));
    CALL(fesetround)(FE_TOWARDZERO);
    printf("rounding zero: %d %.1Lf %ld\n", CALL(fegetround)() == FE_TOWARDZERO, CALL(rintl)(-2.9L), CALL(lrintl)(2.9L));
    printf("bad mode: %d\n", CALL(fesetround)(12345) != 0);
    fenv_t saved;
    CALL(fegetenv)(&saved);
    CALL(fesetenv)(FE_DFL_ENV);
    printf("after default env: %d\n", CALL(fegetround)() == FE_TONEAREST);
    CALL(fesetenv)(&saved);
    printf("restored env: %d\n", CALL(fegetround)() == FE_TOWARDZERO);
    CALL(fesetround)(FE_TONEAREST);

    CALL(feclearexcept)(FE_ALL_EXCEPT);
    printf("flags clear: %d\n", CALL(fetestexcept)(FE_ALL_EXCEPT));
    CALL(feraiseexcept)(FE_OVERFLOW | FE_INEXACT);
    printf("raised: overflow %d inexact %d invalid %d\n", CALL(fetestexcept)(FE_OVERFLOW) != 0,
           CALL(fetestexcept)(FE_INEXACT) != 0, CALL(fetestexcept)(FE_INVALID) != 0);
    fexcept_t flags;
    CALL(fegetexceptflag)(&flags, FE_OVERFLOW);
    CALL(feclearexcept)(FE_ALL_EXCEPT);
    printf("cleared: %d\n", CALL(fetestexcept)(FE_OVERFLOW) != 0);
    CALL(fesetexceptflag)(&flags, FE_OVERFLOW);
    printf("restored flag: %d\n", CALL(fetestexcept)(FE_OVERFLOW) != 0);
    fenv_t held;
    CALL(feholdexcept)(&held);
    printf("held clears: %d\n", CALL(fetestexcept)(FE_OVERFLOW) != 0);
    CALL(feraiseexcept)(FE_DIVBYZERO);
    CALL(feupdateenv)(&held);
    printf("update merges: overflow %d divbyzero %d\n", CALL(fetestexcept)(FE_OVERFLOW) != 0,
           CALL(fetestexcept)(FE_DIVBYZERO) != 0);
    CALL(feclearexcept)(FE_ALL_EXCEPT);

    printf("nexttoward up %d\n", CALL(nexttoward)(1.0, 2.0L) > 1.0);
    printf("nexttoward same %d\n", CALL(nexttoward)(1.0, 1.0L) == 1.0);
    printf("nexttowardf down %d\n", CALL(nexttowardf)(1.0f, 0.0L) < 1.0f);
    printf("nexttowardl up %d\n", CALL(nexttowardl)(1.0L, 2.0L) > 1.0L);
    printf("nextafterl down %d\n", CALL(nextafterl)(1.0L, 0.0L) < 1.0L);
    printf("nextafterl zero %d\n", CALL(nextafterl)(0.0L, 1.0L) > 0.0L);

    wchar_t *end = NULL;
    long double parsed = CALL(wcstold)(L"  -1.25e3xyz", &end);
    printf("wcstold    %.12Lg rest %ls\n", parsed, end);
    printf("third      %.12Lg\n", third * 3.0L);
    printf("math_errhandling %d\n", math_errhandling);
    return 0;
}
