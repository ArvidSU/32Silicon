#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Loops that keep x87 values on the stack, entered with signalling NaNs an image left there: the stores in the loop
   quiet them and raise IE each time round, also after the loops have run on numbers. */
static uint8_t image[108];
static uint64_t out[32];

static void set(unsigned slot, uint64_t mantissa, unsigned exponent)
{
    memcpy(image + 28 + 10 * slot, &mantissa, 8);
    image[36 + 10 * slot] = (uint8_t)exponent;
    image[37 + 10 * slot] = (uint8_t)(exponent >> 8);
}

static unsigned stores(int count)
{
    uint16_t sw;
    uint64_t *p = out;
    __asm__ volatile("frstor %3\n"
                     "1: fstl (%1)\n fxch\n fsts 8(%1)\n addl $16, %1\n decl %2\n jnz 1b\n"
                     "fnstsw %0\n fnsave %3\n fninit" : "=m"(sw), "+r"(p), "+r"(count), "+m"(image) : : "memory", "cc");
    return sw;
}

static unsigned copies(int count)
{
    uint16_t sw;
    uint64_t *p = out;
    __asm__ volatile("frstor %3\n"
                     "1: fld %%st(1)\n fstpl (%1)\n fld %%st(0)\n fstps 8(%1)\n addl $16, %1\n decl %2\n jnz 1b\n"
                     "fnstsw %0\n fnsave %3\n fninit" : "=m"(sw), "+r"(p), "+r"(count), "+m"(image) : : "memory", "cc");
    return sw;
}

static unsigned run(unsigned (*loop)(int), int nan)
{
    __asm__ volatile("fninit\n fld1\n fldpi\n fnsave %0" : "=m"(image));
    if (nan & 1) set(0, UINT64_C(0x8000000000000800) | (uint64_t)nan << 40, 0x7fff);
    if (nan & 2) set(1, UINT64_C(0xa000000000001000), 0xffff);
    memset(out, 0, sizeof(out));
    return loop(3);
}

int main(void)
{
    static unsigned (*const loops[])(int) = {stores, copies};
    for (unsigned l = 0; l < 2; ++l) {
        for (int k = 0; k < 2000; ++k) run(loops[l], 0);
        for (int nan = 0; nan < 4; ++nan) {
            unsigned sw = run(loops[l], nan);
            printf("%s %d: sw %04x", l ? "copies" : "stores", nan, sw);
            for (int k = 0; k < 6; ++k) printf(" %016llx", (unsigned long long)out[k]);
            printf("\n  left");
            for (int s = 0; s < 2; ++s) {
                for (int k = 9; k >= 0; --k) printf("%02x", image[28 + 10 * s + k]);
                printf(" ");
            }
            printf("\n");
        }
    }
    return 0;
}
