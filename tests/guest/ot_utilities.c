// sdk: 10.6
#include "open_transport.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static void hex(const char *name, const void *p, int count)
{
    printf("%s", name);
    for (int k = 0; k < count; ++k) printf(" %02x", ((const unsigned char *)p)[k]);
    printf("\n");
}

static void strings(void)
{
    char a[32], b[32];
    OTStrCopy(a, "open");
    OTStrCat(a, " transport");
    printf("string %s, length %u, equal %d %d %d\n", a, OTStrLength(a), OTStrEqual(a, "open transport"), OTStrEqual(a, "open"),
           OTStrEqual("", ""));
    OTMemset(b, 'x', 8);
    OTMemcpy(b + 2, a, 4);
    OTMemmove(b + 3, b + 2, 4);
    b[8] = 0;
    printf("memory %s, compare %d %d %d\n", b, OTMemcmp("abc", "abc", 3), OTMemcmp("abc", "abd", 3), OTMemcmp("abc", "abd", 2));
    OTMemzero(b, 8);
    hex("zero", b, 9);
}

static void bits(void)
{
    UInt8 byte = 0x10, map[4] = {0xff, 0x0f, 0, 0};
    int s1 = OTAtomicSetBit(&byte, 0), s2 = OTAtomicSetBit(&byte, 0), s3 = OTAtomicSetBit(&byte, 7);
    int c1 = OTAtomicClearBit(&byte, 4), c2 = OTAtomicClearBit(&byte, 4);
    int t1 = OTAtomicTestBit(&byte, 7), t2 = OTAtomicTestBit(&byte, 1);
    printf("atomic bits: set %d %d %d clear %d %d test %d %d -> %02x\n", s1, s2 != 0, s3, c1 != 0, c2, t1 != 0, t2, byte);
    int m1 = OTTestBit(map, 0), m2 = OTTestBit(map, 12), m3 = OTSetBit(map, 12), m4 = OTSetBit(map, 12), m5 = OTClearBit(map, 7);
    printf("map bits: %d %d %d %d %d\n", m1 != 0, m2, m3, m4 != 0, m5 != 0);
    hex("map", map, 4);
    long f1 = OTSetFirstClearBit(map, 0, 32), f2 = OTSetFirstClearBit(map, 0, 32), f3 = OTSetFirstClearBit(map, 20, 12);
    long f4 = OTSetFirstClearBit(map, 0, 5);
    printf("first clear: %ld %ld %ld %ld\n", f1, f2, f3, f4);
    hex("map", map, 4);

    UInt16 half = 1000;
    UInt8 small = 250;
    UInt32 word = 70000;
    int a1 = OTAtomicAdd16(24, (SInt16 *)&half), a2 = OTAtomicAdd8(10, (SInt8 *)&small), a3 = (int)OTAtomicAdd32(-1, (SInt32 *)&word);
    printf("add: %d %d %d -> %u %u %u\n", a1, a2, a3, half, small, (unsigned)word);
    int w1 = OTCompareAndSwap16(1024, 7, &half), w2 = OTCompareAndSwap16(1024, 8, &half);
    int w3 = OTCompareAndSwap8(4, 9, &small), w4 = OTCompareAndSwap8(4, 10, &small);
    int w5 = OTCompareAndSwap32(69999, 5, &word), w6 = OTCompareAndSwap32(69999, 6, &word);
    printf("swap: %d %d %d %d %d %d -> %u %u %u\n", w1, w2, w3, w4, w5, w6, half, small, (unsigned)word);
}

struct item {
    int value;
    OTLink link;
};

static int of(OTLink *link)
{
    return link ? OTGetLinkObject(link, struct item, link)->value : 0;
}

static Boolean bigger(const void *ref, OTLink *link) { return of(link) > *(const int *)ref; }

static void show_list(const char *name, OTLink *link)
{
    printf("%s:", name);
    for (; link; link = link->fNext) printf(" %d", of(link));
    printf("\n");
}

