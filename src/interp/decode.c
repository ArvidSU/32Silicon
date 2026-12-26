#include "decode.h"

enum {
    I_NONE = 0,
    I_B = 1,
    I_V = 2,
    I_W = 3,
    I_ENTER = 4,
    I_FAR = 5,
    I_MOFFS = 6,
    I_GRP3B = 7,
    I_GRP3V = 8,
};

static const uint8_t one_modrm[256] = {
    [0x00] = 1, [0x01] = 1, [0x02] = 1, [0x03] = 1,
    [0x08] = 1, [0x09] = 1, [0x0a] = 1, [0x0b] = 1,
    [0x10] = 1, [0x11] = 1, [0x12] = 1, [0x13] = 1,
    [0x18] = 1, [0x19] = 1, [0x1a] = 1, [0x1b] = 1,
    [0x20] = 1, [0x21] = 1, [0x22] = 1, [0x23] = 1,
    [0x28] = 1, [0x29] = 1, [0x2a] = 1, [0x2b] = 1,
    [0x30] = 1, [0x31] = 1, [0x32] = 1, [0x33] = 1,
    [0x38] = 1, [0x39] = 1, [0x3a] = 1, [0x3b] = 1,
    [0x62] = 1, [0x63] = 1, [0x69] = 1, [0x6b] = 1,
    [0x80] = 1, [0x81] = 1, [0x82] = 1, [0x83] = 1,
    [0x84] = 1, [0x85] = 1, [0x86] = 1, [0x87] = 1,
    [0x88] = 1, [0x89] = 1, [0x8a] = 1, [0x8b] = 1,
    [0x8c] = 1, [0x8d] = 1, [0x8e] = 1, [0x8f] = 1,
    [0xc0] = 1, [0xc1] = 1, [0xc4] = 1, [0xc5] = 1, [0xc6] = 1, [0xc7] = 1,
    [0xd0] = 1, [0xd1] = 1, [0xd2] = 1, [0xd3] = 1,
    [0xd8] = 1, [0xd9] = 1, [0xda] = 1, [0xdb] = 1,
    [0xdc] = 1, [0xdd] = 1, [0xde] = 1, [0xdf] = 1,
    [0xf6] = 1, [0xf7] = 1, [0xfe] = 1, [0xff] = 1,
};

static const uint8_t one_imm[256] = {
    [0x04] = I_B, [0x05] = I_V, [0x0c] = I_B, [0x0d] = I_V,
    [0x14] = I_B, [0x15] = I_V, [0x1c] = I_B, [0x1d] = I_V,
    [0x24] = I_B, [0x25] = I_V, [0x2c] = I_B, [0x2d] = I_V,
    [0x34] = I_B, [0x35] = I_V, [0x3c] = I_B, [0x3d] = I_V,
    [0x68] = I_V, [0x69] = I_V, [0x6a] = I_B, [0x6b] = I_B,
    [0x70] = I_B, [0x71] = I_B, [0x72] = I_B, [0x73] = I_B,
    [0x74] = I_B, [0x75] = I_B, [0x76] = I_B, [0x77] = I_B,
    [0x78] = I_B, [0x79] = I_B, [0x7a] = I_B, [0x7b] = I_B,
    [0x7c] = I_B, [0x7d] = I_B, [0x7e] = I_B, [0x7f] = I_B,
    [0x80] = I_B, [0x81] = I_V, [0x82] = I_B, [0x83] = I_B,
    [0x9a] = I_FAR,
    [0xa0] = I_MOFFS, [0xa1] = I_MOFFS, [0xa2] = I_MOFFS, [0xa3] = I_MOFFS,
    [0xa8] = I_B, [0xa9] = I_V,
    [0xb0] = I_B, [0xb1] = I_B, [0xb2] = I_B, [0xb3] = I_B,
    [0xb4] = I_B, [0xb5] = I_B, [0xb6] = I_B, [0xb7] = I_B,
    [0xb8] = I_V, [0xb9] = I_V, [0xba] = I_V, [0xbb] = I_V,
    [0xbc] = I_V, [0xbd] = I_V, [0xbe] = I_V, [0xbf] = I_V,
    [0xc0] = I_B, [0xc1] = I_B, [0xc2] = I_W, [0xc6] = I_B, [0xc7] = I_V,
    [0xc8] = I_ENTER, [0xca] = I_W, [0xcd] = I_B,
    [0xd4] = I_B, [0xd5] = I_B,
    [0xe0] = I_B, [0xe1] = I_B, [0xe2] = I_B, [0xe3] = I_B,
    [0xe4] = I_B, [0xe5] = I_B, [0xe6] = I_B, [0xe7] = I_B,
    [0xe8] = I_V, [0xe9] = I_V, [0xea] = I_FAR, [0xeb] = I_B,
    [0xf6] = I_GRP3B, [0xf7] = I_GRP3V,
};

static int two_has_modrm(uint8_t b)
{
    switch (b) {
    case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0b:
    case 0x0e: case 0x30: case 0x31: case 0x32: case 0x33: case 0x34:
    case 0x35: case 0x37: case 0x77: case 0xa0: case 0xa1: case 0xa2:
    case 0xa8: case 0xa9: case 0xaa:
        return 0;
    default:
        break;
    }
    if (b >= 0x80 && b <= 0x8f) return 0;
    if (b >= 0xc8 && b <= 0xcf) return 0;
    return 1;
}

