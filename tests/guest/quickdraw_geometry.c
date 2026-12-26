// sdk: 10.6
/* QuickDraw phase 1: point and rectangle arithmetic, mapping, Random, StuffHex, PackBits.
   docs/specs/quickdraw.md, "Phase 1". Expected output written from the documentation:
   - Inside Macintosh: Imaging With QuickDraw (1994), ch. 2 AddPt, SubPt, SetPt, EqualPt,
     DeltaPoint; ch. 3 Pt2Rect, PtToAngle (0 at 12 o'clock, clockwise, a line through the
     rectangle's upper-right corner is 45 even when it isn't square), ScalePt (its own example:
     twice as wide and three times as tall turns 3 by 2 into 6 by 6; the minimum result is
     (1,1)), MapPt and MapRect (corners map to corners).
   - Universal Binary Programming Guidelines, "QuickDraw Routines": DeltaPoint's horizontal
     difference is the low 16 bits and the vertical difference the high 16 bits.
   - Inside Macintosh: Operating System Utilities, Random (a value in -32767..32767 that
     depends only on randSeed, which InitGraf sets to 1) and StuffHex.
   - Technical Note TN1023 "Understanding PackBits": its worked example, packed exactly. */
#include <Carbon/Carbon.h>
#include <stdio.h>

int main(void)
{
    Point a, b;
    SetPt(&a, 10, 20);
    SetPt(&b, 3, 4);
    printf("SetPt %d,%d\n", a.h, a.v);
    AddPt(b, &a);
    printf("AddPt %d,%d\n", a.h, a.v);
    SubPt(b, &a);
    SubPt(b, &a);
    printf("SubPt twice %d,%d equal %d %d\n", a.h, a.v, EqualPt(a, a), EqualPt(a, b));
    long delta = DeltaPoint(a, b);
    printf("DeltaPoint low %d high %d\n", (short)(delta & 0xFFFF), (short)(delta >> 16));
    Rect r;
    Pt2Rect(a, b, &r);
    printf("Pt2Rect %d %d %d %d\n", r.top, r.left, r.bottom, r.right);

    Rect box = {0, 0, 50, 100};
    static const short pts[][2] = {{50, 0}, {100, 25}, {50, 50}, {0, 25}, {100, 0}, {100, 50}, {0, 50}, {0, 0}};
    printf("PtToAngle");
    for (int k = 0; k < 8; ++k) {
        Point p;
        short angle = -1;
        SetPt(&p, pts[k][0], pts[k][1]);
        PtToAngle(&box, p, &angle);
        printf(" %d", angle);
    }
    printf("\n");

    Rect src = {0, 0, 10, 10}, dst = {0, 0, 30, 20};
    Point s;
    SetPt(&s, 3, 2);
    ScalePt(&s, &src, &dst);
    printf("ScalePt %d,%d\n", s.h, s.v);
    Rect tiny = {0, 0, 1, 1};
    SetPt(&s, 1, 1);
    ScalePt(&s, &src, &tiny);
    printf("ScalePt minimum %d,%d\n", s.h, s.v);
    Rect from = {10, 20, 30, 60}, to = {100, 200, 140, 280};
    Point m;
    SetPt(&m, 40, 20);
    MapPt(&m, &from, &to);
    printf("MapPt %d,%d\n", m.h, m.v);
    SetPt(&m, 20, 10);
    MapPt(&m, &from, &to);
    printf("MapPt corner %d,%d\n", m.h, m.v);
    Rect mr = {15, 30, 25, 50};
    MapRect(&mr, &from, &to);
    printf("MapRect %d %d %d %d\n", mr.top, mr.left, mr.bottom, mr.right);

    printf("initial seed %ld\n", (long)GetQDGlobalsRandomSeed());
    short first[6], again[6];
    int in_range = 1;
    for (int k = 0; k < 6; ++k) {
        first[k] = Random();
        if (first[k] < -32767) in_range = 0;
    }
    long after = GetQDGlobalsRandomSeed();
    SetQDGlobalsRandomSeed(1);
    for (int k = 0; k < 6; ++k) again[k] = Random();
    printf("Random in range %d, repeats from the same seed %d, seed moved %d\n", in_range,
           !memcmp(first, again, sizeof first), after != 1);

    unsigned char hex[4] = {0, 0, 0, 0};
    static const unsigned char digits[] = {8, '0', '1', '2', '3', 'A', 'B', 'c', 'd'};
    StuffHex(hex, digits);
    printf("StuffHex %02x %02x %02x %02x\n", hex[0], hex[1], hex[2], hex[3]);

    static const unsigned char plain[24] = {0xAA, 0xAA, 0xAA, 0x80, 0x00, 0x2A, 0xAA, 0xAA, 0xAA, 0xAA, 0x80, 0x00,
                                            0x2A, 0x22, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA};
    unsigned char packed[64], unpacked[24];
    memset(packed, 0, sizeof packed);
    Ptr sp = (Ptr)plain, dp = (Ptr)packed;
    PackBits(&sp, &dp, 24);
    printf("PackBits consumed %d produced %d:", (int)(sp - (Ptr)plain), (int)(dp - (Ptr)packed));
    for (int k = 0; k < (int)(dp - (Ptr)packed) && k < 32; ++k) printf(" %02X", packed[k]);
    printf("\n");
    memset(unpacked, 0, sizeof unpacked);
    sp = (Ptr)packed;
    dp = (Ptr)unpacked;
    UnpackBits(&sp, &dp, 24);
    printf("UnpackBits consumed %d produced %d same %d\n", (int)(sp - (Ptr)packed), (int)(dp - (Ptr)unpacked),
           !memcmp(unpacked, plain, 24));
    static const unsigned char with_nop[] = {0x80, 0xFE, 0x11, 0x01, 0x22, 0x33};
    memset(unpacked, 0, sizeof unpacked);
    sp = (Ptr)with_nop;
    dp = (Ptr)unpacked;
    UnpackBits(&sp, &dp, 5);
    printf("UnpackBits skips -128: %02x %02x %02x %02x %02x consumed %d\n", unpacked[0], unpacked[1], unpacked[2],
           unpacked[3], unpacked[4], (int)(sp - (Ptr)with_nop));
    return 0;
}
