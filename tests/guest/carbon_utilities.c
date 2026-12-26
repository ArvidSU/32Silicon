// sdk: 10.6
// Atomic counters, bits, fixed point, queues, Pascal strings, collections and descriptor lists.
#include <Carbon/Carbon.h>
#include <CoreServices/CoreServices.h>
#include <CoreServices/../Frameworks/OSServices.framework/Headers/OpenTransport.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void atomics(void)
{
    SInt32 v = 5;
    SInt16 h = 0x7fff;
    SInt8 b = -1;
    printf("increment %d", (int)IncrementAtomic(&v));
    printf(" %d", (int)v);
    printf(" decrement %d", (int)DecrementAtomic(&v));
    printf(" %d", (int)v);
    printf(" add %d", (int)AddAtomic(-10, &v));
    printf(" %d", (int)v);
    printf(" 16 bits %d", IncrementAtomic16(&h));
    printf(" %d", h);
    printf(" %d", DecrementAtomic16(&h));
    printf(" %d", h);
    printf(" 8 bits %d", IncrementAtomic8(&b));
    printf(" %d", b);
    printf(" %d", DecrementAtomic8(&b));
    printf(" %d\n", b);
    UInt32 u = 0xf0f0;
    printf("or %x", (unsigned)BitOrAtomic(0xf, &u));
    printf(" %x", (unsigned)u);
    printf(" and %x", (unsigned)BitAndAtomic(0xff, &u));
    printf(" %x", (unsigned)u);
    printf(" xor %x", (unsigned)BitXorAtomic(0xf, &u));
    printf(" %x\n", (unsigned)u);
    printf("swap %d", CompareAndSwap(u, 9, &u));
    printf(" %u", (unsigned)u);
    printf(" %d", CompareAndSwap(8, 10, &u));
    printf(" %u\n", (unsigned)u);
    SInt32 ot = 40;
    printf("open transport %d", (int)OTAtomicAdd32(2, &ot));
    printf(" %d\n", (int)ot);
}

static void bits(void)
{
    UInt8 field[4] = {0, 0, 0, 0};
    BitSet(field, 0);
    BitSet(field, 9);
    BitSet(field, 31);
    printf("set %02x %02x %02x %02x", field[0], field[1], field[2], field[3]);
    printf(" test %d %d %d", BitTst(field, 0), BitTst(field, 1), BitTst(field, 9));
    BitClr(field, 9);
    BitClr(field, 1);
    printf(" clear %02x %02x %02x %02x\n", field[0], field[1], field[2], field[3]);
    printf("and %lx or %lx xor %lx not %lx shift %lx %lx hi %x lo %x\n", BitAnd(0xff00, 0x0ff0), BitOr(0xff00, 0x0ff0),
           BitXor(0xff00, 0x0ff0), BitNot(0xff), BitShift(1, 4), BitShift(0x100, -4), HiWord(0x12345678),
           LoWord(0x12345678));
}

static void fixed(void)
{
    static const Fixed in[] = {0, 0x10000, 0x18000, -0x18000, 0x8000, 0x7fff, -0x8000, 0x7fffffff, (Fixed)0x80000000};
    for (int k = 0; k < 9; ++k)
        printf("fixed %lx: long %ld frac %lx double %.6f round %d\n", (long)in[k], Fix2Long(in[k]),
               (long)Fix2Frac(in[k]), Fix2X(in[k]), FixRound(in[k]));
    static const long whole[] = {0, 1, -1, 32767, 32768, -32768, -32769, 100000};
    for (int k = 0; k < 8; ++k)
        printf("long %ld: %lx\n", whole[k], (long)Long2Fix(whole[k]));
    static const double real[] = {0, 1.5, -1.5, 0.00001, 32767.99999, 32768, -32768, -40000, 1e10};
    for (int k = 0; k < 9; ++k)
        printf("double %g: fixed %lx frac %lx\n", real[k], (long)X2Fix(real[k]), (long)X2Frac(real[k]));
    printf("multiply %lx %lx divide %lx %lx %lx ratio %lx %lx %lx\n", (long)FixMul(0x18000, 0x20000),
           (long)FixMul(0x7fff0000, 0x7fff0000), (long)FixDiv(0x30000, 0x20000), (long)FixDiv(0x10000, 0),
           (long)FixDiv(-0x10000, 0), (long)FixRatio(1, 3), (long)FixRatio(5, 0), (long)FixRatio(-5, 0));
}

