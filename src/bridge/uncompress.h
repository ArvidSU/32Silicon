#ifndef S32_UNCOMPRESS_H
#define S32_UNCOMPRESS_H

#include <string.h>
#include <zlib.h>
#ifdef __ARM_FEATURE_DOTPROD
#include <arm_neon.h>
#endif

enum { ADLER_BASE = 65521 };

static uLong quick_adler32(uLong start, const Bytef *p, size_t n)
{
#ifdef __ARM_FEATURE_DOTPROD
    static const uint8_t weights[64] = {64, 63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 51, 50, 49,
                                        48, 47, 46, 45, 44, 43, 42, 41, 40, 39, 38, 37, 36, 35, 34, 33,
                                        32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17,
                                        16, 15, 14, 13, 12, 11, 10, 9,  8,  7,  6,  5,  4,  3,  2,  1};
    uint32_t a = start & 0xffff, b = (uint32_t)start >> 16;
    if (p && a < ADLER_BASE && b < ADLER_BASE) {
        const uint8x16x4_t w = vld1q_u8_x4(weights);
        const uint8x16_t one = vdupq_n_u8(1);
        while (n >= 64) {
            size_t blocks = n / 64 < 64 ? n / 64 : 64;
            n -= blocks * 64;
            uint64_t sum = b + (uint64_t)a * blocks * 64;
            uint32x4_t s0 = vdupq_n_u32(0), s1 = s0, s2 = s0, s3 = s0, t0 = s0, t1 = s0, t2 = s0, t3 = s0, before = s0;
            do {
                uint8x16x4_t v = vld1q_u8_x4(p);
                p += 64;
                before = vaddq_u32(before, vaddq_u32(vaddq_u32(s0, s1), vaddq_u32(s2, s3)));
                s0 = vdotq_u32(s0, v.val[0], one);
                s1 = vdotq_u32(s1, v.val[1], one);
                s2 = vdotq_u32(s2, v.val[2], one);
                s3 = vdotq_u32(s3, v.val[3], one);
                t0 = vdotq_u32(t0, v.val[0], w.val[0]);
                t1 = vdotq_u32(t1, v.val[1], w.val[1]);
                t2 = vdotq_u32(t2, v.val[2], w.val[2]);
                t3 = vdotq_u32(t3, v.val[3], w.val[3]);
            } while (--blocks);
            a = (a + vaddvq_u32(vaddq_u32(vaddq_u32(s0, s1), vaddq_u32(s2, s3)))) % ADLER_BASE;
            sum += 64 * vaddlvq_u32(before) + vaddlvq_u32(vaddq_u32(vaddq_u32(t0, t1), vaddq_u32(t2, t3)));
            b = (uint32_t)(sum % ADLER_BASE);
        }
        while (n--) b += a += *p++;
        return (uLong)(b % ADLER_BASE) << 16 | a % ADLER_BASE;
    }
#endif
    return adler32(start, p, (uInt)n);
}

/* uncompress without zlib's own checksum, which can take a third of the time. What is not plainly a whole stream or a
   full output buffer is left to the host, which then starts from the beginning. */
static int quick_uncompress(Bytef *out, uLongf *length, const Bytef *in, uLong size)
{
    uLong room = *length;
    if (!out || !in || !room || size < 6 || (uInt)room != room || (uInt)size != size || in[0] != 0x78 || in[1] & 0x20 ||
        (0x7800 + in[1]) % 31 || (in < out + room && out < in + size))
        return uncompress(out, length, in, size);
    z_stream z = {.next_in = (Bytef *)(uintptr_t)in + 2, .avail_in = (uInt)size - 2, .next_out = out, .avail_out = (uInt)room};
    if (inflateInit2(&z, -15) != Z_OK) return uncompress(out, length, in, size);
    int status = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    if ((status == Z_BUF_ERROR || status == Z_OK) && !z.avail_out) {
        *length = z.total_out;
        return Z_BUF_ERROR;
    }
    const Bytef *sum = z.next_in;
    if (status != Z_STREAM_END || z.avail_in < 4 ||
        quick_adler32(1, out, z.total_out) != ((uLong)sum[0] << 24 | sum[1] << 16 | sum[2] << 8 | sum[3]))
        return uncompress(out, length, in, size);
    *length = z.total_out;
    return Z_OK;
}

#endif
