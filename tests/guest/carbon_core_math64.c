// sdk: 10.6
// Math64's long double conversions and the legacy i386 libm entry points.
// Expected results come from the MacOSX10.6.sdk Math64.h, whose own inline definitions
// are plain C casts ("(long double)(value)", "(SInt64)(value)", so conversion to an
// integer truncates toward zero), and from Apple's open-source Libm-315 and the
// remainder(3), tgamma(3), rint(3) and round(3) man pages: drem is remainder, gamma is
// tgamma ("gamma() is the same function as tgamma"), rinttol is lrint and roundtol is
// lround (positive overflow 0x7fffffff, negative overflow and NaN 0x80000000),
// significand is the x87 FXTRACT significand, matherr returns 0, __inf/__inff/__infl
// return +infinity, __nan returns a float quiet NaN, and __fpclassify classifies a long
// double with the FP_* values of the i386 math.h. Only values exact in a double are
// used, because the interpreter's x87 registers hold doubles.
// The Math64 functions are called through parenthesized names so the header's macros
// do not replace the calls. See docs/specs/carbon-core.md, Phase 1 and Phase 5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <float.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    printf("SInt64ToLongDouble %.1f %.1f %.1f\n", (double)(SInt64ToLongDouble)(-9007199254740992LL),
           (double)(SInt64ToLongDouble)(123456789012LL), (double)(SInt64ToLongDouble)(0));
    printf("UInt64ToLongDouble %.1f %.1f\n", (double)(UInt64ToLongDouble)(0x8000000000000000ULL),
           (double)(UInt64ToLongDouble)(12884901888ULL));
    printf("LongDoubleToSInt64 %lld %lld %lld\n", (long long)(LongDoubleToSInt64)(-2.75L),
           (long long)(LongDoubleToSInt64)(1e15L), (long long)(LongDoubleToSInt64)(2.9999L));
    printf("LongDoubleToUInt64 %llu %llu\n", (unsigned long long)(LongDoubleToUInt64)(18446744073709549568.0L),
           (unsigned long long)(LongDoubleToUInt64)(3.9L));
    SInt64 v = -123456789;
    printf("round trip %d\n", (LongDoubleToSInt64)((SInt64ToLongDouble)(v)) == v);

    printf("drem %.1f %.1f %.1f %.1f\n", drem(5.0, 3.0), drem(7.0, 2.0), drem(-5.0, 3.0), drem(5.5, 2.0));
    double bad = drem(1.0, 0.0);
    printf("drem by zero is nan %d\n", bad != bad);
    printf("gamma %.1f %.6f %.6f\n", gamma(5.0), gamma(0.5), gamma(-0.5));
    double pole = gamma(-1.0);
    printf("gamma of -1 is nan %d\n", pole != pole);
    printf("rinttol %ld %ld %ld %ld\n", rinttol(2.5), rinttol(3.5), rinttol(-2.5), rinttol(-3.7));
    printf("rinttol overflow %ld %ld nan %ld\n", rinttol(3e10), rinttol(-3e10), rinttol(nan("")));
    printf("roundtol %ld %ld %ld %ld\n", roundtol(2.5), roundtol(-2.5), roundtol(2.4), roundtol(-0.5));
    printf("roundtol overflow %ld %ld nan %ld\n", roundtol(3e10), roundtol(-3e10), roundtol(nan("")));
    printf("significand %.4f %.4f %.16f\n", significand(12.0), significand(-0.375), significand(1e-310));
    double s0 = significand(0.0), sinf_ = significand(HUGE_VAL);
    printf("significand of zero %.1f, of infinity infinite %d\n", s0, sinf_ > DBL_MAX);
    struct exception e = {DOMAIN, "log", -1.0, 0.0, 0.0};
    printf("matherr %d\n", matherr(&e));

    double inf = __inf();
    float inff = __inff();
    long double infl = __infl();
    float qnan = __nan();
    printf("infinities %d %d %d, positive %d %d %d\n", inf > DBL_MAX, inff > FLT_MAX, infl > DBL_MAX, inf > 0,
           inff > 0, infl > 0);
    printf("nan %d\n", qnan != qnan);
    long double one = 1.0L, zero = 0.0L, minus = -4.5L;
    printf("fpclassify long double: normal %d zero %d infinite %d nan %d negative normal %d\n", __fpclassify(one) == FP_NORMAL,
           __fpclassify(zero) == FP_ZERO, __fpclassify(infl) == FP_INFINITE, __fpclassify((long double)qnan) == FP_NAN,
           __fpclassify(minus) == FP_NORMAL);
    printf("values %d %d %d %d\n", __fpclassify(one), __fpclassify(zero), __fpclassify(infl),
           __fpclassify((long double)qnan));
    return 0;
}
