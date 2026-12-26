// 8-bit or/and/xor/add/sub on low and high byte registers whose flags nothing reads, and high-to-low byte moves:
// only the addressed byte may change.
#include <stdint.h>
#include <stdio.h>

#define OP1(name, insn)                                                                                              \
    static uint32_t name(uint32_t v)                                                                                 \
    {                                                                                                                \
        __asm__ volatile(insn "\n\tcmpl %0, %0" : "+a"(v) : : "cc");                                                 \
        return v;                                                                                                    \
    }
OP1(or_ah, "orb $0x20, %%ah")
OP1(or_al, "orb $0x81, %%al")
OP1(and_ah, "andb $0xdf, %%ah")
OP1(and_al, "andb $0x0f, %%al")
OP1(xor_ah, "xorb $0x7e, %%ah")
OP1(xor_al, "xorb $0xff, %%al")
OP1(add_al, "addb $0x9f, %%al")
OP1(sub_al, "subb $0x71, %%al")
OP1(add_ah, "addb $0x9f, %%ah")
OP1(mov_ah_al, "movb %%ah, %%al")
OP1(mov_al_ah, "movb %%al, %%ah")
OP1(and_ah_ff, "andb $0xff, %%ah")

#define OP2(name, insn)                                                                                              \
    static uint32_t name(uint32_t v, uint32_t s)                                                                     \
    {                                                                                                                \
        __asm__ volatile(insn "\n\tcmpl %0, %0" : "+a"(v) : "d"(s) : "cc");                                          \
        return v;                                                                                                    \
    }
OP2(or_ah_dh, "orb %%dh, %%ah")
OP2(and_al_dl, "andb %%dl, %%al")
OP2(xor_ah_dh, "xorb %%dh, %%ah")
OP2(xor_al_dh, "xorb %%dh, %%al")
OP2(mov_dh_al, "movb %%dh, %%al")

static uint32_t lo(uint32_t v, uint32_t b) { return (v & ~0xffu) | (b & 0xff); }
static uint32_t hi(uint32_t v, uint32_t b) { return (v & ~0xff00u) | (b & 0xff) << 8; }

int main(void)
{
    static const uint32_t vals[] = {0x00000000u, 0x12345678u, 0xffffffffu, 0x80c3a5f0u, 0x0000ff00u, 0x7f7f7f7fu};
    int bad = 0;
    for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); ++i) {
        uint32_t v = vals[i], s = vals[(i + 3) % 6] ^ 0x5a5a5a5au;
        uint32_t a = v & 0xff, h = (v >> 8) & 0xff, sl = s & 0xff, sh = (s >> 8) & 0xff;
        struct { const char *n; uint32_t got, want; } t[] = {
            {"or_ah", or_ah(v), hi(v, h | 0x20)},
            {"or_al", or_al(v), lo(v, a | 0x81)},
            {"and_ah", and_ah(v), hi(v, h & 0xdf)},
            {"and_al", and_al(v), lo(v, a & 0x0f)},
            {"xor_ah", xor_ah(v), hi(v, h ^ 0x7e)},
            {"xor_al", xor_al(v), lo(v, a ^ 0xff)},
            {"add_al", add_al(v), lo(v, a + 0x9f)},
            {"sub_al", sub_al(v), lo(v, a - 0x71)},
            {"add_ah", add_ah(v), hi(v, h + 0x9f)},
            {"mov_ah_al", mov_ah_al(v), lo(v, h)},
            {"mov_al_ah", mov_al_ah(v), hi(v, a)},
            {"and_ah_ff", and_ah_ff(v), v},
            {"or_ah_dh", or_ah_dh(v, s), hi(v, h | sh)},
            {"and_al_dl", and_al_dl(v, s), lo(v, a & sl)},
            {"xor_ah_dh", xor_ah_dh(v, s), hi(v, h ^ sh)},
            {"xor_al_dh", xor_al_dh(v, s), lo(v, a ^ sh)},
            {"mov_dh_al", mov_dh_al(v, s), lo(v, sh)},
        };
        for (unsigned k = 0; k < sizeof(t) / sizeof(t[0]); ++k) {
            if (t[k].got != t[k].want) {
                printf("%s(%08x): %08x, want %08x\n", t[k].n, v, t[k].got, t[k].want);
                bad = 1;
            }
        }
    }
    printf(bad ? "mismatches\n" : "all byte register results match\n");
    return 0;
}
