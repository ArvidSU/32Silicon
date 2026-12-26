// sdk: 10.6
// Durations, absolute times and fixed point numbers.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define U(w) UnsignedWideToUInt64(w)

static AbsoluteTime AB(UInt64 v)
{
    return UInt64ToUnsignedWide(v);
}

static Nanoseconds NS(UInt64 v)
{
    return UInt64ToUnsignedWide(v);
}

int main(void)
{
    AbsoluteTime a = UpTime();
    usleep(30000);
    AbsoluteTime b = UpTime();
    UInt64 d = U(AbsoluteDeltaToNanoseconds(b, a));
    printf("delta ns ok %d", d >= 30000000 && d < 300000000);
    int dd = AbsoluteDeltaToDuration(b, a);
    printf(" duration ok %d", dd >= 30 && dd < 300);
    d = U(AbsoluteToNanoseconds(b)) - U(AbsoluteToNanoseconds(a));
    printf(" abs ok %d", d >= 30000000 && d < 300000000);
    printf(" reverse %llu %d\n", U(AbsoluteDeltaToNanoseconds(a, b)), (int)AbsoluteDeltaToDuration(a, b));
    printf("ns->abs->ns %llu %llu", U(AbsoluteToNanoseconds(NanosecondsToAbsolute(NS(123456789)))),
           U(AbsoluteToNanoseconds(NanosecondsToAbsolute(NS(1ull << 40)))));
    printf(" add %llu",
           U(AbsoluteToNanoseconds(AddNanosecondsToAbsolute(NS(1000000), NanosecondsToAbsolute(NS(5000000))))));
    printf(" add dur %llu", U(AbsoluteToNanoseconds(AddDurationToAbsolute(7, NanosecondsToAbsolute(NS(5000000))))));
    printf(" us %llu", U(AbsoluteToNanoseconds(AddDurationToAbsolute(-7, NanosecondsToAbsolute(NS(5000000))))));
    printf(" sub %llu", U(AbsoluteToNanoseconds(SubDurationFromAbsolute(3, NanosecondsToAbsolute(NS(5000000))))));
    printf(" subns %llu",
           U(AbsoluteToNanoseconds(SubNanosecondsFromAbsolute(NS(3000), NanosecondsToAbsolute(NS(5000000))))));
    printf(" under %llu", U(SubNanosecondsFromAbsolute(NS(9000000), NanosecondsToAbsolute(NS(5000000)))));
    printf(" subdur under %llu", U(SubDurationFromAbsolute(9, NanosecondsToAbsolute(NS(5000000)))));
    printf(" subabs %llu %llu\n", U(SubAbsoluteFromAbsolute(AB(10), AB(3))), U(SubAbsoluteFromAbsolute(AB(3), AB(10))));
    UInt64 v[] = {0,
                  1,
                  999,
                  1000,
                  999999,
                  1000000,
                  1500000,
                  2147483000ull,
                  2147483647ull * 1000,
                  2147483647ull * 1000000,
                  2147483648ull * 1000000,
                  1ull << 62};
    for (int i = 0; i < 12; i++)
        printf("%lld ", (long long)AbsoluteToDuration(NanosecondsToAbsolute(NS(v[i]))));
    printf("\n");
    for (int i = 0; i < 12; i++)
        printf("%lld ", (long long)AbsoluteDeltaToDuration(NanosecondsToAbsolute(NS(v[i])), AB(0)));
    printf("\n");
    SInt32 du[] = {0, 1, -1, 1000, -1000, 0x7fffffff, 0x80000000, -0x7fffffff};
    for (int i = 0; i < 8; i++)
        printf("%llu ", U(DurationToNanoseconds(du[i])));
    printf("\n");
    for (int i = 0; i < 12; i++)
        printf("%lld ", (long long)NanosecondsToDuration(NS(v[i])));
    printf("\n");
    for (int i = 0; i < 8; i++)
        printf("%llu ", U(AbsoluteToNanoseconds(DurationToAbsolute(du[i]))));
    printf("\n");
    AbsoluteTime m;
    UInt32 r1, r2, r3, r4;
    r1 = r2 = 1;
    printf("timebase num %d den %d\n", (int)r1 > 0, (int)r2);
    UnsignedWide us;
    Microseconds(&us);
    UnsignedWide us2;
    usleep(20000);
    Microseconds(&us2);
    d = U(us2) - U(us);
    printf("microseconds %d", d >= 20000 && d < 200000);
    UInt32 t0 = TickCount(), fin = 0;
    Delay(6, &fin);
    UInt32 t1 = TickCount();
    printf(" delay %d fin %d", (int)(t1 - t0 >= 5 && t1 - t0 < 20), (int)(t1 - fin < 2));
    Delay(0, &fin);
    printf(" zero fin %d", (int)(TickCount() - fin < 3));
    Delay(1, 0);
    printf(" nil ok");
    unsigned long long up = U(AbsoluteToNanoseconds(UpTime()));
    printf(" tick vs up %d micro vs up %d\n",
           (int)(llabs((long long)TickCount() - (long long)(up * 60 / 1000000000)) < 60 * 60 * 24 * 30),
           llabs((long long)U(us2) - (long long)(up / 1000)) < 2000000);
    SInt32 s = 5;
    printf("atomics %d %d", (int)IncrementAtomic(&s), (int)s);
    printf(" %d %d", (int)DecrementAtomic(&s), (int)s);
    printf(" add %d %d", (int)AddAtomic(10, &s), (int)s);
    UInt32 o = 0xf0;
    printf(" and %lx %lx", BitAndAtomic(0x30, &o), o);
    printf(" or %lx %lx", BitOrAtomic(3, &o), o);
    printf(" xor %lx %lx", BitXorAtomic(1, &o), o);
    printf(" cas %d %lx %d %lx", CompareAndSwap(0x32, 0x99, &o), o, CompareAndSwap(0x32, 1, &o), o);
    SInt16 s16 = 32767;
    printf(" 16 %d %d", IncrementAtomic16(&s16), s16);
    SInt8 s8 = -128;
    printf(" 8 %d %d", DecrementAtomic8(&s8), s8);
    UInt8 bits[4] = {0};
    printf(" tas %d %x %d tac %d %x\n", TestAndSet(0, bits), bits[0], TestAndSet(9, bits), TestAndClear(0, bits),
           bits[1]);
    UInt8 bb[4] = {0x80, 1, 0, 0xff};
    printf("bittst %d %d %d", BitTst(bb, 0), BitTst(bb, 1), BitTst(bb, 15));
    BitClr(bb, 24);
    BitSet(bb, 17);
    printf(" clr %x set %x", bb[3], bb[2]);
    printf(" and %lx or %lx xor %lx not %lx shift %lx %lx %lx %lx\n", BitAnd(0xf0f0, 0xff), BitOr(1, 2), BitXor(3, 1),
           BitNot(0), BitShift(1, 4), BitShift(0x80000000, -4), BitShift(1, 32), BitShift(1, 40));
    printf("neg shift %lx %lx %lx\n", BitShift(0x80000000, -32), BitShift(0x80000000, -33), BitShift(0x80000000, -31));
    printf("fix %d %d %d", (int)Fix2Long(0x18000), (int)Fix2Long(0x17fff), (int)Fix2Long(-0x18000));
    printf(" long2fix %lx %lx %lx", Long2Fix(3), Long2Fix(-3), Long2Fix(40000));
    printf(" fix2x %g %g x2fix %lx %lx %lx", Fix2X(0x18000), Fix2X(-0x4000), X2Fix(1.5), X2Fix(1e9), X2Fix(-1e9));
    printf(" frac %lx %g %lx %lx", X2Frac(1.5), Frac2X(0x60000000), Fix2Frac(0x18000), Frac2Fix(0x60000000));
    printf(" ratio %lx %lx %lx %lx round %d %d %d hi %d lo %d\n", FixRatio(3, 2), FixRatio(1, 0), FixRatio(-1, 0),
           FixRatio(-3, 4), FixRound(0x18000), FixRound(-0x18000), FixRound(0x7fffffff), HiWord(0x12345),
           LoWord(0x18000));
    QHdr h;
    memset(&h, 0, sizeof h);
    QElem e1, e2, e3;
    memset(&e1, 0, sizeof e1);
    e2 = e3 = e1;
    Enqueue(&e1, &h);
    Enqueue(&e2, &h);
    Enqueue(&e3, &h);
    printf("queue head %d tail %d chain %d %d", h.qHead == &e1, h.qTail == &e3, e1.qLink == &e2, e3.qLink == 0);
    int e = Dequeue(&e2, &h);
    printf(" dequeue %d %d", e, e1.qLink == &e3);
    e = Dequeue(&e2, &h);
    printf(" again %d", e);
    e = Dequeue(&e3, &h);
    printf(" tail %d %d", e, h.qTail == &e1);
    e = Dequeue(&e1, &h);
    printf(" last %d %d %d", e, h.qHead == 0, h.qTail == 0);
    e = Dequeue(&e1, &h);
    printf(" empty %d\n", e);
    char pb[300];
    unsigned char ps[300];
    CopyCStringToPascal("hello", ps);
    printf("c2p %d %.5s", ps[0], ps + 1);
    CopyPascalStringToC(ps, pb);
    printf(" p2c %s", pb);
    char lng[400];
    memset(lng, 'x', 399);
    lng[399] = 0;
    CopyCStringToPascal(lng, ps);
    printf(" long %d", ps[0]);
    strcpy(pb, "in place");
    CopyCStringToPascal(pb, (unsigned char *)pb);
    printf(" same %d %.8s", pb[0], pb + 1);
    CopyPascalStringToC((unsigned char *)pb, pb);
    printf(" %s\n", pb);
    long a5 = SetCurrentA5();
    long x = SetA5(5);
    printf("a5 %ld %ld %ld\n", a5, x, SetA5(0));
    return 0;
}
