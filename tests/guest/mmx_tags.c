#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Every MMX instruction sets the top of the x87 stack to 0 and marks all slots full, emms marks them empty: seen by
   fxsave, by the fld after it (which overflows unless emms ran) and by arithmetic after emms, in the block of the
   instruction and in the next one. */
static uint8_t image[512] __attribute__((aligned(16)));
static const double one = 1.5, two = 2.25;
static double sum;
static uint64_t word = 0x8899aabbccddeeff, sink[2];
static uint16_t half = 0x1234;
static uint32_t word32 = 0x01020304;
static __attribute__((aligned(16))) const float vec[4] = {1, 2, 3, 4};

static unsigned tag(void) { return (unsigned)image[4] << 8 | (image[3] >> 3 & 7); }
static unsigned status(void) { return image[2] | (image[3] & 0x47u) << 8; }

#define START "fninit\n fldl %3\n fldl %4\n faddp\n fstpl %1\n movq %5, %%mm0\n movq %5, %%mm1\n emms\n" \
              " fninit\n fldl %3\n fstpl %1\n movaps %6, %%xmm1\n movl $3, %%eax\n"
#define ARGS : "=m"(image), "+m"(sum), "+m"(sink) : "m"(one), "m"(two), "m"(word), "m"(vec), "m"(half), "m"(word32), "D"(sink) \
             : "eax", "xmm0", "xmm1", "cc", "memory"

#define CASE(text) do { \
        unsigned t[4], s[4]; double v[2]; \
        for (int k = 0; k < 3; ++k) { \
            __asm__ volatile(START " " text "\n fxsave %0\n emms\n fninit" ARGS); t[0] = tag(); s[0] = status(); \
            __asm__ volatile(START " " text "\n fldl %3\n fstpl %1\n fxsave %0\n emms\n fninit" ARGS); t[1] = tag(); s[1] = status(); v[0] = sum; \
            __asm__ volatile(START " " text "\n emms\n fldl %3\n fldl %4\n faddp\n fstpl %1\n fxsave %0\n fninit" ARGS); t[2] = tag(); s[2] = status(); v[1] = sum; \
            __asm__ volatile(START " " text "\n jmp 1f\n1: fldl %3\n fxsave %0\n emms\n fninit" ARGS); t[3] = tag(); s[3] = status(); \
        } \
        printf("%-28s %04x %04x  %04x %04x %g  %04x %04x %g  %04x %04x\n", text, t[0], s[0], t[1], s[1], v[0], t[2], s[2], v[1], t[3], s[3]); \
    } while (0)
#define R(op) CASE(op " %%mm1, %%mm0");
#define M(op) CASE(op " %5, %%mm0");
#define I(op) CASE(op " $3, %%mm0");

int main(void)
{
    CASE("nop");
    R("punpcklbw") R("punpcklwd") R("punpckldq") R("packsswb") R("pcmpgtb") R("pcmpgtw") R("pcmpgtd") R("packuswb")
    R("punpckhbw") R("punpckhwd") R("punpckhdq") R("packssdw") R("pcmpeqb") R("pcmpeqw") R("pcmpeqd")
    R("psrlw") R("psrld") R("psrlq") R("paddq") R("pmullw") R("psubusb") R("psubusw") R("pminub") R("pand") R("paddusb")
    R("paddusw") R("pmaxub") R("pandn") R("pavgb") R("psraw") R("psrad") R("pavgw") R("pmulhuw") R("pmulhw") R("psubsb")
    R("psubsw") R("pminsw") R("por") R("paddsb") R("paddsw") R("pmaxsw") R("pxor") R("psllw") R("pslld") R("psllq")
    R("pmuludq") R("pmaddwd") R("psadbw") R("psubb") R("psubw") R("psubd") R("psubq") R("paddb") R("paddw") R("paddd")
    R("pshufb") R("phaddw") R("phaddd") R("phaddsw") R("pmaddubsw") R("phsubw") R("phsubd") R("phsubsw") R("psignb")
    R("psignw") R("psignd") R("pmulhrsw") R("pabsb") R("pabsw") R("pabsd") R("movq")
    M("paddb") M("punpcklbw") M("pshufb") M("pabsw") M("movq") M("pmaddwd")
    I("psrlw") I("psraw") I("psllw") I("psrld") I("psrad") I("pslld") I("psrlq") I("psllq")
    CASE("palignr $3, %%mm1, %%mm0");
    CASE("palignr $11, %%mm1, %%mm0");
    CASE("palignr $17, %5, %%mm0");
    CASE("pshufw $0x1b, %%mm1, %%mm0");
    CASE("pshufw $0x1b, %5, %%mm0");
    CASE("pinsrw $2, %%eax, %%mm0");
    CASE("pinsrw $1, %7, %%mm0");
    CASE("pextrw $2, %%mm0, %%eax");
    CASE("pmovmskb %%mm0, %%eax");
    CASE("movd %%eax, %%mm0");
    CASE("movd %8, %%mm0");
    CASE("movd %%mm0, %%eax");
    CASE("movd %%mm0, %2");
    CASE("movq %%mm0, %2");
    CASE("movntq %%mm0, %2");
    CASE("maskmovq %%mm1, %%mm0");
    CASE("movq2dq %%mm1, %%xmm0");
    CASE("movdq2q %%xmm1, %%mm0");
    CASE("cvtpi2ps %%mm1, %%xmm1");
    CASE("cvtpi2pd %%mm1, %%xmm1");
    CASE("cvtps2pi %%xmm1, %%mm0");
    CASE("cvttps2pi %%xmm1, %%mm0");
    CASE("cvtpd2pi %%xmm1, %%mm0");
    CASE("cvttpd2pi %%xmm1, %%mm0");
    CASE("cvtps2pi %5, %%mm0");
    CASE("cvttpd2pi %6, %%mm0");
    return 0;
}
