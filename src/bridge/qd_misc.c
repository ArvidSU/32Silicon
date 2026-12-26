#include "qd_internal.h"

#include <math.h>
#include <stdlib.h>

static _Thread_local int32_t qd_last_error;
static uint32_t random_seed = 1;

void qd_set_error(int32_t err) { qd_last_error = err; }
int32_t qd_error(void) { return qd_last_error; }

BRIDGE(b_QDError) { R32(c, (uint32_t)(int32_t)(int16_t)qd_last_error); }
BRIDGE(b_SetQDError) { qd_last_error = (int16_t)A(c, 0); }

static int16_t pt_h(uint32_t point) { return (int16_t)(point >> 16); }
static int16_t pt_v(uint32_t point) { return (int16_t)(point & 0xffff); }
static uint32_t make_pt(int h, int v) { return (uint32_t)(uint16_t)h << 16 | (uint16_t)v; }

BRIDGE(b_AddPt)
{
    uint32_t dst = A(c, 1);
    if (!dst) return;
    uint32_t d = gr32(dst);
    gw32(dst, make_pt(pt_h(d) + pt_h(A(c, 0)), pt_v(d) + pt_v(A(c, 0))));
}

BRIDGE(b_SubPt)
{
    uint32_t dst = A(c, 1);
    if (!dst) return;
    uint32_t d = gr32(dst);
    gw32(dst, make_pt(pt_h(d) - pt_h(A(c, 0)), pt_v(d) - pt_v(A(c, 0))));
}

BRIDGE(b_SetPt)
{
    if (A(c, 0)) gw32(A(c, 0), make_pt((int16_t)A(c, 1), (int16_t)A(c, 2)));
}

BRIDGE(b_EqualPt) { R32(c, A(c, 0) == A(c, 1)); }

BRIDGE(b_Pt2Rect)
{
    if (!A(c, 2)) return;
    int ha = pt_h(A(c, 0)), va = pt_v(A(c, 0)), hb = pt_h(A(c, 1)), vb = pt_v(A(c, 1));
    int16_t r[4] = {(int16_t)(va < vb ? va : vb), (int16_t)(ha < hb ? ha : hb), (int16_t)(va > vb ? va : vb),
                    (int16_t)(ha > hb ? ha : hb)};
    qd_write_rect(A(c, 2), r);
}

static uint32_t delta(uint32_t a, uint32_t b)
{
    return (uint32_t)(uint16_t)(pt_v(a) - pt_v(b)) << 16 | (uint16_t)(pt_h(a) - pt_h(b));
}

BRIDGE(b_DeltaPoint) { R32(c, delta(A(c, 0), A(c, 1))); }

BRIDGE(b_deltapoint) { R32(c, A(c, 0) && A(c, 1) ? delta(gr32(A(c, 0)), gr32(A(c, 1))) : 0); }

BRIDGE(b_PtToAngle)
{
    if (!A(c, 2)) return;
    int16_t r[4] = {0, 0, 0, 0};
    if (A(c, 0)) qd_read_rect(A(c, 0), r);
    double w = r[3] - r[1], h = r[2] - r[0];
    double dx = (2.0 * pt_h(A(c, 1)) - r[1] - r[3]) / (w ? w : 1), dy = (2.0 * pt_v(A(c, 1)) - r[0] - r[2]) / (h ? h : 1);
    int angle = 0;
    if (dx || dy) {
        double a = atan2(dx, -dy) * 180 / M_PI;
        angle = (int)lround(a);
        angle = ((angle % 360) + 360) % 360;
    }
    gw16(A(c, 2), (uint16_t)angle);
}

static const int32_t slopes[90] = {
    0, 1144, 2289, 3435, 4583, 5734, 6888, 8047, 9210, 10380, 11556, 12739,
    13930, 15130, 16340, 17560, 18792, 20036, 21294, 22566, 23853, 25157, 26478, 27818,
    29179, 30560, 31964, 33392, 34846, 36327, 37837, 39378, 40951, 42560, 44205, 45889,
    47615, 49385, 51202, 53070, 54991, 56970, 59009, 61113, 63287, 65536, 67865, 70279,
    72785, 75391, 78103, 80930, 83882, 86969, 90203, 93595, 97161, 100917, 104879, 109070,
    113512, 118230, 123255, 128622, 134369, 140542, 147196, 154393, 162207, 170727, 180059, 190330,
    201699, 214358, 228551, 244584, 262850, 283867, 308322, 337153, 371673, 413777, 466312, 533747,
    623533, 749079, 937205, 1250493, 1876695, 3754544,
};

BRIDGE(b_SlopeFromAngle)
{
    int angle = (int16_t)A(c, 0) % 180;
    if (angle < 0) angle += 180;
    R32(c, (uint32_t)(angle < 90 ? -slopes[angle] : angle == 90 ? INT32_MAX : slopes[180 - angle]));
}

