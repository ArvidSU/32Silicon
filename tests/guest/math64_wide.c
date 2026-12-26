// sdk: 10.6
// 64-bit arithmetic of CarbonCore as functions, wide numbers, and atomic operations on small integers.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wformat"
#include <CoreServices/CoreServices.h>
#include <math.h>
#include <stdio.h>

static const SInt64 values[] = {0, 1, -1, 7, -7, 1000000007, -5000000000LL, 0x123456789ABCDEFLL, 0x7FFFFFFFFFFFFFFFLL, (SInt64)0x8000000000000000ULL};
#define COUNT (sizeof(values) / sizeof(values[0]))

#define PAIRS(name, format, type) \
    do { \
        printf(#name); \
        for (unsigned k = 0; k < COUNT; ++k) \
            printf(" " format, (name)((type)values[k], (type)values[(k * 3 + 5) % COUNT])); \
        printf("\n"); \
    } while (0)
#define ONES(name, format, type) \
    do { \
        printf(#name); \
        for (unsigned k = 0; k < COUNT; ++k) \
            printf(" " format, (name)((type)values[k])); \
        printf("\n"); \
    } while (0)
#define SHIFTS(name, type) \
    do { \
        static const UInt32 by[] = {0, 1, 31, 32, 33, 63, 64, 65, 127, 128, 129}; \
        printf(#name); \
        for (unsigned k = 0; k < sizeof(by) / sizeof(by[0]); ++k) \
            printf(" %llx/%llx", (UInt64)(name)((type)0x123456789ABCDEFLL, by[k]), (UInt64)(name)((type)0xF23456789ABCDEF1ULL, by[k])); \
        printf("\n"); \
    } while (0)

static void show(const char *name, const wide *w) { printf(" %s%d:%u", name, (int)w->hi, (unsigned)w->lo); }

int main(void)
{
    printf("S64Max %lld S64Min %lld U64Max %llu\n", (S64Max)(), (S64Min)(), (U64Max)());
    PAIRS(S64Add, "%lld", SInt64);
    PAIRS(S64Subtract, "%lld", SInt64);
    PAIRS(S64Multiply, "%lld", SInt64);
    PAIRS(U64Add, "%llu", UInt64);
    PAIRS(U64Subtract, "%llu", UInt64);
    PAIRS(U64Multiply, "%llu", UInt64);
    PAIRS(S64Compare, "%d", SInt64);
    PAIRS(U64Compare, "%d", UInt64);
    PAIRS(S64And, "%d", SInt64);
    PAIRS(S64Or, "%d", SInt64);
    PAIRS(S64Eor, "%d", SInt64);
    PAIRS(U64And, "%d", UInt64);
    PAIRS(U64Or, "%d", UInt64);
    PAIRS(U64Eor, "%d", UInt64);
    PAIRS(S64BitwiseAnd, "%llx", SInt64);
    PAIRS(S64BitwiseOr, "%llx", SInt64);
    PAIRS(S64BitwiseEor, "%llx", SInt64);
    PAIRS(U64BitwiseAnd, "%llx", UInt64);
    PAIRS(U64BitwiseOr, "%llx", UInt64);
    PAIRS(U64BitwiseEor, "%llx", UInt64);
    ONES(S64Negate, "%lld", SInt64);
    ONES(S64Not, "%d", SInt64);
    ONES(U64Not, "%d", UInt64);
    ONES(S64BitwiseNot, "%llx", SInt64);
    ONES(U64BitwiseNot, "%llx", UInt64);
    ONES(S64Set, "%lld", SInt32);
    ONES(S64SetU, "%lld", UInt32);
    ONES(U64Set, "%llu", SInt32);
    ONES(U64SetU, "%llu", UInt32);
    ONES(S32Set, "%d", SInt64);
    ONES(U32SetU, "%u", UInt64);
    ONES(SInt64ToUInt64, "%llu", SInt64);
    ONES(UInt64ToSInt64, "%lld", UInt64);
    SHIFTS(S64ShiftLeft, SInt64);
    SHIFTS(S64ShiftRight, SInt64);
    SHIFTS(U64ShiftLeft, UInt64);
    SHIFTS(U64ShiftRight, UInt64);

    static const SInt64 divisors[] = {3, -3, 1, -1, 10000000000LL, 0x7FFFFFFFFFFFFFFFLL};
    printf("S64Divide");
    for (unsigned k = 0; k < COUNT; ++k)
        for (unsigned d = 0; d < 6; ++d) {
            if (values[k] == (S64Min)() && divisors[d] == -1)
                continue;
            SInt64 rest = 99;
            SInt64 quotient = (S64Divide)(values[k], divisors[d], &rest);
            printf(" %lld,%lld", quotient, rest);
        }
    printf("\nU64Divide");
    for (unsigned k = 0; k < COUNT; ++k)
        for (unsigned d = 0; d < 6; ++d) {
            UInt64 rest = 99;
            UInt64 quotient = (U64Divide)((UInt64)values[k], (UInt64)divisors[d], &rest);
            printf(" %llu,%llu", quotient, rest);
        }
    printf("\nno remainder %lld %llu\n", (S64Divide)(-100, 7, NULL), (U64Divide)(100, 7, NULL));

    static const wide wides[] = {{0, 0}, {0, 5}, {-1, 0xFFFFFFFBu}, {1, 0}, {-2, 0x80000000u}, {0x12345678, 0x9ABCDEF0u}, {0x7FFFFFFF, 0xFFFFFFFFu}, {(SInt32)0x80000000, 0}};
    for (unsigned k = 0; k < 8; ++k) {
        wide a = wides[k], other = wides[(k * 3 + 2) % 8], *back;
        printf("wide %u", k);
        a = wides[k]; back = WideNegate(&a); show("neg ", &a); printf("%s", back == &a ? "" : " elsewhere");
        a = wides[k]; WideSubtract(&a, &other); show("sub ", &a);
        a = wides[k]; WideAdd(&a, &other); show("add ", &a);
        for (int s = -33; s <= 64; s += 11) {
            a = wides[k]; WideShift(&a, s); show("sh ", &a);
            a = wides[k]; WideBitShift(&a, s); show("bit ", &a);
        }
        printf(" root %u", (unsigned)WideSquareRoot(&wides[k]));
        printf("\n");
    }
    printf("WideCompare");
    for (unsigned k = 0; k < 8; ++k)
        printf(" %d", WideCompare(&wides[k], &wides[(k * 3 + 2) % 8]));
    printf("\n");
    static const SInt32 by[] = {1, -1, 3, 1000, -1000, 0x7FFFFFFF, 0};
    for (unsigned k = 0; k < 8; ++k) {
        printf("divide %u:", k);
        for (unsigned d = 0; d < 7; ++d) {
            SInt32 rest = 99;
            SInt32 quotient = WideDivide(&wides[k], by[d], &rest);
            printf(" %d,%d", (int)quotient, (int)rest);
            printf(",%d", (int)WideDivide(&wides[k], by[d], NULL));
            printf(",%d", (int)WideDivide(&wides[k], by[d], (SInt32 *)-1));
        }
        printf("\nwide divide %u:", k);
        for (unsigned d = 0; d < 7; ++d) {
            wide a = wides[k];
            SInt32 rest = 99;
            WideWideDivide(&a, by[d], &rest);
            show("", &a);
            printf(",%d", (int)rest);
            a = wides[k];
            WideWideDivide(&a, by[d], (SInt32 *)-1);
            show("", &a);
        }
        printf("\n");
    }

    SInt16 shorts[2] = {100, 0x1234};
    SInt8 bytes[4] = {100, 1, 2, 3};
    printf("AddAtomic16 %d", AddAtomic16(-300, &shorts[0]));
    printf(" %d", AddAtomic16(32767, &shorts[0]));
    printf(" left %d %x\n", shorts[0], shorts[1]);
    printf("AddAtomic8 %d", AddAtomic8(100, &bytes[0]));
    printf(" %d", AddAtomic8(-5, &bytes[1]));
    printf(" left %d %d %d %d\n", bytes[0], bytes[1], bytes[2], bytes[3]);
    UInt16 words[2] = {0xF0F0, 0x1111};
    UInt8 octets[4] = {0xF0, 0xF0, 0xF0, 0x11};
    printf("BitAndAtomic16 %x", BitAndAtomic16(0xFF00, &words[0]));
    printf(" BitOrAtomic16 %x", BitOrAtomic16(0x000F, &words[0]));
    printf(" BitXorAtomic16 %x", BitXorAtomic16(0xFFFF, &words[0]));
    printf(" left %x %x\n", words[0], words[1]);
    printf("BitAndAtomic8 %x", BitAndAtomic8(0x3C, &octets[0]));
    printf(" BitOrAtomic8 %x", BitOrAtomic8(0x0F, &octets[1]));
    printf(" BitXorAtomic8 %x", BitXorAtomic8(0xFF, &octets[2]));
    printf(" left %x %x %x %x\n", octets[0], octets[1], octets[2], octets[3]);

    static const Fixed xs[] = {0, 65536, -65536, 65536, 1, 0x7FFFFFFF, (Fixed)0x80000000, 12345678};
    printf("FixATan2");
    for (unsigned k = 0; k < 8; ++k)
        printf(" %ld", (long)FixATan2(xs[k], xs[(k * 5 + 1) % 8]));
    printf("\n");
    printf("compound %.12g %.12g %.12g\n", compound(0.05, 10), compound(0, 3), compound(-0.5, 2));
    printf("annuity %.12g %.12g %.12g\n", annuity(0.05, 10), annuity(0, 3), annuity(0.01, 360));
    double_t seed = 1;
    printf("randomx");
    for (int k = 0; k < 4; ++k)
        printf(" %.0f", (double)randomx(&seed));
    printf(" left %.0f\n", (double)seed);
    return 0;
}