static void queues(void)
{
    QElem a, b, c;
    QHdr q;
    memset(&q, 0, sizeof(q));
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    memset(&c, 0, sizeof(c));
    printf("empty %d", Dequeue(&a, &q));
    Enqueue(&a, &q);
    Enqueue(&b, &q);
    Enqueue(&c, &q);
    printf(" order %d ends %d", q.qHead == &a && a.qLink == &b && b.qLink == &c && !c.qLink, q.qTail == &c);
    printf(" middle %d", Dequeue(&b, &q));
    printf(" %d again %d", a.qLink == &c, Dequeue(&b, &q));
    printf(" last %d", Dequeue(&c, &q));
    printf(" tail %d", q.qTail == &a);
    printf(" first %d", Dequeue(&a, &q));
    printf(" gone %d flags %d\n", !q.qHead && !q.qTail, q.qFlags);
}

static void times(void)
{
    UnsignedWide start, end;
    Microseconds(&start);
    UInt32 ticks = 0;
    UInt32 before = TickCount();
    Delay(6, &ticks);
    Microseconds(&end);
    UInt64 took = UnsignedWideToUInt64(end) - UnsignedWideToUInt64(start);
    printf("delay %d ticks %d\n", took >= 90000 && took < 1000000, ticks >= before + 5 && ticks <= TickCount());
    AbsoluteTime zero = {0, 0};
    AbsoluteTime t = AddNanosecondsToAbsolute(UInt64ToUnsignedWide(5000000000ULL), zero);
    printf("nanoseconds %llu", UnsignedWideToUInt64(AbsoluteToNanoseconds(t)));
    t = NanosecondsToAbsolute(UInt64ToUnsignedWide(123456789012ULL));
    printf(" %llu\n", UnsignedWideToUInt64(AbsoluteToNanoseconds(t)));
    CFAbsoluteTime cf = -1;
    LongDateTime when = 3500000000LL;
    printf("long date %d", (int)UCConvertLongDateTimeToCFAbsoluteTime(when, &cf));
    printf(" %.0f", cf);
    printf(" %d", (int)UCConvertLongDateTimeToCFAbsoluteTime(0, &cf));
    printf(" %.0f", cf);
    printf(" back %d", (int)UCConvertCFAbsoluteTimeToLongDateTime(60.75, &when));
    printf(" %lld\n", when);
    UInt32 seconds = 0;
    printf("seconds %d", (int)UCConvertCFAbsoluteTimeToSeconds(60.75, &seconds));
    printf(" %u", (unsigned)seconds);
    printf(" back %d", (int)UCConvertSecondsToCFAbsoluteTime(seconds, &cf));
    printf(" %.0f", cf);
    printf(" too early %d", (int)UCConvertCFAbsoluteTimeToSeconds(-1e10, &seconds));
    printf(" %u", (unsigned)seconds);
    printf(" too late %d", (int)UCConvertCFAbsoluteTimeToSeconds(1e10, &seconds));
    printf(" %u\n", (unsigned)seconds);
}

static void strings(void)
{
    Str255 p;
    char s[300];
    CopyCStringToPascal("hello", p);
    printf("pascal %d %.5s", p[0], p + 1);
    CopyPascalStringToC(p, s);
    printf(" c %s", s);
    memset(s, 'x', 299);
    s[299] = 0;
    CopyCStringToPascal(s, p);
    printf(" long %d", p[0]);
    CopyCStringToPascal("", p);
    printf(" empty %d", p[0]);
    strcpy(s, "in place");
    CopyCStringToPascal(s, (UInt8 *)s);
    printf(" %d %.8s", s[0], s + 1);
    CopyPascalStringToC((UInt8 *)s, s);
    printf(" %s\n", s);
}

static OSStatus handler(const AppleEvent *event, AppleEvent *reply, void *context)
{
    return 0;
}

static void routines(void)
{
    AEEventHandlerUPP ae = NewAEEventHandlerUPP(handler);
    printf("routine pointers %d", ae == (void *)handler);
    DisposeAEEventHandlerUPP(ae);
    TimerUPP timer = NewTimerUPP((TimerProcPtr)handler);
    printf(" %d", timer == (void *)handler);
    DisposeTimerUPP(timer);
    OTNotifyUPP notify = NewOTNotifyUPP((OTNotifyProcPtr)handler);
    printf(" %d\n", notify == (void *)handler);
    DisposeOTNotifyUPP(notify);
    printf("a5 %d %d\n", (int)(SetA5(0) == SetCurrentA5()), (int)(SetCurrentA5() == SetA5(0)));
    Ptr p = NewPtrClear(100);
    int clear = 1;
    for (int k = 0; k < 100; ++k)
        clear &= p[k] == 0;
    printf("clear pointer %d size %ld error %d", clear, GetPtrSize(p), MemError());
    DisposePtr(p);
    p = NewPtrClear(0);
    printf(" empty %d %ld", p != NULL, GetPtrSize(p));
    p = NewPtrClear(-1);
    printf(" negative %d %d\n", p != NULL, MemError());
}

