// The string functions the translator writes out at the call, against the same functions called through pointers:
// every short length and alignment, overlapping moves, strings over several pages and that end where the memory does,
// faults with the program's own handler, ranges that are only partly there, and handlers that make the page usable and
// let the call go on.
#include <ctype.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

static int (*volatile p_upper)(int) = toupper;
static int (*volatile p_lower)(int) = tolower;
static size_t (*volatile p_strlen)(const char *) = strlen;
static int (*volatile p_strcmp)(const char *, const char *) = strcmp;
static int (*volatile p_memcmp)(const void *, const void *, size_t) = memcmp;
static void *(*volatile p_memcpy)(void *, const void *, size_t) = memcpy;
static void *(*volatile p_memmove)(void *, const void *, size_t) = memmove;
static void *(*volatile p_memset)(void *, int, size_t) = memset;

enum { BLOCK = 0x4000 };
static uint8_t a[512], b[512], c[512];

static void fill(uint8_t *p, size_t n, unsigned seed)
{
    for (size_t k = 0; k < n; ++k) p[k] = (uint8_t)((seed = seed * 1103515245u + 12345u) >> 16) | 1;
}

static void moves(void)
{
    int bad = 0, returned = 0;
    for (unsigned n = 0; n <= 140; ++n)
        for (unsigned to = 100; to < 117; ++to)
            for (unsigned from = 60; from <= 160; from += 5) {
                fill(a, 400, n * 31 + to);
                for (unsigned k = 0; k < 400; ++k) b[k] = a[k];
                returned += memmove(a + to, a + from, n) == a + to;
                p_memmove(b + to, b + from, n);
                bad += p_memcmp(a, b, 400) != 0;
                returned += memcpy(a + 256, a + from - 60, n) == a + 256;
                p_memcpy(b + 256, b + from - 60, n);
                bad += p_memcmp(a, b, 400) != 0;
                returned += memset(a + to, (int)(n * 77 + from), n) == a + to;
                p_memset(b + to, (int)(n * 77 + from), n);
                bad += p_memcmp(a, b, 400) != 0;
            }
    printf("moves: bad %d, returned %d\n", bad, returned == 141 * 17 * 21 * 3);
}

static void compares(void)
{
    static const uint8_t others[] = {0, 1, 0x7f, 0x80, 0xff};
    int bad = 0, different = 0;
    fill(a, 300, 5);
    for (unsigned n = 0; n <= 70; ++n)
        for (unsigned off = 0; off < 17; ++off) {
            for (unsigned k = 0; k < 300; ++k) b[k] = c[k] = 0x55;
            p_memcpy(b + 32 + off, a, n);
            p_memcpy(c + 48, a, n);
            for (unsigned at = 0; at <= n; ++at)
                for (unsigned k = 0; k < 5; ++k) {
                    uint8_t *q = b + 32 + off + at, old = *q;
                    *q = others[k];
                    int r = memcmp(b + 32 + off, c + 48, n);
                    bad += r != p_memcmp(b + 32 + off, c + 48, n);
                    different += r != 0;
                    uint8_t end = b[32 + off + n], end2 = c[48 + n];
                    b[32 + off + n] = c[48 + n] = 0;
                    bad += strcmp((char *)b + 32 + off, (char *)c + 48) != p_strcmp((char *)b + 32 + off, (char *)c + 48);
                    bad += strcmp((char *)c + 48, (char *)b + 32 + off) != p_strcmp((char *)c + 48, (char *)b + 32 + off);
                    b[32 + off + n] = end;
                    c[48 + n] = end2;
                    *q = old;
                }
        }
    printf("compares: bad %d, different %d\n", bad, different > 100000);
}

static void lengths(void)
{
    int bad = 0;
    for (unsigned n = 0; n < 300; ++n)
        for (unsigned off = 0; off < 33; ++off) {
            for (unsigned k = 0; k < 400; ++k) a[k] = 0x80 | (uint8_t)k;
            a[off + n] = 0;
            if (off) a[off - 1] = 0;
            bad += strlen((char *)a + off) != n;
        }
    printf("lengths: bad %d\n", bad);
}

/* over page ends, at every distance from them */
static void long_strings(void)
{
    static char x[0x5000], y[0x5000];
    static const unsigned sizes[] = {0, 5, 15, 16, 40, 100, 500, 4090, 5000, 9000};
    int bad = 0;
    p_memset(x, 'z', sizeof(x));
    p_memset(y, 'z', sizeof(y));
    char *p = (char *)(((uintptr_t)x + 0xfff) & ~(uintptr_t)0xfff) + 0x1000, *q = (char *)(((uintptr_t)y + 0xfff) & ~(uintptr_t)0xfff) + 0x1000;
    for (unsigned k = 0; k < 10; ++k)
        for (int to = -36; to < 3; ++to)
            for (int away = 0; away < 48; away += away < 18 ? 1 : 7) {
                unsigned n = sizes[k];
                char *s = p + to, *t = q + to - away;
                s[n] = t[n] = 0;
                bad += strlen(s) != n || strlen(t) != n;
                bad += strcmp(s, t) != 0;
                if (n) {
                    t[n - 1] = 'a';
                    bad += strcmp(s, t) != p_strcmp(s, t) || strcmp(t, s) != p_strcmp(t, s) || strcmp(s, t) <= 0;
                    t[n - 1] = 0;
                    bad += strcmp(s, t) != p_strcmp(s, t) || strcmp(t, s) != p_strcmp(t, s) || strcmp(s, t) <= 0;
                    t[n - 1] = 'z';
                }
                s[n] = t[n] = 'z';
            }
    printf("long strings: bad %d\n", bad);
}

