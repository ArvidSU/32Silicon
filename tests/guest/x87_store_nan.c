#include <stdint.h>
#include <stdio.h>

/* A signalling NaN that fldt left on the stack stays one there; every store of it to 32 or 64 bits writes the quiet
   NaN and raises IE, also when an earlier store of the same slot has done so. */
static const uint8_t snan[10] = {1, 0, 0, 0, 0, 8, 0, 0x80, 0xff, 0x7f};
static uint8_t left[10];
static uint64_t d[3];
static uint32_t f[3];
static uint16_t sw, between;

#define RUN(name, text) do { \
        for (int k = 0; k < 3; ++k) { \
            for (int n = 0; n < 3; ++n) d[n] = f[n] = 0, between = 0; \
            __asm__ volatile("fninit\n fldt %8\n " text "\n fnstsw %6\n fstpt %7\n fninit" \
                             : "=m"(d[0]), "=m"(d[1]), "=m"(d[2]), "=m"(f[0]), "=m"(f[1]), "=m"(f[2]), "=m"(sw), "=m"(left) : "m"(snan), "m"(between)); \
        } \
        printf("%s: %016llx %016llx %016llx %08x %08x %08x sw %04x %04x left ", name, (unsigned long long)d[0], (unsigned long long)d[1], \
               (unsigned long long)d[2], f[0], f[1], f[2], between, sw); \
        for (int k = 9; k >= 0; --k) printf("%02x", left[k]); \
        printf("\n"); \
    } while (0)

int main(void)
{
    RUN("doubles", "fstl %0\n fstl %1\n fstl %2");
    RUN("floats", "fsts %3\n fsts %4\n fsts %5");
    RUN("float, double", "fsts %3\n fstl %0\n fsts %4\n fstl %1");
    RUN("copy", "fstl %0\n fld %%st(0)\n fstl %1\n fstpl %2");
    RUN("exchange", "fstl %0\n fld1\n fxch\n fstl %1\n fsts %3\n fxch\n fstpl %2");
    RUN("sign", "fstl %0\n fchs\n fstl %1\n fabs\n fstl %2\n fsts %3");
    RUN("status between", "fstl %0\n fnstsw %9\n fnclex\n fstl %1");
    RUN("sum", "fstl %0\n fld1\n fadd %%st(1), %%st\n fstl %1\n fstpl %2");
    return 0;
}