static void collections(void)
{
    Collection c = NewCollection();
    long value = 42, size = 0;
    printf("collection %d", c != NULL);
    printf(" add %d %d %d", AddCollectionItem(c, 'TAGA', 1, 4, &value), AddCollectionItem(c, 'TAGA', 5, 3, "abc"),
           AddCollectionItem(c, 'TAGB', 1, 0, NULL));
    printf(" count %ld tags %ld tagged %ld\n", CountCollectionItems(c), CountCollectionTags(c),
           CountTaggedCollectionItems(c, 'TAGA'));
    char data[16] = "";
    size = sizeof(data);
    int err = GetTaggedCollectionItem(c, 'TAGA', 2, &size, data);
    printf("second %d size %ld %s", err, size, data);
    err = GetTaggedCollectionItem(c, 'TAGA', 3, &size, data);
    printf(" third %d", err);
    err = GetTaggedCollectionItem(c, 'NONE', 1, &size, data);
    printf(" none %d", err);
    size = 2;
    err = GetCollectionItem(c, 'TAGA', 5, &size, data);
    printf(" short buffer %d %ld", err, size);
    err = GetCollectionItem(c, 'TAGA', 9, &size, data);
    printf(" missing %d\n", err);
    long id = 0, attributes = 0, index = 0;
    err = GetTaggedCollectionItemInfo(c, 'TAGA', 2, &id, &index, &size, &attributes);
    printf("info %d id %ld size %ld attributes %lx\n", err, id, size, attributes);
    printf("remove %d again %d", RemoveCollectionItem(c, 'TAGA', 1), RemoveCollectionItem(c, 'TAGA', 1));
    printf(" count %ld", CountCollectionItems(c));
    Collection copy = CopyCollection(c, NULL);
    EmptyCollection(c);
    printf(" emptied %ld copy %ld owners %ld", CountCollectionItems(c), CountCollectionItems(copy),
           CountCollectionOwners(c));
    CloneCollection(c);
    printf(" %ld", CountCollectionOwners(c));
    DisposeCollection(c);
    printf(" %ld\n", CountCollectionOwners(c));
    DisposeCollection(c);
    DisposeCollection(copy);
}

static void descriptors(void)
{
    AEDescList list;
    AEDesc item = {0, 0};
    AEKeyword key = 0;
    AECreateList(NULL, 0, false, &list);
    SInt32 number = 1234567;
    AEPutPtr(&list, 0, typeSInt32, &number, 4);
    AEPutPtr(&list, 0, typeUTF8Text, "text", 4);
    printf("item %d", (int)AEGetNthDesc(&list, 1, typeWildCard, &key, &item));
    AEGetDescData(&item, &number, 4);
    printf(" type %d key %d value %d", item.descriptorType == typeSInt32, key == typeWildCard, (int)number);
    AEDisposeDesc(&item);
    printf(" as text %d", (int)AEGetNthDesc(&list, 1, typeUTF8Text, NULL, &item));
    char text[32] = "";
    AEGetDescData(&item, text, 31);
    printf(" %s", text);
    AEDisposeDesc(&item);
    printf(" past the end %d zero %d not a list %d", (int)AEGetNthDesc(&list, 3, typeWildCard, &key, &item),
           (int)AEGetNthDesc(&list, 0, typeWildCard, &key, &item),
           (int)AEGetNthDesc(&item, 1, typeWildCard, &key, &item));
    printf(" no conversion %d\n", (int)AEGetNthDesc(&list, 2, typeFSRef, &key, &item));
    AEDisposeDesc(&list);
}

static void activity(void)
{
    int accepted = 0;
    for (int k = 0; k < 256; ++k) accepted += UpdateSystemActivity((UInt8)k) == noErr;
    printf("activity %d idle %d unknown %d accepted %d\n", (int)UpdateSystemActivity(OverallAct),
           (int)UpdateSystemActivity(IdleActivity), (int)UpdateSystemActivity(77), accepted);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    atomics();
    bits();
    fixed();
    queues();
    times();
    strings();
    routines();
    collections();
    descriptors();
    activity();
    return 0;
}
