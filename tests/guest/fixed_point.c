// sdk: 10.6
// Fixed point products, quotients and roots at their limits and halves.
#include <Carbon/Carbon.h>
#include <stdio.h>

int main(void)
{
    static const long v[] = {0,          1,         -1,         0x7fff,      0x8000,     0x8001,
                             0xffff,     0x10000,   -0x10000,   0x18000,     -0x18000,   0x1000000,
                             -0x1000000, 0x1234567, 0x40000000, -0x40000000, 0x7fffffff, (long)0x80000000};
    for (int i = 0; i < 18; ++i) {
        printf("%lx:", v[i]);
        for (int j = 0; j < 18; ++j)
            printf(" %lx/%lx/%lx/%lx/%lx", (long)FixMul(v[i], v[j]), (long)FracMul(v[i], v[j]),
                   (long)FixDiv(v[i], v[j]), (long)FracDiv(v[i], v[j]), (long)FixRatio(v[i], v[j]));
        printf("\n");
        printf(" long %lx round %x frac %lx fix %lx sqrt %lx sin %lx cos %lx\n", (long)Fix2Long(v[i]), FixRound(v[i]),
               (long)Fix2Frac(v[i]), (long)Frac2Fix(v[i]), (long)FracSqrt(v[i]), (long)FracSin(v[i]),
               (long)FracCos(v[i]));
    }
    static const Fixed near[] = {0x7fff7fff,        0x7fff8000,        0x7fff8001,       0x7ffeffff,
                                 (Fixed)0x80008000, (Fixed)0x80007fff, (Fixed)0x80000001};
    for (int k = 0; k < 7; ++k)
        printf("%x: %ld %d\n", near[k], (long)Fix2Long(near[k]), FixRound(near[k]));
    static const long halves[][2] = {{1, 0x20000},     {-1, 0x20000},        {3, 0x20000},        {-3, 0x20000},
                                     {1, -0x20000},    {5, 0x40000},         {-5, 0x40000},       {0x7fffffff, 3},
                                     {-0x7fffffff, 7}, {0x7fffffff, 0x8000}, {0x3fffffff, 0x8000}};
    for (int k = 0; k < 11; ++k)
        printf("half %lx/%lx: %lx %lx %lx\n", halves[k][0], halves[k][1], (long)FixDiv(halves[k][0], halves[k][1]),
               (long)FracDiv(halves[k][0], halves[k][1]), (long)FixMul(halves[k][0], halves[k][1]));
    unsigned seed = 12345, sum = 0;
    for (int k = 0; k < 200000; ++k) {
        long a = (seed = seed * 1103515245 + 12345) ^ seed >> 13, b = (seed = seed * 1103515245 + 12345) ^ seed >> 11;
        a >>= (seed >> 16) % 24;
        b >>= (seed >> 21) % 24;
        sum = sum * 31 + FixMul(a, b);
        sum = sum * 31 + FixDiv(a, b);
        sum = sum * 31 + FracMul(a, b);
        sum = sum * 31 + FracDiv(a, b);
        sum = sum * 31 + FixRatio(a, b);
        if (k % 20000 == 0)
            printf("%lx %lx sum %x\n", a, b, sum);
    }
    return 0;
}