static void lists(void)
{
    struct item i[6];
    for (int k = 0; k < 6; ++k) i[k].value = k + 1, i[k].link.fNext = NULL;
    OTLIFO lifo = {NULL};
    printf("empty lifo %d %d\n", OTLIFODequeue(&lifo) == NULL, OTLIFOStealList(&lifo) == NULL);
    for (int k = 0; k < 4; ++k) OTLIFOEnqueue(&lifo, &i[k].link);
    printf("dequeue %d\n", of(OTLIFODequeue(&lifo)));
    OTLink *stolen = OTLIFOStealList(&lifo);
    show_list("stolen", stolen);
    printf("left %d\n", lifo.fHead != NULL);
    show_list("reversed", OTReverseList(stolen));
    printf("reverse nothing %d\n", OTReverseList(NULL) == NULL);

    OTList list = {NULL};
    printf("empty list %d %d %d %d\n", of(OTGetFirst(&list)), of(OTGetLast(&list)), of(OTRemoveFirst(&list)), of(OTRemoveLast(&list)));
    OTAddLast(&list, &i[1].link);
    OTAddLast(&list, &i[2].link);
    OTAddFirst(&list, &i[0].link);
    OTAddLast(&list, &i[3].link);
    OTAddLast(&list, &i[4].link);
    show_list("list", list.fHead);
    printf("first %d last %d index 0 %d index 4 %d index 5 %d\n", of(OTGetFirst(&list)), of(OTGetLast(&list)),
           of(OTGetIndexedLink(&list, 0)), of(OTGetIndexedLink(&list, 4)), of(OTGetIndexedLink(&list, 5)));
    printf("in list %d %d\n", OTIsInList(&list, &i[3].link), OTIsInList(&list, &i[5].link));
    int two = 2, nine = 9;
    printf("find %d %d\n", of(OTFindLink(&list, bigger, &two)), of(OTFindLink(&list, bigger, &nine)));
    printf("find and remove %d %d\n", of(OTFindAndRemoveLink(&list, bigger, &two)), of(OTFindAndRemoveLink(&list, bigger, &nine)));
    printf("remove %d %d\n", OTRemoveLink(&list, &i[1].link), OTRemoveLink(&list, &i[1].link));
    show_list("list", list.fHead);
    printf("remove last %d first %d\n", of(OTRemoveLast(&list)), of(OTRemoveFirst(&list)));
    show_list("list", list.fHead);

    struct block { int value; void *next; } b[3] = {{1, 0}, {2, 0}, {3, 0}};
    void *head = NULL;
    for (int k = 0; k < 3; ++k) OTEnqueue(&head, &b[k], offsetof(struct block, next));
    printf("queue:");
    for (struct block *p; (p = OTDequeue(&head, offsetof(struct block, next)));) printf(" %d", p->value);
    printf("\n");
}

static void ports(void)
{
    OTPortRef ref = OTCreatePortRef(kOTPCIBus, kOTEthernetDevice, 5, 3);
    UInt16 other = 0;
    printf("port ref %08x: device %d bus %d slot %d", (unsigned)ref, OTGetDeviceTypeFromPortRef(ref),
           OTGetBusTypeFromPortRef(ref), OTGetSlotFromPortRef(ref, &other));
    printf(" other %d\n", other);
    ref = OTSetDeviceTypeInPortRef(ref, kOTModemDevice);
    ref = OTSetBusTypeInPortRef(ref, kOTMotherboardBus);
    printf("port ref %08x: device %d bus %d slot %d\n", (unsigned)ref, OTGetDeviceTypeFromPortRef(ref),
           OTGetBusTypeFromPortRef(ref), OTGetSlotFromPortRef(ref, NULL));
    printf("port ref %08x %08x\n", (unsigned)OTCreatePortRef(kOTLastBusIndex, kOTPseudoDevice, 255, 255),
           (unsigned)OTCreatePortRef(0, 1, 0, 0));
}

static void addresses(void)
{
    InetAddress inet;
    memset(&inet, 0xee, sizeof(inet));
    OTInitInetAddress(&inet, 80, 0x0a000102);
    hex("inet", &inet, sizeof(inet));
    DNSAddress dns;
    memset(&dns, 0xee, sizeof(dns));
    printf("dns %u %d %s\n", OTInitDNSAddress(&dns, "example.com:80"), dns.fAddressType, dns.fName);
    const char *hosts[] = {"127.0.0.1", "10.1.2.3", "1.2.3", "256.1.1.1", "1.2.3.4.5", "", "a.b.c.d", "1.2.3.4 ", "1..2.3", "1.2.3.", "010.1.1.1",
                           "255.255.255.255"};
    for (int k = 0; k < sizeof(hosts) / sizeof(hosts[0]); ++k) {
        InetHost host = 0xeeeeeeee;
        long err = OTInetStringToHost(hosts[k], &host);
        printf("host '%s': %ld %08x\n", hosts[k], err, err ? 0 : (unsigned)host);
    }
    char text[32];
    OTInetHostToString(0x7f000001, text);
    printf("%s", text);
    OTInetHostToString(0xc0a80a14, text);
    printf(" %s\n", text);
}

