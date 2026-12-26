#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <xmmintrin.h>

/* rcp and rsqrt for every sign, exponent and leading 11 bits of the operand, in the rounding and denormal modes, against
   the tables Intel's processors follow */
static uint16_t rcp_table[2048], rsqrt_table[2048];

static uint32_t rcp(uint32_t a)
{
    uint32_t s = a & 0x80000000u, e = (a >> 23) & 0xff;
    if (e == 0xff && (a & 0x7fffff)) return a | 0x400000;
    if (!e) return s | 0x7f800000;
    if (e >= 253) return s;
    return s | (253 - e) << 23 | (uint32_t)rcp_table[(a >> 12) & 0x7ff] << 11;
}

static uint32_t rsqrt(uint32_t a)
{
    uint32_t e = (a >> 23) & 0xff;
    if (e == 0xff && (a & 0x7fffff)) return a | 0x400000;
    if (!e) return (a & 0x80000000u) | 0x7f800000;
    if (a >> 31) return 0xffc00000;
    if (e == 0xff) return 0;
    uint32_t odd = !(e & 1);
    return (uint32_t)(126 - ((int)e - 127 - (int)odd) / 2) << 23 | (uint32_t)rsqrt_table[odd << 10 | ((a >> 13) & 0x3ff)] << 11;
}

static uint32_t in[4] __attribute__((aligned(16))), out[4] __attribute__((aligned(16)));

static __attribute__((noinline)) unsigned run(uint32_t mode, int scalar)
{
    unsigned bad = 0;
    uint32_t low = 12345;
    for (uint32_t k = 0; k < 1u << 20; k += 4) {
        for (uint32_t n = 0; n < 4; ++n) {
            low = low * 1664525u + 1013904223u;
            /* neighbours of one lane's operand, or operands from everywhere */
            in[n] = ((k & 0x10000) ? k + n : (k + n) * 262147u) << 12 | low >> 20;
        }
        _mm_setcsr(mode);
        __m128 v = _mm_load_ps((float *)in), rc, rs;
        if (scalar) rc = _mm_rcp_ss(v), rs = _mm_rsqrt_ss(v);
        else rc = _mm_rcp_ps(v), rs = _mm_rsqrt_ps(v);
        _mm_store_ps((float *)out, rc);
        for (uint32_t n = 0; n < 4; ++n) bad += out[n] != (scalar && n ? in[n] : rcp(in[n]));
        _mm_store_ps((float *)out, rs);
        for (uint32_t n = 0; n < 4; ++n) bad += out[n] != (scalar && n ? in[n] : rsqrt(in[n]));
    }
    _mm_setcsr(0x1f80);
    return bad;
}

int main(void)
{
    for (uint32_t k = 0; k < 2048; ++k) {
        uint32_t den = 4097 + 2 * k;
        rcp_table[k] = (uint16_t)(((1u << 26) + den) / (2 * den) - 4096);
        double m = (1.0 + ((double)(k & 0x3ff) + 0.5) / 1024.0) * (k >> 10 ? 2.0 : 1.0);
        rsqrt_table[k] = (uint16_t)((uint32_t)floor(8192.0 / sqrt(m) + 0.5) - 4096);
    }
    static const uint32_t modes[] = {0x1f80, 0x3f80, 0x5f80, 0x7f80, 0x9fc0, 0x1fc0, 0xffc0};
    for (unsigned k = 0; k < sizeof(modes) / sizeof(*modes); ++k)
        printf("mxcsr %x: %u packed and %u scalar results differ\n", modes[k], run(modes[k], 0), run(modes[k], 1));
    return 0;
}
