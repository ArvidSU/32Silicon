#include <complex.h>
#include <math.h>
#include <stdio.h>

double lgamma_r(double, int *);
float lgammaf_r(float, int *);
long double lgammal_r(long double, int *);

static void z(const char *name, double complex v) { printf("%s %.10g %.10g\n", name, creal(v), cimag(v)); }
static void f(const char *name, float complex v) { printf("%s %.5g %.5g\n", name, crealf(v), cimagf(v)); }
static void l(const char *name, long double complex v) { printf("%s %.10Lg %.10Lg\n", name, creall(v), cimagl(v)); }

#define ONE(name) z(#name, name(a)); f(#name "f", name##f(b)); l(#name "l", name##l(d));
#define REAL(name) printf(#name " %.10g %.5g %.10Lg\n", name(a), name##f(b), name##l(d));

static void run(double x, double y)
{
    volatile double vx = x, vy = y;
    double complex a = vx + vy * I;
    float complex b = (float)vx + (float)vy * I;
    long double complex d = (long double)vx + (long double)vy * I;
    printf("-- %g %g\n", x, y);
    ONE(cacos) ONE(cacosh) ONE(casin) ONE(casinh) ONE(catan) ONE(catanh)
    ONE(ccos) ONE(ccosh) ONE(cexp) ONE(clog) ONE(conj) ONE(cproj)
    ONE(csin) ONE(csinh) ONE(csqrt) ONE(ctan) ONE(ctanh)
    REAL(cabs) REAL(carg) REAL(creal) REAL(cimag)
    z("cpow", cpow(a, a));
    f("cpowf", cpowf(b, 2 + 1 * I));
    l("cpowl", cpowl(d, d));
}

int main(void)
{
    run(0.5, 0.25);
    run(-1.5, 2);
    run(3, -4);
    double in[] = {0.5, 3, -0.5, -1.5, 10};
    for (int k = 0; k < 5; ++k) {
        int sign = 7, signf = 7, signl = 7;
        volatile double x = in[k];
        double r = lgamma_r(x, &sign);
        printf("lgamma_r %.10g %d", r, sign);
        r = lgammaf_r((float)x, &signf);
        printf(" %.5g %d", r, signf);
        long double rl = lgammal_r(x, &signl);
        printf(" %.10Lg %d\n", rl, signl);
    }
    return 0;
}