static void appletalk(void)
{
    DDPAddress ddp, same;
    memset(&ddp, 0xee, sizeof(ddp));
    OTInitDDPAddress(&ddp, 0x1234, 5, 6, 7);
    hex("ddp", &ddp, sizeof(ddp));
    OTInitDDPAddress(&same, 0x1234, 5, 6, 8);
    printf("same but for the type %d,", OTCompareDDPAddresses(&ddp, &same));
    OTInitDDPAddress(&same, 0x1234, 5, 7, 7);
    printf(" the socket %d,", OTCompareDDPAddresses(&ddp, &same));
    OTInitDDPAddress(&same, 0x1234, 0, 6, 7);
    printf(" no node %d,", OTCompareDDPAddresses(&ddp, &same));
    OTInitDDPAddress(&same, 0, 5, 6, 7);
    printf(" no network %d %d,", OTCompareDDPAddresses(&ddp, &same), OTCompareDDPAddresses(&same, &ddp));
    OTInitDDPAddress(&same, 0x1234, 5, 6, 7);
    printf(" the same %d\n", OTCompareDDPAddresses(&ddp, &same));

    NBPAddress nbp;
    memset(&nbp, 0, sizeof(nbp));
    unsigned length = OTInitNBPAddress(&nbp, "Printer:LaserWriter@Lab");
    printf("nbp %u %04x '%s'\n", length, nbp.fAddressType, (char *)nbp.fNBPNameBuffer);
    DDPNBPAddress both;
    memset(&both, 0, sizeof(both));
    length = OTInitDDPNBPAddress(&both, "Me:It@*", 1, 2, 3, 4);
    printf("ddp and nbp %u '%s'\n", length, (char *)both.fNBPNameBuffer);
    hex("ddp and nbp", &both, 10);

    NBPEntity entity;
    char name[64], type[64], zone[64];
    OTInitNBPEntity(&entity);
    OTExtractNBPName(&entity, name);
    printf("empty entity '%s' length %u\n", name, OTGetNBPEntityLengthAsAddress(&entity));
    int n1 = OTSetNBPName(&entity, "My:Name"), n2 = OTSetNBPType(&entity, "Type@"), n3 = OTSetNBPZone(&entity, "Zone");
    printf("set %d %d %d,", n1, n2, n3);
    printf(" too long %d\n", OTSetNBPZone(&entity, "a zone name that is far longer than thirty-two"));
    hex("entity", &entity, 20);
    OTSetNBPZone(&entity, "*");
    OTExtractNBPZone(&entity, zone);
    printf("default zone '%s'\n", zone);
    OTSetNBPZone(&entity, "Zone");
    OTExtractNBPName(&entity, name);
    OTExtractNBPType(&entity, type);
    OTExtractNBPZone(&entity, zone);
    printf("entity '%s' '%s' '%s'\n", name, type, zone);
    UInt8 buffer[200];
    memset(buffer, 0, sizeof(buffer));
    printf("as address %u", OTGetNBPEntityLengthAsAddress(&entity));
    printf(" %u '%s'\n", OTSetAddressFromNBPEntity(buffer, &entity), (char *)buffer);
    memset(buffer, 0, sizeof(buffer));
    printf("from string %u", OTSetAddressFromNBPString(buffer, "Some:Thing@Where", -1));
    printf(" '%s'", (char *)buffer);
    memset(buffer, 0, sizeof(buffer));
    printf(" %u", OTSetAddressFromNBPString(buffer, "Some:Thing@Where", 6));
    printf(" '%s'\n", (char *)buffer);
    const char *texts[] = {"One:Two@Three", "One:Two", "One", "One@Three", ":Two", "A\\:B:C\\@D@E", "=:=@*", ""};
    for (int k = 0; k < 8; ++k) {
        memset(&entity, 0xee, sizeof(entity));
        int whole = OTSetNBPEntityFromAddress(&entity, (const UInt8 *)texts[k], strlen(texts[k]));
        OTExtractNBPName(&entity, name);
        OTExtractNBPType(&entity, type);
        OTExtractNBPZone(&entity, zone);
        printf("parse '%s': %d '%s' '%s' '%s'\n", texts[k], whole, name, type, zone);
    }
}

static void options(void)
{
    struct {
        TOptionHeader h1; UInt32 v1;
        TOptionHeader h2; UInt8 v2[4];
        TOptionHeader h3; UInt32 v3;
    } o = {{20, INET_TCP, TCP_NODELAY, 0}, 1, {17, INET_IP, kIP_TTL, 0}, {64, 0, 0, 0}, {20, XTI_GENERIC, OPT_KEEPALIVE, 0}, 3};
    UInt8 *buffer = (UInt8 *)&o;
    printf("options %d bytes\n", (int)sizeof(o));
    TOption *found = OTFindOption(buffer, sizeof(o), INET_IP, kIP_TTL);
    printf("ttl at %d\n", found ? (int)((UInt8 *)found - buffer) : -1);
    found = OTFindOption(buffer, sizeof(o), INET_IP, kIP_TOS);
    printf("tos at %d\n", found ? (int)((UInt8 *)found - buffer) : -1);
    TOption *option = NULL;
    for (int k = 0; k < 5; ++k) {
        long err = OTNextOption(buffer, sizeof(o), &option);
        printf("next: %ld at %d\n", err, option ? (int)((UInt8 *)option - buffer) : -1);
        if (err || !option) break;
    }
    o.h2.len = 4;
    option = NULL;
    for (int k = 0; k < 3; ++k) {
        long err = OTNextOption(buffer, sizeof(o), &option);
        printf("with a bad length: %ld at %d\n", err, option ? (int)((UInt8 *)option - buffer) : -1);
        if (err || !option) break;
    }
}

