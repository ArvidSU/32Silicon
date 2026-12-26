#include "bridge.h"

#include <mach/mach_time.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

enum {
    OT_NO_ERROR = 0,
    OT_BAD_ADDRESS = -3150,
    OT_BUFFER_OVERFLOW = -3160,
    OT_NOT_FOUND = -3201,
    OPTION_HEADER = 16,
};

BRIDGE(b_OTMemcpy) { memcpy(AP(c, 0), AP(c, 1), A(c, 2)); }
BRIDGE(b_OTMemmove) { memmove(AP(c, 0), AP(c, 1), A(c, 2)); }
BRIDGE(b_OTMemset) { memset(AP(c, 0), (int)A(c, 1), A(c, 2)); }
BRIDGE(b_OTMemzero) { memset(AP(c, 0), 0, A(c, 1)); }
BRIDGE(b_OTMemcmp) { R32(c, memcmp(AP(c, 0), AP(c, 1), A(c, 2)) == 0); }
BRIDGE(b_OTStrLength) { R32(c, (uint32_t)strlen(AS(c, 0))); }
BRIDGE(b_OTStrCopy) { strcpy(AP(c, 0), AS(c, 1)); }
BRIDGE(b_OTStrCat) { strcat(AP(c, 0), AS(c, 1)); }
BRIDGE(b_OTStrEqual) { R32(c, strcmp(AS(c, 0), AS(c, 1)) == 0); }
BRIDGE(b_OTDelay) { sleep(A(c, 0)); }
BRIDGE(b_OTIdle) { usleep(1000); }

static uint64_t now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

BRIDGE(b_OTGetTimeStamp) { gw64(A(c, 0), now()); }
BRIDGE(b_OTSubtractTimeStamps)
{
    gw64(A(c, 0), gr64(A(c, 2)) - gr64(A(c, 1)));
    R32(c, A(c, 0));
}
BRIDGE(b_OTTimeStampInMilliseconds) { R32(c, (uint32_t)(gr64(A(c, 0)) / 1000000)); }
BRIDGE(b_OTTimeStampInMicroseconds) { R32(c, (uint32_t)(gr64(A(c, 0)) / 1000)); }
BRIDGE(b_OTElapsedMilliseconds) { R32(c, (uint32_t)((now() - gr64(A(c, 0))) / 1000000)); }
BRIDGE(b_OTElapsedMicroseconds) { R32(c, (uint32_t)((now() - gr64(A(c, 0))) / 1000)); }
BRIDGE(b_OTGetClockTimeInSecs) { R32(c, (uint32_t)(now() / 1000000000)); }

