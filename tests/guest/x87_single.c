#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Arithmetic with the x87 unit set to single precision, as DirectX games leave it: every result has 24 bits, also where
   rounding to double first would decide a tie wrongly. */
static const uint16_t single = 0x007f, single_down = 0x047f, extended = 0x037f;

static double hex(uint64_t bits)
{
    double d;
    memcpy(&d, &bits, 8);
    return d;
}

#define OP(name, text) \
    static __attribute__((noinline)) double name(double a, double b, const uint16_t *cw) \
    { \
        double r; \
        __asm__ volatile("fldl %1\n fldcw %3\n " text "\n fldcw %4\n fstpl %0" \
                         : "=m"(r) : "m"(a), "m"(b), "m"(*cw), "m"(extended) : "st"); \
        return r; \
    }
OP(add, "faddl %2") OP(sub, "fsubl %2") OP(rsub, "fsubrl %2") OP(mul, "fmull %2") OP(quo, "fdivl %2") OP(rquo, "fdivrl %2")
OP(root, "fsqrt") OP(regs, "fldl %2\n faddp") OP(twice, "faddl %2\n fmul %%st(0), %%st")

static __attribute__((noinline)) float sum(const float *p, int n)
{
    float r;
    __asm__ volatile("fldcw %3\n fldz\n 1: flds (%1)\n fmuls 4(%1)\n faddp\n addl $4, %1\n decl %2\n jnz 1b\n fldcw %4\n fstps %0"
                     : "=m"(r), "+r"(p), "+r"(n) : "m"(single), "m"(extended) : "cc", "st");
    return r;
}

static uint64_t bits(double d)
{
    uint64_t u;
    memcpy(&u, &d, 8);
    return u;
}

int main(void)
{
    static const struct { const char *name; double (*op)(double, double, const uint16_t *); } ops[] = {
        {"add", add}, {"sub", sub}, {"rsub", rsub}, {"mul", mul}, {"div", quo}, {"rdiv", rquo}, {"sqrt", root}, {"regs", regs}, {"twice", twice}};
    double u = hex(0x3e70000000000000), tiny = hex(0x3c30000000000000); /* 2^-24, 2^-60 */
    double pairs[][2] = {
        {1, u}, {1 + 2 * u, u}, {1, u + tiny}, {1, u - tiny}, {1 + 2 * u, u - tiny}, {-1, -u - tiny}, {1, 3}, {2, 3}, {-7, 3}, {1e30, 3e-30},
        {0, 5}, {-0.0, 5}, {0, -0.0}, {1e300, 1e300}, {-1e300, 1e10}, {hex(0x7ff0000000000000), 2}, {hex(0x47efffffe0000000), hex(0x46efffffe0000000)},
        {hex(0x3fefffffffffffff), 1}, {16777217, 1}, {1.0 / 3, 1.0 / 3}, {hex(0x3690000000000000), 0.5}, {1e-200, 3e-10}, {4, 0}};
    for (unsigned k = 0; k < sizeof(pairs) / sizeof(pairs[0]); ++k)
        for (unsigned o = 0; o < sizeof(ops) / sizeof(ops[0]); ++o) {
            if (o == 5 && pairs[k][0] == 0) continue;
            double near = 0, down = 0;
            for (int turn = 0; turn < 60; ++turn) {
                near = ops[o].op(pairs[k][0], pairs[k][1], &single);
                if (turn % 20 == 19) down = ops[o].op(pairs[k][0], pairs[k][1], &single_down);
            }
            if (near != near || down != down) printf("%u %s nan\n", k, ops[o].name);
            else printf("%u %s %016llx %016llx\n", k, ops[o].name, bits(near), bits(down));
        }
    float v[65];
    for (int k = 0; k < 65; ++k) v[k] = 0.1f * (float)k + 1.0f / (float)(k + 1);
    float r = 0;
    for (int turn = 0; turn < 300; ++turn) r = sum(v, 64);
    printf("%.9g\n", r);
    return 0;
}