static void option_lengths(void)
{
    UInt32 lengths[] = {3, 15, 16, 24, 40, 41};
    for (int k = 0; k < 6; ++k) {
        UInt32 words[10] = {lengths[k], 1, 2};
        TOption *option = NULL;
        long first = OTNextOption((UInt8 *)words, sizeof(words), &option);
        int at = option ? (int)((UInt8 *)option - (UInt8 *)words) : -1;
        long second = option ? OTNextOption((UInt8 *)words, sizeof(words), &option) : -1;
        printf("length %x: %ld at %d, %ld at %d", (unsigned)lengths[k], first, at, second,
               option ? (int)((UInt8 *)option - (UInt8 *)words) : -1);
        printf(", find %d\n", OTFindOption((UInt8 *)words, sizeof(words), 1, 2) != NULL);
    }
    TOption *option = NULL;
    UInt32 words[4] = {16, 1, 2, 0};
    printf("no room: %ld %d", (long)OTNextOption((UInt8 *)words, 0, &option), option != NULL);
    option = NULL;
    printf(" %ld %d\n", (long)OTNextOption((UInt8 *)words, 8, &option), option != NULL);
}

static void times(void)
{
    OTTimeStamp start, end, difference;
    UInt32 seconds = OTGetClockTimeInSecs();
    OTGetTimeStamp(&start);
    OTDelay(1);
    OTGetTimeStamp(&end);
    OTTimeStamp *result = OTSubtractTimeStamps(&difference, &start, &end);
    UInt32 ms = OTTimeStampInMilliseconds(&difference), us = OTTimeStampInMicroseconds(&difference);
    printf("a second: result %d, %d ms, %d us, clock %d\n", result == &difference, ms >= 990 && ms < 3000, us / 1000 - ms <= 1,
           OTGetClockTimeInSecs() - seconds <= 2);
    ms = OTElapsedMilliseconds(&start);
    us = OTElapsedMicroseconds(&start);
    printf("elapsed: %d %d\n", ms >= 990 && ms < 3000, us >= 990000 && us < 3000000);
}

static void buffers(void)
{
    OTBuffer second = {0}, first = {0};
    first.fData = (UInt8 *)"Hello, ";
    first.fLen = 7;
    first.fNext = &second;
    second.fData = (UInt8 *)"world";
    second.fLen = 5;
    printf("buffer size %u\n", OTBufferDataSize(&first));
    OTBufferInfo info;
    OTInitBufferInfo(&info, &first);
    for (int k = 0; k < 4; ++k) {
        char out[8] = {0};
        OTByteCount length = 5;
        int more = OTReadBuffer(&info, out, &length);
        printf("read %d %u '%s'\n", more, length, out);
    }
}

static void exact_buffers(void)
{
    OTBuffer only = {0};
    only.fData = (UInt8 *)"exact";
    only.fLen = 5;
    OTBufferInfo info;
    OTInitBufferInfo(&info, &only);
    char out[8] = {0};
    OTByteCount length = 5;
    int more = OTReadBuffer(&info, out, &length);
    printf("read all %d %u '%s'", more, length, out);
    length = 5;
    more = OTReadBuffer(&info, out, &length);
    printf(" then %d %u\n", more, length);
}

static void upps(void)
{
    OTListSearchUPP (*make)(OTListSearchProcPtr) = (NewOTListSearchUPP);
    void (*dispose)(OTListSearchUPP) = (DisposeOTListSearchUPP);
    Boolean (*invoke)(const void *, OTLink *, OTListSearchUPP) = (InvokeOTListSearchUPP);
    struct item i = {7, {NULL}};
    int five = 5, eight = 8;
    OTListSearchUPP upp = make(bigger);
    printf("search upp %d %d\n", invoke(&five, &i.link, upp), invoke(&eight, &i.link, upp));
    dispose(upp);
}

int main(void)
{
    printf("init %ld\n", InitOpenTransport());
    strings();
    bits();
    lists();
    ports();
    addresses();
    appletalk();
    options();
    option_lengths();
    times();
    buffers();
    exact_buffers();
    upps();
    void *memory = OTAllocMem(100);
    printf("memory %d\n", memory != NULL);
    OTFreeMem(memory);
    OTFreeMem(NULL);
    OTIdle();
    printf("sync calls %d\n", OTCanMakeSyncCall());
    CloseOpenTransport();
    return 0;
}