BRIDGE(b_OTAtomicAdd16) { R32(c, (uint32_t)(int32_t)(int16_t)__atomic_add_fetch((uint16_t *)AP(c, 1), (uint16_t)A(c, 0), __ATOMIC_SEQ_CST)); }
BRIDGE(b_OTAtomicAdd8) { R32(c, (uint32_t)(int32_t)(int8_t)__atomic_add_fetch((uint8_t *)AP(c, 1), (uint8_t)A(c, 0), __ATOMIC_SEQ_CST)); }
BRIDGE(b_OTCompareAndSwap16)
{
    uint16_t old = (uint16_t)A(c, 0);
    R32(c, __atomic_compare_exchange_n((uint16_t *)AP(c, 2), &old, (uint16_t)A(c, 1), 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
}
BRIDGE(b_OTCompareAndSwap8)
{
    uint8_t old = (uint8_t)A(c, 0);
    R32(c, __atomic_compare_exchange_n((uint8_t *)AP(c, 2), &old, (uint8_t)A(c, 1), 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
}
BRIDGE(b_OTAtomicSetBit)
{
    uint8_t mask = (uint8_t)(1 << (A(c, 1) & 7));
    R32(c, (__atomic_fetch_or((uint8_t *)AP(c, 0) + A(c, 1) / 8, mask, __ATOMIC_SEQ_CST) & mask) != 0);
}
BRIDGE(b_OTAtomicClearBit)
{
    uint8_t mask = (uint8_t)(1 << (A(c, 1) & 7));
    R32(c, (__atomic_fetch_and((uint8_t *)AP(c, 0) + A(c, 1) / 8, (uint8_t)~mask, __ATOMIC_SEQ_CST) & mask) != 0);
}
BRIDGE(b_OTAtomicTestBit) { R32(c, gr8(A(c, 0) + A(c, 1) / 8) >> (A(c, 1) & 7) & 1); }
BRIDGE(b_OTSetFirstClearBit)
{
    uint8_t *map = AP(c, 0);
    for (uint32_t bit = A(c, 1), end = A(c, 1) + A(c, 2); bit < end; ++bit) {
        uint8_t mask = (uint8_t)(1 << (bit & 7));
        if (__atomic_fetch_or(map + bit / 8, mask, __ATOMIC_SEQ_CST) & mask) continue;
        R32(c, bit);
        return;
    }
    R32(c, (uint32_t)OT_NOT_FOUND);
}

/* The mutex keeps two threads from popping at once, where one could store a link the other has already taken. */
static pthread_mutex_t pop_lock = PTHREAD_MUTEX_INITIALIZER;

static void push(uint32_t head, uint32_t object, uint32_t offset)
{
    uint32_t *h = gp(head), old = __atomic_load_n(h, __ATOMIC_RELAXED);
    do gw32(object + offset, old);
    while (!__atomic_compare_exchange_n(h, &old, object, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
}

static uint32_t pop(uint32_t head, uint32_t offset)
{
    uint32_t *h = gp(head);
    pthread_mutex_lock(&pop_lock);
    uint32_t old = __atomic_load_n(h, __ATOMIC_ACQUIRE);
    while (old && !__atomic_compare_exchange_n(h, &old, gr32(old + offset), 0, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE)) {}
    pthread_mutex_unlock(&pop_lock);
    return old;
}

BRIDGE(b_OTLIFOEnqueue) { push(A(c, 0), A(c, 1), 0); }
BRIDGE(b_OTLIFODequeue) { R32(c, pop(A(c, 0), 0)); }
BRIDGE(b_OTLIFOStealList) { R32(c, __atomic_exchange_n((uint32_t *)AP(c, 0), 0, __ATOMIC_SEQ_CST)); }
BRIDGE(b_OTEnqueue) { push(A(c, 0), A(c, 1), A(c, 2)); }
BRIDGE(b_OTDequeue) { R32(c, pop(A(c, 0), A(c, 1))); }

BRIDGE(b_OTReverseList)
{
    uint32_t done = 0;
    for (uint32_t link = A(c, 0); link;) {
        uint32_t next = gr32(link);
        gw32(link, done);
        done = link;
        link = next;
    }
    R32(c, done);
}

/* the address of the pointer to the last link that satisfies the caller, or 0 */
static uint32_t find_cell(uint32_t list, uint32_t link)
{
    for (uint32_t cell = list; gr32(cell); cell = gr32(cell))
        if (gr32(cell) == link) return cell;
    return 0;
}

static uint32_t search_cell(uint32_t list, uint32_t proc, uint32_t ref)
{
    for (uint32_t cell = list; gr32(cell); cell = gr32(cell))
        if ((uint8_t)cpu_call(proc, (uint32_t[]){ref, gr32(cell)}, 2)) return cell;
    return 0;
}

static uint32_t last_cell(uint32_t list)
{
    uint32_t cell = list;
    if (!gr32(cell)) return 0;
    while (gr32(gr32(cell))) cell = gr32(cell);
    return cell;
}

static uint32_t unlink_cell(uint32_t cell)
{
    if (!cell || !gr32(cell)) return 0;
    uint32_t link = gr32(cell);
    gw32(cell, gr32(link));
    return link;
}

BRIDGE(b_OTAddFirst)
{
    gw32(A(c, 1), gr32(A(c, 0)));
    gw32(A(c, 0), A(c, 1));
}
BRIDGE(b_OTAddLast)
{
    uint32_t cell = A(c, 0);
    while (gr32(cell)) cell = gr32(cell);
    gw32(A(c, 1), 0);
    gw32(cell, A(c, 1));
}
BRIDGE(b_OTRemoveFirst) { R32(c, unlink_cell(A(c, 0))); }
BRIDGE(b_OTRemoveLast) { R32(c, unlink_cell(last_cell(A(c, 0)))); }
BRIDGE(b_OTGetFirst) { R32(c, gr32(A(c, 0))); }
BRIDGE(b_OTGetLast)
{
    uint32_t cell = last_cell(A(c, 0));
    R32(c, cell ? gr32(cell) : 0);
}
BRIDGE(b_OTIsInList) { R32(c, find_cell(A(c, 0), A(c, 1)) != 0); }
BRIDGE(b_OTRemoveLink) { R32(c, unlink_cell(find_cell(A(c, 0), A(c, 1))) != 0); }
BRIDGE(b_OTFindLink)
{
    uint32_t cell = search_cell(A(c, 0), A(c, 1), A(c, 2));
    R32(c, cell ? gr32(cell) : 0);
}
BRIDGE(b_OTFindAndRemoveLink) { R32(c, unlink_cell(search_cell(A(c, 0), A(c, 1), A(c, 2)))); }
BRIDGE(b_OTGetIndexedLink)
{
    uint32_t link = gr32(A(c, 0));
    for (uint32_t k = A(c, 1); link && k; --k) link = gr32(link);
    R32(c, link);
}

/* a port reference: bus type, device type, slot and other, of 6, 10, 8 and 8 bits */
BRIDGE(b_OTCreatePortRef) { R32(c, (A(c, 0) & 0x3f) << 26 | (A(c, 1) & 0x3ff) << 16 | (A(c, 2) & 0xff) << 8 | (A(c, 3) & 0xff)); }
BRIDGE(b_OTGetDeviceTypeFromPortRef) { R32(c, A(c, 0) >> 16 & 0x3ff); }
BRIDGE(b_OTGetBusTypeFromPortRef) { R32(c, A(c, 0) >> 26 & 0x3f); }
BRIDGE(b_OTGetSlotFromPortRef)
{
    if (A(c, 1)) gw16(A(c, 1), A(c, 0) & 0xff);
    R32(c, A(c, 0) >> 8 & 0xff);
}
BRIDGE(b_OTSetDeviceTypeInPortRef) { R32(c, (A(c, 0) & ~0x03ff0000u) | (A(c, 1) & 0x3ff) << 16); }
BRIDGE(b_OTSetBusTypeInPortRef) { R32(c, (A(c, 0) & ~0xfc000000u) | (A(c, 1) & 0x3f) << 26); }

BRIDGE(b_OTInitInetAddress)
{
    uint32_t a = A(c, 0);
    gw16(a, 2);
    gw16(a + 2, (uint16_t)A(c, 1));
    gw32(a + 4, A(c, 2));
    memset(gp(a + 8), 0, 8);
}
BRIDGE(b_OTInitDNSAddress)
{
    gw16(A(c, 0), 42);
    strcpy(gp(A(c, 0) + 2), AS(c, 1));
    R32(c, 2 + (uint32_t)strlen(AS(c, 1)) + 1);
}

int s32_ot_dotted_host(const char *text, uint32_t *host)
{
    uint32_t value = 0;
    for (int part = 0; part < 4; ++part) {
        unsigned n = 0, digits = 0;
        for (; *text >= '0' && *text <= '9'; ++text, ++digits)
            if ((n = n * 10 + (unsigned)(*text - '0')) > 255) return 0;
        if (!digits || *text != (part < 3 ? '.' : 0)) return 0;
        value = value << 8 | n;
        ++text;
    }
    *host = value;
    return 1;
}

BRIDGE(b_OTInetStringToHost)
{
    uint32_t host;
    int ok = s32_ot_dotted_host(AS(c, 0), &host);
    if (ok) gw32(A(c, 1), host);
    R32(c, (uint32_t)(ok ? OT_NO_ERROR : OT_BAD_ADDRESS));
}
BRIDGE(b_OTInetHostToString)
{
    uint32_t h = A(c, 0);
    snprintf(AP(c, 1), 16, "%u.%u.%u.%u", h >> 24, h >> 16 & 255, h >> 8 & 255, h & 255);
}

BRIDGE(b_OTInitDDPAddress)
{
    uint32_t a = A(c, 0);
    gw16(a, 0x0100);
    gw16(a + 2, (uint16_t)A(c, 1));
    gw8(a + 4, (uint8_t)A(c, 2));
    gw8(a + 5, (uint8_t)A(c, 3));
    gw8(a + 6, (uint8_t)A(c, 4));
}
BRIDGE(b_OTInitNBPAddress)
{
    size_t n = strlen(AS(c, 1));
    gw16(A(c, 0), 0x0102);
    memcpy(gp(A(c, 0) + 2), AS(c, 1), n);
    R32(c, 2 + (uint32_t)n);
}
BRIDGE(b_OTInitDDPNBPAddress)
{
    uint32_t a = A(c, 0);
    size_t n = strlen(AS(c, 1));
    gw16(a, 0x0100);
    gw16(a + 2, (uint16_t)A(c, 2));
    gw8(a + 4, (uint8_t)A(c, 3));
    gw8(a + 5, (uint8_t)A(c, 4));
    gw8(a + 6, (uint8_t)A(c, 5));
    memcpy(gp(a + 8), AS(c, 1), n);
    R32(c, 8 + (uint32_t)n);
}
BRIDGE(b_OTCompareDDPAddresses)
{
    uint32_t a = A(c, 0), b = A(c, 1);
    int nets = gr16(a + 2) == gr16(b + 2) || !gr16(a + 2) || !gr16(b + 2);
    R32(c, gr16(a) == gr16(b) && nets && gr8(a + 4) == gr8(b + 4) && gr8(a + 5) == gr8(b + 5) && gr8(a + 6) == gr8(b + 6));
}

/* an NBP entity holds the name, the type and the zone as three Pascal strings, one after the other */
enum { ENTITY = 99, ENTITY_PART = 32 };
struct entity { char part[3][ENTITY_PART + 1]; };

static void entity_read(uint32_t address, struct entity *e)
{
    const uint8_t *p = gp(address), *end = p + ENTITY;
    memset(e, 0, sizeof(*e));
    for (int k = 0; k < 3 && p < end; ++k) {
        size_t n = *p++;
        if (n > ENTITY_PART || p + n > end) return;
        memcpy(e->part[k], p, n);
        p += n;
    }
}

static void entity_write(uint32_t address, const struct entity *e)
{
    uint8_t *p = gp(address);
    for (int k = 0; k < 3; ++k) {
        size_t n = strlen(e->part[k]);
        *p++ = (uint8_t)n;
        memcpy(p, e->part[k], n);
        p += n;
    }
}

static int entity_set(uint32_t address, int part, const char *text)
{
    struct entity e;
    if (strlen(text) > ENTITY_PART) return 0;
    entity_read(address, &e);
    strcpy(e.part[part], part == 2 && !strcmp(text, "*") ? "" : text);
    entity_write(address, &e);
    return 1;
}

static uint32_t entity_text(uint32_t address, char out[2 * ENTITY])
{
    struct entity e;
    char *p = out;
    entity_read(address, &e);
    for (int k = 0; k < 3; ++k) {
        if (k == 2 && !e.part[k][0]) break;
        if (k) *p++ = k == 1 ? ':' : '@';
        for (const char *s = e.part[k]; *s; ++s) {
            if (*s == ':' || *s == '@') *p++ = '\\';
            *p++ = *s;
        }
    }
    return (uint32_t)(p - out);
}

BRIDGE(b_OTInitNBPEntity) { memset(AP(c, 0), 0, 3); }
BRIDGE(b_OTGetNBPEntityLengthAsAddress)
{
    char text[2 * ENTITY + 2];
    R32(c, entity_text(A(c, 0), text));
}
BRIDGE(b_OTSetAddressFromNBPEntity)
{
    char text[2 * ENTITY + 2];
    uint32_t n = entity_text(A(c, 1), text);
    memcpy(AP(c, 0), text, n);
    R32(c, n);
}
BRIDGE(b_OTSetAddressFromNBPString)
{
    uint32_t n = A(c, 2) == 0xffffffffu ? (uint32_t)strlen(AS(c, 1)) : A(c, 2);
    memcpy(AP(c, 0), AS(c, 1), n);
    R32(c, n);
}
BRIDGE(b_OTSetNBPEntityFromAddress)
{
    struct entity e = {0};
    const char *s = AS(c, 1), *end = s + A(c, 2);
    size_t part = 0, n = 0;
    for (; s < end; ++s) {
        if ((*s == ':' && part == 0) || (*s == '@' && part == 1)) {
            part++;
            n = 0;
            continue;
        }
        if (*s == '\\' && s + 1 < end) ++s;
        if (n == ENTITY_PART) {
            R32(c, 0);
            return;
        }
        e.part[part][n++] = *s;
    }
    if (!strcmp(e.part[2], "*")) e.part[2][0] = 0;
    entity_write(A(c, 0), &e);
    R32(c, 1);
}
BRIDGE(b_OTSetNBPName) { R32(c, (uint32_t)entity_set(A(c, 0), 0, AS(c, 1))); }
BRIDGE(b_OTSetNBPType) { R32(c, (uint32_t)entity_set(A(c, 0), 1, AS(c, 1))); }
BRIDGE(b_OTSetNBPZone) { R32(c, (uint32_t)entity_set(A(c, 0), 2, AS(c, 1))); }

static void entity_extract(struct gcall *c, int part)
{
    struct entity e;
    entity_read(A(c, 0), &e);
    strcpy(AP(c, 1), e.part[part]);
}
BRIDGE(b_OTExtractNBPName) { entity_extract(c, 0); }
BRIDGE(b_OTExtractNBPType) { entity_extract(c, 1); }
BRIDGE(b_OTExtractNBPZone) { entity_extract(c, 2); }

static uint32_t aligned(uint32_t length) { return (length + 3) & ~3u; }

BRIDGE(b_OTNextOption)
{
    uint32_t buffer = A(c, 0), end = buffer + A(c, 1), option = gr32(A(c, 2));
    uint32_t next = option ? option + aligned(gr32(option)) : buffer;
    if (option && next >= end) {
        gw32(A(c, 2), 0);
        R32(c, OT_NO_ERROR);
        return;
    }
    if (next + OPTION_HEADER > end || next + gr32(next) > end || (option && next == option)) {
        R32(c, (uint32_t)OT_BUFFER_OVERFLOW);
        return;
    }
    gw32(A(c, 2), next);
    R32(c, OT_NO_ERROR);
}
BRIDGE(b_OTFindOption)
{
    uint32_t option = A(c, 0), end = option + A(c, 1);
    while (option + OPTION_HEADER <= end && option + gr32(option) <= end) {
        if (gr32(option + 4) == A(c, 2) && gr32(option + 8) == A(c, 3)) {
            R32(c, option);
            return;
        }
        if (!gr32(option)) break;
        option += aligned(gr32(option));
    }
    R32(c, 0);
}

/* OTBuffer: fNext at 8, fData at 12 and fLen at 16; OTBufferInfo: the buffer and the offset into it */
BRIDGE(b_OTBufferDataSize)
{
    uint32_t total = 0;
    for (uint32_t b = A(c, 0); b; b = gr32(b + 8)) total += gr32(b + 16);
    R32(c, total);
}
BRIDGE(b_OTReadBuffer)
{
    uint32_t info = A(c, 0), out = A(c, 1), left = gr32(A(c, 2)), buffer = gr32(info), offset = gr32(info + 4), done = 0;
    while (buffer) {
        uint32_t n = gr32(buffer + 16) - offset;
        if (n > left) n = left;
        memcpy(gp(out + done), gp(gr32(buffer + 12) + offset), n);
        done += n;
        left -= n;
        offset += n;
        if (offset < gr32(buffer + 16)) break;
        buffer = gr32(buffer + 8);
        offset = 0;
    }
    gw32(info, buffer);
    gw32(info + 4, offset);
    gw32(A(c, 2), done);
    R32(c, !buffer);
}
BRIDGE(b_OTReleaseBuffer)
{
    for (uint32_t b = A(c, 0), next; b; b = next) {
        next = gr32(b + 8);
        gfree(b);
    }
}

BRIDGE(b_BlockMoveUncached)
{
    if ((int32_t)A(c, 2) > 0) memmove(AP(c, 1), AP(c, 0), A(c, 2));
}
BRIDGE(b_BlockZeroUncached)
{
    if ((int32_t)A(c, 1) > 0) memset(AP(c, 0), 0, A(c, 1));
}
BRIDGE(b_Endian64_Swap) { R64(c, __builtin_bswap64((uint64_t)AQ(c, 0))); }
BRIDGE(b_S64Absolute)
{
    int64_t v = AQ(c, 0);
    R64(c, v < 0 ? 0 - (uint64_t)v : (uint64_t)v);
}

static const struct bridge_def defs[] = {
    BFN("_OTMemcpy", b_OTMemcpy),
    BFN("_OTMemmove", b_OTMemmove),
    BFN("_OTMemset", b_OTMemset),
    BFN("_OTMemzero", b_OTMemzero),
    BFN("_OTMemcmp", b_OTMemcmp),
    BFN("_OTStrLength", b_OTStrLength),
    BFN("_OTStrCopy", b_OTStrCopy),
    BFN("_OTStrCat", b_OTStrCat),
    BFN("_OTStrEqual", b_OTStrEqual),
    BFN("_OTDelay", b_OTDelay),
    BFN("_OTIdle", b_OTIdle),
    BFN("_OTGetTimeStamp", b_OTGetTimeStamp),
    BFN("_OTSubtractTimeStamps", b_OTSubtractTimeStamps),
    BFN("_OTTimeStampInMilliseconds", b_OTTimeStampInMilliseconds),
    BFN("_OTTimeStampInMicroseconds", b_OTTimeStampInMicroseconds),
    BFN("_OTElapsedMilliseconds", b_OTElapsedMilliseconds),
    BFN("_OTElapsedMicroseconds", b_OTElapsedMicroseconds),
    BFN("_OTGetClockTimeInSecs", b_OTGetClockTimeInSecs),
    BFN("_OTAtomicAdd16", b_OTAtomicAdd16),
    BFN("_OTAtomicAdd8", b_OTAtomicAdd8),
    BFN("_OTCompareAndSwap16", b_OTCompareAndSwap16),
    BFN("_OTCompareAndSwap8", b_OTCompareAndSwap8),
    BFN("_OTAtomicSetBit", b_OTAtomicSetBit),
    BFN("_OTAtomicClearBit", b_OTAtomicClearBit),
    BFN("_OTAtomicTestBit", b_OTAtomicTestBit),
    BFN("_OTSetBit", b_OTAtomicSetBit),
    BFN("_OTClearBit", b_OTAtomicClearBit),
    BFN("_OTTestBit", b_OTAtomicTestBit),
    BFN("_OTSetFirstClearBit", b_OTSetFirstClearBit),
    BFN("_OTLIFOEnqueue", b_OTLIFOEnqueue),
    BFN("_OTLIFODequeue", b_OTLIFODequeue),
    BFN("_OTLIFOStealList", b_OTLIFOStealList),
    BFN("_OTEnqueue", b_OTEnqueue),
    BFN("_OTDequeue", b_OTDequeue),
    BFN("_OTReverseList", b_OTReverseList),
    BFN("_OTAddFirst", b_OTAddFirst),
    BFN("_OTAddLast", b_OTAddLast),
    BFN("_OTRemoveFirst", b_OTRemoveFirst),
    BFN("_OTRemoveLast", b_OTRemoveLast),
    BFN("_OTGetFirst", b_OTGetFirst),
    BFN("_OTGetLast", b_OTGetLast),
    BFN("_OTIsInList", b_OTIsInList),
    BFN("_OTRemoveLink", b_OTRemoveLink),
    BFN("_OTFindLink", b_OTFindLink),
    BFN("_OTFindAndRemoveLink", b_OTFindAndRemoveLink),
    BFN("_OTGetIndexedLink", b_OTGetIndexedLink),
    BFN("_OTCreatePortRef", b_OTCreatePortRef),
    BFN("_OTGetDeviceTypeFromPortRef", b_OTGetDeviceTypeFromPortRef),
    BFN("_OTGetBusTypeFromPortRef", b_OTGetBusTypeFromPortRef),
    BFN("_OTGetSlotFromPortRef", b_OTGetSlotFromPortRef),
    BFN("_OTSetDeviceTypeInPortRef", b_OTSetDeviceTypeInPortRef),
    BFN("_OTSetBusTypeInPortRef", b_OTSetBusTypeInPortRef),
    BFN("_OTInitInetAddress", b_OTInitInetAddress),
    BFN("_OTInitDNSAddress", b_OTInitDNSAddress),
    BFN("_OTInetStringToHost", b_OTInetStringToHost),
    BFN("_OTInetHostToString", b_OTInetHostToString),
    BFN("_OTInitDDPAddress", b_OTInitDDPAddress),
    BFN("_OTInitNBPAddress", b_OTInitNBPAddress),
    BFN("_OTInitDDPNBPAddress", b_OTInitDDPNBPAddress),
    BFN("_OTCompareDDPAddresses", b_OTCompareDDPAddresses),
    BFN("_OTInitNBPEntity", b_OTInitNBPEntity),
    BFN("_OTGetNBPEntityLengthAsAddress", b_OTGetNBPEntityLengthAsAddress),
    BFN("_OTSetAddressFromNBPEntity", b_OTSetAddressFromNBPEntity),
    BFN("_OTSetAddressFromNBPString", b_OTSetAddressFromNBPString),
    BFN("_OTSetNBPEntityFromAddress", b_OTSetNBPEntityFromAddress),
    BFN("_OTSetNBPName", b_OTSetNBPName),
    BFN("_OTSetNBPType", b_OTSetNBPType),
    BFN("_OTSetNBPZone", b_OTSetNBPZone),
    BFN("_OTExtractNBPName", b_OTExtractNBPName),
    BFN("_OTExtractNBPType", b_OTExtractNBPType),
    BFN("_OTExtractNBPZone", b_OTExtractNBPZone),
    BFN("_OTNextOption", b_OTNextOption),
    BFN("_OTFindOption", b_OTFindOption),
    BFN("_OTBufferDataSize", b_OTBufferDataSize),
    BFN("_OTReadBuffer", b_OTReadBuffer),
    BFN("_OTReleaseBuffer", b_OTReleaseBuffer),
    BFN("_NewOTProcessUPP", bridge_upp_new),
    BFN("_NewOTListSearchUPP", bridge_upp_new),
    BFN("_DisposeOTNotifyUPP", bridge_upp_dispose),
    BFN("_DisposeOTProcessUPP", bridge_upp_dispose),
    BFN("_DisposeOTListSearchUPP", bridge_upp_dispose),
    BFN("_InvokeOTNotifyUPP", bridge_upp_invoke4),
    BFN("_InvokeOTProcessUPP", bridge_upp_invoke1),
    BFN("_InvokeOTListSearchUPP", bridge_upp_invoke2),
    BFN("_BlockMoveUncached", b_BlockMoveUncached),
    BFN("_BlockMoveDataUncached", b_BlockMoveUncached),
    BFN("_BlockZeroUncached", b_BlockZeroUncached),
    BFN("_Endian64_Swap", b_Endian64_Swap),
    BFN("_S64Absolute", b_S64Absolute),
};

void bridge_ot_utilities_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