static double rough(double degrees)
{
    return degrees + (degrees < 37 ? 0.004 * degrees : 0.0185 * (45 - degrees) + 0.02);
}

BRIDGE(b_AngleFromSlope)
{
    double slope = (int32_t)A(c, 0) / 65536.0, size = fabs(slope);
    int angle = size <= 1 ? (int)(rough(atan(size) * 180 / M_PI) + 0.5) : 90 - (int)rough(atan(1 / size) * 180 / M_PI);
    R32(c, (uint32_t)(slope < 0 && angle ? angle : 180 - angle));
}

static void map_point(uint32_t pt, uint32_t src, uint32_t dst)
{
    int16_t s[4], d[4];
    qd_read_rect(src, s);
    qd_read_rect(dst, d);
    int v = (int16_t)gr16(pt), h = (int16_t)gr16(pt + 2);
    gw16(pt, (uint16_t)qd_clamp16(qd_map_coordinate(v, s[0], s[2], d[0], d[2])));
    gw16(pt + 2, (uint16_t)qd_clamp16(qd_map_coordinate(h, s[1], s[3], d[1], d[3])));
}

BRIDGE(b_MapPt)
{
    if (A(c, 0) && A(c, 1) && A(c, 2)) map_point(A(c, 0), A(c, 1), A(c, 2));
}

BRIDGE(b_MapRect)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2)) return;
    map_point(A(c, 0), A(c, 1), A(c, 2));
    map_point(A(c, 0) + 4, A(c, 1), A(c, 2));
}

static int16_t scale_axis(int v, int from, int to)
{
    if (!from || from == to) return (int16_t)v;
    if (v <= 0) return 0;
    int scaled = qd_map_coordinate(v, 0, from, 0, to);
    return qd_clamp16(scaled < 1 ? 1 : scaled);
}

BRIDGE(b_ScalePt)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 2)) return;
    int16_t s[4], d[4];
    qd_read_rect(A(c, 1), s);
    qd_read_rect(A(c, 2), d);
    gw16(A(c, 0), (uint16_t)scale_axis((int16_t)gr16(A(c, 0)), s[2] - s[0], d[2] - d[0]));
    gw16(A(c, 0) + 2, (uint16_t)scale_axis((int16_t)gr16(A(c, 0) + 2), s[3] - s[1], d[3] - d[1]));
}

BRIDGE(b_Random)
{
    uint64_t next = ((uint64_t)random_seed * 16807u) % 2147483647u;
    random_seed = (uint32_t)next;
    int16_t v = (int16_t)(next & 0xffff);
    if (v == -32768) v = 0;
    R32(c, (uint32_t)(int32_t)v);
}

BRIDGE(b_GetQDGlobalsRandomSeed) { R32(c, random_seed); }
BRIDGE(b_SetQDGlobalsRandomSeed) { random_seed = A(c, 0); }

static void pattern_global(struct gcall *c, const uint8_t bytes[8])
{
    if (A(c, 0)) memcpy(g2h(A(c, 0)), bytes, 8);
    R32(c, A(c, 0));
}

BRIDGE(b_GetQDGlobalsWhite) { pattern_global(c, (const uint8_t[8]){0, 0, 0, 0, 0, 0, 0, 0}); }
BRIDGE(b_GetQDGlobalsBlack) { pattern_global(c, (const uint8_t[8]){0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}); }
BRIDGE(b_GetQDGlobalsGray) { pattern_global(c, (const uint8_t[8]){0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55}); }
BRIDGE(b_GetQDGlobalsLightGray)
{
    pattern_global(c, (const uint8_t[8]){0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22});
}
BRIDGE(b_GetQDGlobalsDarkGray)
{
    pattern_global(c, (const uint8_t[8]){0x77, 0xdd, 0x77, 0xdd, 0x77, 0xdd, 0x77, 0xdd});
}

static uint32_t main_device(void)
{
    uint32_t get = bridge_lookup("_GetMainDevice");
    return get ? (uint32_t)cpu_call(get, NULL, 0) : 0;
}

BRIDGE(b_GetQDGlobalsScreenBits)
{
    uint32_t out = A(c, 0);
    if (!out) return;
    memset(g2h(out), 0, 14);
    uint32_t gd = main_device();
    if (gd && gr32(gd)) {
        int16_t r[4];
        qd_read_rect(gr32(gd) + 34, r);
        int width = r[3] - r[1];
        gw16(out + 4, (uint16_t)(0x8000 | ((width * 4) & 0x3fff)));
        qd_write_rect(out + 6, r);
    }
    R32(c, out);
}

static int hex_digit(int ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return 0;
}

