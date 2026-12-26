/* Packed SSE, SSE2, SSSE3, MMX and x87 kernels of the kinds games run: vertex transforms with
   culling, pixel blends, MMX mixing and x87 dot products and conversions. The checksums must
   match across CPU backends. */
#include <emmintrin.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tmmintrin.h>
#include <xmmintrin.h>

enum { VERTS = 4096, PIXELS = 8192, SAMPLES = 4096 };

static uint32_t rng = 1;

static uint32_t rnd(void)
{
    rng = rng * 1664525u + 1013904223u;
    return rng;
}

static float frnd(void) { return (float)(rnd() >> 8) / 8388608.0f - 1.0f; }

static uint32_t fold(__m128 v)
{
    uint32_t u[4];
    memcpy(u, &v, 16);
    return u[0] * 3u + u[1] * 5u + u[2] * 7u + u[3] * 11u;
}

static __m128 verts[VERTS] __attribute__((aligned(16)));
static __m128 outv[VERTS] __attribute__((aligned(16)));

static uint32_t transform(int reps)
{
    __m128 m[4];
    for (int k = 0; k < 4; ++k) m[k] = _mm_set_ps(frnd(), frnd(), frnd(), frnd());
    const __m128 lo = _mm_set1_ps(-0.75f), hi = _mm_set1_ps(0.75f), eps = _mm_set1_ps(1e-3f);
    uint32_t hash = 0;
    for (int r = 0; r < reps; ++r) {
        __m128 acc = _mm_setzero_ps();
        int inside = 0;
        for (int i = 0; i < VERTS; ++i) {
            __m128 v = verts[i];
            __m128 x = _mm_shuffle_ps(v, v, 0x00), y = _mm_shuffle_ps(v, v, 0x55);
            __m128 z = _mm_shuffle_ps(v, v, 0xaa), w = _mm_shuffle_ps(v, v, 0xff);
            __m128 t = _mm_add_ps(_mm_add_ps(_mm_mul_ps(m[0], x), _mm_mul_ps(m[1], y)),
                                  _mm_add_ps(_mm_mul_ps(m[2], z), _mm_mul_ps(m[3], w)));
            __m128 len = _mm_add_ps(_mm_mul_ps(t, t), eps);
            __m128 n = _mm_mul_ps(t, _mm_rsqrt_ps(len));
            __m128 c = _mm_and_ps(_mm_cmpge_ps(n, lo), _mm_cmple_ps(n, hi));
            inside += __builtin_popcount((unsigned)_mm_movemask_ps(c));
            t = _mm_max_ps(_mm_min_ps(t, hi), lo);
            outv[i] = _mm_unpacklo_ps(t, _mm_sqrt_ps(len));
            acc = _mm_add_ps(acc, _mm_div_ps(t, _mm_add_ps(len, _mm_set1_ps(1.0f))));
        }
        hash = hash * 31u + fold(acc) + (uint32_t)inside;
    }
    for (int i = 0; i < VERTS; i += 64) hash = hash * 33u + fold(outv[i]);
    return hash;
}

static uint32_t pixels[PIXELS] __attribute__((aligned(16)));
static uint32_t dest[PIXELS] __attribute__((aligned(16)));

__attribute__((target("ssse3"))) static __m128i swap_rb(__m128i v)
{
    return _mm_shuffle_epi8(v, _mm_set_epi8(15, 12, 13, 14, 11, 8, 9, 10, 7, 4, 5, 6, 3, 0, 1, 2));
}

static uint32_t blend(int reps)
{
    const __m128i zero = _mm_setzero_si128(), half = _mm_set1_epi16(0x80);
    uint32_t hash = 0;
    for (int r = 0; r < reps; ++r) {
        __m128i sad = _mm_setzero_si128();
        for (int i = 0; i < PIXELS; i += 4) {
            __m128i s = _mm_load_si128((const __m128i *)&pixels[i]), d = _mm_load_si128((const __m128i *)&dest[i]);
            __m128i a = _mm_shufflehi_epi16(_mm_shufflelo_epi16(_mm_unpacklo_epi8(s, zero), 0xff), 0xff);
            __m128i b = _mm_shufflehi_epi16(_mm_shufflelo_epi16(_mm_unpackhi_epi8(s, zero), 0xff), 0xff);
            __m128i lo = _mm_add_epi16(_mm_mullo_epi16(_mm_sub_epi16(_mm_unpacklo_epi8(s, zero), _mm_unpacklo_epi8(d, zero)), a), half);
            __m128i hi = _mm_add_epi16(_mm_mullo_epi16(_mm_sub_epi16(_mm_unpackhi_epi8(s, zero), _mm_unpackhi_epi8(d, zero)), b), half);
            __m128i out = _mm_packus_epi16(_mm_add_epi16(_mm_srai_epi16(lo, 8), _mm_unpacklo_epi8(d, zero)),
                                           _mm_add_epi16(_mm_srai_epi16(hi, 8), _mm_unpackhi_epi8(d, zero)));
            out = _mm_adds_epu8(swap_rb(out), _mm_set1_epi8(1));
            sad = _mm_add_epi64(sad, _mm_sad_epu8(out, d));
            _mm_store_si128((__m128i *)&dest[i], _mm_max_epu8(out, _mm_cmpeq_epi8(out, zero)));
        }
        uint32_t q[4];
        memcpy(q, &sad, 16);
        hash = hash * 31u + q[0] + q[2] * 7u + (uint32_t)_mm_movemask_epi8(_mm_cmpgt_epi32(_mm_load_si128((const __m128i *)dest), zero));
    }
    return hash;
}