static void cases(void)
{
    int bad = 0;
    for (int k = -300; k < 700; ++k) bad += toupper(k) != p_upper(k) || tolower(k) != p_lower(k);
    for (unsigned k = 0; k < 32; ++k)
        for (int d = -1; d < 2; ++d) {
            int v = (int)((1u << k) + (unsigned)d);
            bad += toupper(v) != p_upper(v) || tolower(v) != p_lower(v);
        }
    printf("cases: bad %d\n", bad);
}

/* everything next to memory that is not there */
static void edges(uint8_t *room)
{
    uint8_t *end = room + BLOCK;
    int bad = 0;
    for (unsigned n = 0; n < 70; ++n) {
        fill(end - 80, 80, n);
        for (unsigned k = 0; k < 80; ++k) a[100 + k] = end[(int)k - 80];
        bad += memcmp(end - n, a + 180 - n, n) != 0;
        bad += memcmp(a + 180 - n, end - n, n) != 0;
        bad += memcpy(b, end - n, n) != b || p_memcmp(b, a + 180 - n, n);
        memset(end - n, 'x', n);
        for (unsigned k = 0; k < n; ++k) bad += end[(int)k - (int)n] != 'x';
        memcpy(end - n, a, n);
        bad += p_memcmp(end - n, a, n) != 0;
        if (!n) continue;
        memset(end - 80, 'x', 80);
        p_memset(a, 'x', 80);
        end[-1] = 0;
        a[n - 1] = 0;
        bad += strlen((char *)end - n) != n - 1;
        bad += strcmp((char *)end - n, (char *)a) != 0;
        bad += strcmp((char *)a, (char *)end - n) != 0;
    }
    printf("edges: bad %d\n", bad);
}

struct seen {
    int sig;
    uintptr_t at;
    uint32_t eip, esp, eax, ecx, edx, ebx, esi, edi, ebp;
};

static struct seen last;
static sigjmp_buf back;
static uint8_t *repair;
static int repairs;

static void on_fault(int sig, siginfo_t *info, void *context)
{
    ucontext_t *u = context;
    last.sig = sig;
    last.at = (uintptr_t)info->si_addr;
    last.eip = u->uc_mcontext->__ss.__eip;
    last.esp = u->uc_mcontext->__ss.__esp;
    last.ebx = u->uc_mcontext->__ss.__ebx;
    last.ebp = u->uc_mcontext->__ss.__ebp;
    if (repair) {
        ++repairs;
        mprotect(repair, BLOCK, PROT_READ | PROT_WRITE);
        return;
    }
    siglongjmp(back, 1);
}

#define FAULT(where, call) \
    do { \
        memset(&(where), 0, sizeof(where)); \
        p_memset(&last, 0, sizeof(last)); \
        if (!sigsetjmp(back, 1)) call; \
        where = last; \
    } while (0)

static int differs(const char *name, const struct seen *x, const struct seen *y, const uint8_t *room)
{
    if (x->sig == y->sig && x->at == y->at && x->eip == y->eip && x->sig) return 0;
    printf("%s: signal %d %d, address %ld %ld, eip %x %x\n", name, x->sig, y->sig, (long)(x->at - (uintptr_t)room),
           (long)(y->at - (uintptr_t)room), x->eip, y->eip);
    return 1;
}

static volatile unsigned sink;