BRIDGE(b_StuffHex)
{
    uint32_t out = A(c, 0), s = A(c, 1);
    if (!out || !s) return;
    int n = gr8(s);
    for (int k = 0; k < n; ++k) {
        int digit = hex_digit(gr8(s + 1 + (uint32_t)k));
        uint32_t at = out + (uint32_t)k / 2;
        if (k & 1) gw8(at, (uint8_t)((gr8(at) & 0xf0) | digit));
        else gw8(at, (uint8_t)((gr8(at) & 0x0f) | digit << 4));
    }
}

uint32_t qd_pack_bits(const uint8_t *src, uint32_t n, uint8_t *out)
{
    uint32_t i = 0, o = 0;
    while (i < n) {
        uint32_t run = 1;
        while (i + run < n && run < 128 && src[i + run] == src[i]) ++run;
        if (run >= 3) {
            out[o++] = (uint8_t)(1 - (int)run);
            out[o++] = src[i];
            i += run;
            continue;
        }
        uint32_t start = i, count = 0;
        while (i < n && count < 128) {
            if (i + 2 < n && src[i] == src[i + 1] && src[i] == src[i + 2]) break;
            ++i;
            ++count;
        }
        out[o++] = (uint8_t)(count - 1);
        memcpy(out + o, src + start, count);
        o += count;
    }
    return o;
}

BRIDGE(b_PackBits)
{
    uint32_t sp = A(c, 0), dp = A(c, 1);
    int n = (int16_t)A(c, 2);
    if (!sp || !dp || n <= 0) return;
    uint32_t src = gr32(sp), dst = gr32(dp);
    uint8_t *out = malloc((size_t)n + (size_t)n / 128 + 2);
    uint32_t produced = qd_pack_bits(g2h(src), (uint32_t)n, out);
    memcpy(g2h(dst), out, produced);
    free(out);
    gw32(sp, src + (uint32_t)n);
    gw32(dp, dst + produced);
}

BRIDGE(b_UnpackBits)
{
    uint32_t sp = A(c, 0), dp = A(c, 1);
    int want = (int16_t)A(c, 2);
    if (!sp || !dp || want <= 0) return;
    uint32_t src = gr32(sp), dst = gr32(dp);
    int got = 0;
    while (got < want) {
        int8_t flag = (int8_t)gr8(src++);
        if (flag == -128) continue;
        if (flag >= 0) {
            for (int k = 0; k <= flag; ++k) {
                uint8_t b = gr8(src++);
                if (got < want) gw8(dst + (uint32_t)got, b);
                ++got;
            }
        } else {
            uint8_t b = gr8(src++);
            for (int k = 0; k < 1 - flag; ++k) {
                if (got < want) gw8(dst + (uint32_t)got, b);
                ++got;
            }
        }
    }
    gw32(sp, src);
    gw32(dp, dst + (uint32_t)(got < want ? got : want));
}

static const struct bridge_def defs[] = {
    BFN("_QDError", b_QDError),
    BFN("_SetQDError", b_SetQDError),
    BFN("_AddPt", b_AddPt),
    BFN("_SubPt", b_SubPt),
    BFN("_SetPt", b_SetPt),
    BFN("_EqualPt", b_EqualPt),
    BFN("_Pt2Rect", b_Pt2Rect),
    BFN("_DeltaPoint", b_DeltaPoint),
    BFN("_deltapoint", b_deltapoint),
    BFN("_PtToAngle", b_PtToAngle),
    BFN("_SlopeFromAngle", b_SlopeFromAngle),
    BFN("_AngleFromSlope", b_AngleFromSlope),
    BFN("_MapPt", b_MapPt),
    BFN("_MapRect", b_MapRect),
    BFN("_ScalePt", b_ScalePt),
    BFN("_Random", b_Random),
    BFN("_GetQDGlobalsRandomSeed", b_GetQDGlobalsRandomSeed),
    BFN("_SetQDGlobalsRandomSeed", b_SetQDGlobalsRandomSeed),
    BFN("_GetQDGlobalsWhite", b_GetQDGlobalsWhite),
    BFN("_GetQDGlobalsBlack", b_GetQDGlobalsBlack),
    BFN("_GetQDGlobalsGray", b_GetQDGlobalsGray),
    BFN("_GetQDGlobalsLightGray", b_GetQDGlobalsLightGray),
    BFN("_GetQDGlobalsDarkGray", b_GetQDGlobalsDarkGray),
    BFN("_GetQDGlobalsScreenBits", b_GetQDGlobalsScreenBits),
    BFN("_StuffHex", b_StuffHex),
    BFN("_PackBits", b_PackBits),
    BFN("_UnpackBits", b_UnpackBits),
};

void qd_misc_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