static uint32_t mmx_pass(const uint32_t *src, uint32_t *dst, int n)
{
    static const uint16_t weight[4] = {77, 77, 77, 77};
    uint32_t lo, hi;
    __asm__ volatile("movq %[w], %%mm6\n"
                     "pxor %%mm5, %%mm5\n"
                     "pxor %%mm7, %%mm7\n"
                     "1:\n"
                     "movq (%[s]), %%mm0\n"
                     "movq (%[d]), %%mm1\n"
                     "movq %%mm0, %%mm2\n"
                     "movq %%mm1, %%mm3\n"
                     "punpcklbw %%mm7, %%mm0\n"
                     "punpcklbw %%mm7, %%mm1\n"
                     "movq %%mm0, %%mm4\n"
                     "psubw %%mm1, %%mm0\n"
                     "pmullw %%mm6, %%mm0\n"
                     "psraw $7, %%mm0\n"
                     "paddw %%mm1, %%mm0\n"
                     "punpckhbw %%mm7, %%mm3\n"
                     "packuswb %%mm3, %%mm0\n"
                     "pmaddwd %%mm1, %%mm4\n"
                     "paddd %%mm4, %%mm5\n"
                     "pcmpgtb %%mm2, %%mm3\n"
                     "pxor %%mm3, %%mm0\n"
                     "paddusb %%mm2, %%mm0\n"
                     "movq %%mm0, (%[d])\n"
                     "addl $8, %[s]\n"
                     "addl $8, %[d]\n"
                     "decl %[n]\n"
                     "jnz 1b\n"
                     "movd %%mm5, %[lo]\n"
                     "psrlq $32, %%mm5\n"
                     "movd %%mm5, %[hi]\n"
                     "emms\n"
                     : [s] "+r"(src), [d] "+r"(dst), [n] "+r"(n), [lo] "=r"(lo), [hi] "=r"(hi)
                     : [w] "m"(weight)
                     : "cc", "memory");
    return lo * 3u + hi;
}

static uint32_t mmx_mix(int reps)
{
    uint32_t hash = 0;
    for (int r = 0; r < reps; ++r) hash = hash * 31u + mmx_pass(pixels, dest, PIXELS / 2);
    return hash;
}

static double samples[SAMPLES], weights[SAMPLES];
static int32_t ints[SAMPLES];

static double x87_dot(const double *a, const double *b, int n)
{
    double r;
    __asm__ volatile("fldz\n"
                     "1:\n"
                     "fldl (%1)\n"
                     "fmull (%2)\n"
                     "faddp\n"
                     "addl $8, %1\n"
                     "addl $8, %2\n"
                     "decl %3\n"
                     "jnz 1b\n"
                     "fstpl %0\n"
                     : "=m"(r), "+r"(a), "+r"(b), "+r"(n)
                     :
                     : "cc", "memory");
    return r;
}

static int x87_map(const double *a, int32_t *out, int n)
{
    static const double c = 0.37, k = 1000.0;
    static const float th = 1.5f;
    int count = 0;
    __asm__ volatile("1:\n"
                     "fldl (%[a])\n"
                     "fabs\n"
                     "fmull %[c]\n"
                     "fld1\n"
                     "faddp\n"
                     "fsqrt\n"
                     "flds %[th]\n"
                     "fcomip %%st(1), %%st\n"
                     "jae 2f\n"
                     "incl %[cnt]\n"
                     "2:\n"
                     "fld %%st(0)\n"
                     "fdivrl %[k]\n"
                     "fxch\n"
                     "fmull %[k]\n"
                     "fsubp\n"
                     "fistpl (%[out])\n"
                     "addl $8, %[a]\n"
                     "addl $4, %[out]\n"
                     "decl %[n]\n"
                     "jnz 1b\n"
                     : [a] "+r"(a), [out] "+r"(out), [n] "+r"(n), [cnt] "+m"(count)
                     : [c] "m"(c), [k] "m"(k), [th] "m"(th)
                     : "cc", "memory");
    return count;
}

static uint32_t x87(int reps)
{
    uint32_t hash = 0;
    for (int r = 0; r < reps; ++r) {
        double d = x87_dot(samples, weights, SAMPLES);
        int c = x87_map(samples, ints, SAMPLES);
        uint64_t bits;
        memcpy(&bits, &d, 8);
        hash = hash * 31u + (uint32_t)bits + (uint32_t)(bits >> 32) + (uint32_t)c;
        for (int i = 0; i < SAMPLES; i += 97) hash = hash * 7u + (uint32_t)ints[i];
    }
    return hash;
}

int main(int argc, char **argv)
{
    int scale = argc > 1 ? atoi(argv[1]) : 1;
    for (int i = 0; i < VERTS; ++i) verts[i] = _mm_set_ps(1.0f, frnd() * 4.0f, frnd() * 4.0f, frnd() * 4.0f);
    for (int i = 0; i < PIXELS; ++i) {
        pixels[i] = rnd();
        dest[i] = rnd();
    }
    for (int i = 0; i < SAMPLES; ++i) {
        samples[i] = (double)(int32_t)rnd() / 65536.0;
        weights[i] = (double)(rnd() >> 8) / 16777216.0;
    }
    printf("transform: %08x\n", transform(4 * scale));
    printf("blend: %08x\n", blend(4 * scale));
    printf("mmx: %08x\n", mmx_mix(4 * scale));
    printf("x87: %08x\n", x87(8 * scale));
    return 0;
}