static int two_imm8(uint8_t b)
{
    return (b >= 0x70 && b <= 0x73) || b == 0xa4 || b == 0xac || b == 0xba ||
           b == 0xc2 || b == 0xc4 || b == 0xc5 || b == 0xc6;
}

int interp_decode(uint32_t eip, struct insn *out)
{
    const uint8_t *code = g2code(eip);
    unsigned p = 0;
    struct insn i;
    memset(&i, 0, sizeof(i));
    i.seg = S_NONE;
    i.base = 0xff;
    i.index = 0xff;

    for (;;) {
        if (p >= 15) return -1;
        uint8_t b = code[p];
        if (b == 0x66) i.pfx |= PFX_66;
        else if (b == 0x67) i.pfx |= PFX_67;
        else if (b == 0xf2) i.pfx = (uint8_t)((i.pfx & ~PFX_F3) | PFX_F2);
        else if (b == 0xf3) i.pfx = (uint8_t)((i.pfx & ~PFX_F2) | PFX_F3);
        else if (b == 0xf0) i.pfx |= PFX_LOCK;
        else if (b == 0x26) i.seg = S_ES;
        else if (b == 0x2e) i.seg = S_CS;
        else if (b == 0x36) i.seg = S_SS;
        else if (b == 0x3e) i.seg = S_DS;
        else if (b == 0x64) i.seg = S_FS;
        else if (b == 0x65) i.seg = S_GS;
        else break;
        ++p;
    }

    uint8_t b = code[p++];
    int has_modrm;
    int imm = I_NONE;
    if (b != 0x0f) {
        i.op = b;
        has_modrm = one_modrm[b];
        imm = one_imm[b];
    } else {
        uint8_t b2 = code[p++];
        if (b2 == 0x38) {
            i.op = (uint16_t)(0x200 | code[p++]);
            has_modrm = 1;
        } else if (b2 == 0x3a) {
            i.op = (uint16_t)(0x300 | code[p++]);
            has_modrm = 1;
            imm = I_B;
        } else {
            i.op = (uint16_t)(0x100 | b2);
            has_modrm = two_has_modrm(b2);
            if (two_imm8(b2)) imm = I_B;
            if (b2 >= 0x80 && b2 <= 0x8f) imm = I_V;
        }
    }

    if (has_modrm) {
        if (i.pfx & PFX_67) return -2;
        uint8_t modrm = code[p++];
        i.has_modrm = 1;
        i.modrm = modrm;
        i.mod = modrm >> 6;
        i.reg = (modrm >> 3) & 7;
        i.rm = modrm & 7;
        if (i.mod != 3) {
            if (i.rm == 4) {
                uint8_t sib = code[p++];
                uint8_t base = sib & 7;
                uint8_t index = (sib >> 3) & 7;
                i.scale = sib >> 6;
                if (index != 4) i.index = index;
                if (base == 5 && i.mod == 0) {
                    int32_t d;
                    memcpy(&d, code + p, 4);
                    p += 4;
                    i.disp = d;
                } else {
                    i.base = base;
                }
            } else if (i.rm == 5 && i.mod == 0) {
                int32_t d;
                memcpy(&d, code + p, 4);
                p += 4;
                i.disp = d;
            } else {
                i.base = i.rm;
            }
            if (i.mod == 1) {
                i.disp += (int8_t)code[p++];
            } else if (i.mod == 2) {
                int32_t d;
                memcpy(&d, code + p, 4);
                p += 4;
                i.disp += d;
            }
        }
    }

    unsigned vsize = (i.pfx & PFX_66) ? 2 : 4;
    switch (imm) {
    case I_NONE:
        break;
    case I_B:
        i.imm = code[p];
        i.imm_size = 1;
        p += 1;
        break;
    case I_W:
        i.imm = (uint32_t)code[p] | ((uint32_t)code[p + 1] << 8);
        i.imm_size = 2;
        p += 2;
        break;
    case I_V:
        if (vsize == 2) {
            i.imm = (uint32_t)code[p] | ((uint32_t)code[p + 1] << 8);
        } else {
            memcpy(&i.imm, code + p, 4);
        }
        i.imm_size = (uint8_t)vsize;
        p += vsize;
        break;
    case I_ENTER:
        i.imm = (uint32_t)code[p] | ((uint32_t)code[p + 1] << 8);
        i.imm2 = code[p + 2];
        i.imm_size = 3;
        p += 3;
        break;
    case I_FAR:
        if (vsize == 2) {
            i.imm = (uint32_t)code[p] | ((uint32_t)code[p + 1] << 8);
            p += 2;
        } else {
            memcpy(&i.imm, code + p, 4);
            p += 4;
        }
        i.imm2 = (uint32_t)code[p] | ((uint32_t)code[p + 1] << 8);
        p += 2;
        break;
    case I_MOFFS:
        if (i.pfx & PFX_67) return -2;
        memcpy(&i.imm, code + p, 4);
        i.imm_size = 4;
        p += 4;
        break;
    case I_GRP3B:
        if (i.reg <= 1) {
            i.imm = code[p];
            i.imm_size = 1;
            p += 1;
        }
        break;
    case I_GRP3V:
        if (i.reg <= 1) {
            if (vsize == 2) {
                i.imm = (uint32_t)code[p] | ((uint32_t)code[p + 1] << 8);
            } else {
                memcpy(&i.imm, code + p, 4);
            }
            i.imm_size = (uint8_t)vsize;
            p += vsize;
        }
        break;
    }
    if (p > 15) return -1;
    i.len = (uint8_t)p;
    i.next = eip + p;
    *out = i;
    return (int)p;
}