static void faults(uint8_t *room)
{
    uint8_t *end = room + BLOCK, *volatile null = NULL;
    static const unsigned sizes[] = {1, 3, 7, 8, 12, 16, 24, 48, 100, 200};
    struct seen x, y;
    int bad = 0;
    p_memset(end - 256, 'y', 256);
#define BOTH(name, direct, pointer) do { FAULT(x, direct); FAULT(y, pointer); bad += differs(name, &x, &y, room); } while (0)
    for (unsigned k = 0; k < 10; ++k) {
        unsigned n = sizes[k];
        BOTH("memcpy to nothing", memcpy(end, a, n), p_memcpy(end, a, n));
        BOTH("memcpy from nothing", memcpy(a, end, n), p_memcpy(a, end, n));
        BOTH("memcpy into the edge", memcpy(end - n + 1, a, n), p_memcpy(end - n + 1, a, n));
        BOTH("memset into nothing", memset(end, 1, n), p_memset(end, 1, n));
        BOTH("memcmp with nothing", sink = (unsigned)memcmp(end, a, n), sink = (unsigned)p_memcmp(end, a, n));
        BOTH("memcmp with null", sink = (unsigned)memcmp(null, a, n), sink = (unsigned)p_memcmp(null, a, n));
        BOTH("memcpy to null", memcpy(null, a, n), p_memcpy(null, a, n));
        BOTH("memcpy from null", memcpy(a, null, n), p_memcpy(a, null, n));
        BOTH("memset of null", memset(null, 1, n), p_memset(null, 1, n));
    }
    p_memset(end - 256, 'y', 256);
    for (unsigned k = 1; k < 200; k += 9)
        BOTH("strlen over the edge", sink = strlen((char *)end - k), sink = p_strlen((char *)end - k));
    BOTH("strcmp with nothing", sink = (unsigned)strcmp((char *)end, (char *)a), sink = (unsigned)p_strcmp((char *)end, (char *)a));
    printf("faults: bad %d\n", bad);
}

/* the first bytes are there and may decide the result, the rest is not */
static void partly(uint8_t *room)
{
    uint8_t *end = room + BLOCK;
    struct seen x, y;
    int bad = 0, results = 0;
#define EITHER(direct, pointer) do { \
        volatile int r = 1000, w = 1000; \
        FAULT(x, r = (int)(direct)); \
        FAULT(y, w = (int)(pointer)); \
        bad += r != w || x.sig != y.sig || x.at != y.at || x.eip != y.eip || (r == 1000) != (x.sig != 0); \
        results += r != 1000; \
    } while (0)
    for (unsigned n = 1; n <= 24; ++n)
        for (unsigned have = 0; have <= n; ++have)
            for (int differ = -1; differ < (int)have; differ += differ < 1 ? 1 : 5) {
                uint8_t *p = end - have;
                p_memset(end - 32, 'q', 32);
                p_memset(a, 'q', 32);
                if (differ >= 0) p[differ] = 'b';
                EITHER(memcmp(p, a, n), p_memcmp(p, a, n));
                EITHER(memcmp(a, p, n), p_memcmp(a, p, n));
                EITHER(strcmp((char *)p, (char *)a), p_strcmp((char *)p, (char *)a));
                EITHER(strcmp((char *)a, (char *)p), p_strcmp((char *)a, (char *)p));
                EITHER((uintptr_t)memcpy(b, p, n) - (uintptr_t)b, (uintptr_t)p_memcpy(b, p, n) - (uintptr_t)b);
                if (differ >= 0) p[differ] = 0;
                EITHER(strlen((char *)p), p_strlen((char *)p));
                EITHER(strcmp((char *)p, (char *)a), p_strcmp((char *)p, (char *)a));
                EITHER((uintptr_t)memcpy(p, b, n) - (uintptr_t)p, (uintptr_t)p_memcpy(p, b, n) - (uintptr_t)p);
                EITHER((uintptr_t)memset(p, 7, n) - (uintptr_t)p, (uintptr_t)p_memset(p, 7, n) - (uintptr_t)p);
            }
    printf("partly there: bad %d, results %d\n", bad, results > 500);
}

/* the handler opens the page and the call finishes */
static void repaired(uint8_t *room)
{
    static uint8_t want[2 * BLOCK];
    uint8_t *second = room + BLOCK;
    int bad = 0;
    unsigned calls = 0;
    mprotect(second, BLOCK, PROT_READ | PROT_WRITE);
    repairs = 0;
    for (unsigned n = 1; n <= 136; n += n < 24 ? 1 : 7)
        for (int from = -90; from < 60; from += 7)
            for (int to = -40; to < 4; to += 5) {
                fill(second - 256, 512, n + (unsigned)(from * 3 + to));
                p_memcpy(want, second - 256, 512);
                p_memmove(want + 256 + to, want + 256 + from, n);
                mprotect(second, BLOCK, from % 2 ? PROT_READ : PROT_NONE);
                repair = second;
                memmove(second + to, second + from, n);
                repair = NULL;
                mprotect(second, BLOCK, PROT_READ | PROT_WRITE);
                bad += p_memcmp(want, second - 256, 512) != 0;
                ++calls;
            }
    printf("repaired: bad %d, some %d\n", bad, repairs > 100 && repairs < (int)calls);
}

int main(void)
{
    moves();
    compares();
    lengths();
    long_strings();
    cases();
    uint8_t *room = mmap(NULL, 4 * BLOCK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    room = (uint8_t *)(((uintptr_t)room + BLOCK - 1) & ~(uintptr_t)(BLOCK - 1));
    mprotect(room + BLOCK, BLOCK, PROT_NONE);
    edges(room);
    struct sigaction act;
    memset(&act, 0, sizeof(act));
    act.sa_sigaction = on_fault;
    act.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &act, NULL);
    sigaction(SIGBUS, &act, NULL);
    faults(room);
    partly(room);
    edges(room);
    repaired(room);
    return 0;
}
