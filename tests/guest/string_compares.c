#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

/* repe cmps, repne scas, repe scas, rep stos and rep movs against loops that do one element at a time: registers, flags
   and memory, up to a page that must not be touched and into it. */
struct regs { uint32_t esi, edi, ecx, eax, flags; };

#define FORM(name, text) \
    static __attribute__((noinline)) void name(struct regs *r, int down) \
    { \
        uint32_t s = r->esi, d = r->edi, c = r->ecx, f = down ? 0x400 : 0; \
        __asm__ volatile("pushl %3\n addl $0x283, (%%esp)\n popfl\n " text "\n pushfl\n popl %3\n cld" \
                         : "+S"(s), "+D"(d), "+c"(c), "+b"(f) : "a"(r->eax) : "cc", "memory"); \
        r->esi = s, r->edi = d, r->ecx = c, r->flags = f & 0x8d5; \
    }

FORM(cmpsb, "repe cmpsb") FORM(cmpsw, "repe cmpsw") FORM(cmpsl, "repe cmpsl")
FORM(scasb, "repne scasb") FORM(scasw, "repne scasw") FORM(scasl, "repne scasl")
FORM(skipb, "repe scasb") FORM(skipw, "repe scasw") FORM(skipl, "repe scasl")

typedef void form(struct regs *, int);
static form *const forms[3][3] = {{cmpsb, cmpsw, cmpsl}, {scasb, scasw, scasl}, {skipb, skipw, skipl}};

static uint32_t at(uint32_t a, unsigned size)
{
    uint32_t v = 0;
    memcpy(&v, (void *)a, size);
    return v;
}

static uint32_t flags_of(uint32_t a, uint32_t b, unsigned size)
{
    unsigned top = size * 8 - 1;
    uint32_t mask = size == 4 ? 0xffffffffu : (1u << (size * 8)) - 1, r = (a - b) & mask, f = 0;
    if (a < b) f |= 1;
    if (!(__builtin_popcount(r & 0xff) & 1)) f |= 4;
    if ((a ^ b ^ r) & 16) f |= 16;
    if (!r) f |= 64;
    if (r >> top & 1) f |= 128;
    if (((a ^ b) & (a ^ r)) >> top & 1) f |= 0x800;
    return f;
}

static void model(struct regs *r, int kind, unsigned size, int down)
{
    uint32_t step = down ? -size : size, mask = size == 4 ? 0xffffffffu : (1u << (size * 8)) - 1;
    r->flags = 0x81;
    while (r->ecx) {
        uint32_t a = kind ? r->eax & mask : at(r->esi, size), b = at(r->edi, size);
        r->flags = flags_of(a, b, size);
        if (!kind) r->esi += step;
        r->edi += step;
        --r->ecx;
        if ((a == b) == (kind == 1)) break;
    }
}

static int bad, ran;

static void check(form *f, struct regs in, int kind, unsigned size, int down)
{
    struct regs a = in, b = in;
    f(&a, down);
    model(&b, kind, size, down);
    ++ran;
    if (memcmp(&a, &b, sizeof(a)) && bad++ < 5)
        printf("kind %d size %u down %d ecx %u: %d %d %u %x, not %d %d %u %x\n", kind, size, down, in.ecx, (int)(a.esi - in.esi),
               (int)(a.edi - in.edi), a.ecx, a.flags, (int)(b.esi - in.esi), (int)(b.edi - in.edi), b.ecx, b.flags);
}

static sigjmp_buf back;
static struct regs seen;
static uint32_t address;

static void fault(int sig, siginfo_t *info, void *context)
{
    ucontext_t *u = context;
    seen.esi = u->uc_mcontext->__ss.__esi;
    seen.edi = u->uc_mcontext->__ss.__edi;
    seen.ecx = u->uc_mcontext->__ss.__ecx;
    seen.flags = u->uc_mcontext->__ss.__eflags & 0x8d5;
    address = (uint32_t)info->si_addr;
    siglongjmp(back, 1);
}

static uint32_t seed = 1;
static uint32_t next(void) { return (seed = seed * 1103515245u + 12345u) >> 8; }

int main(void)
{
    uint8_t *m = mmap(0, 0x10000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0), *n;
    m = (uint8_t *)(((uint32_t)m + 0x3fff) & ~0x3fffu);
    n = m + 0x8000;
    mprotect(m + 0x4000, 0x4000, PROT_NONE);
    for (int turn = 0; turn < 60000; ++turn) {
        int kind = (int)(next() % 3), down = next() % 8 == 0;
        unsigned which = next() % 3, size = 1u << which, count = next() % 4 ? next() % 40 : next() % 3000;
        if (turn % 500 == 0) {
            uint8_t v = (uint8_t)next();
            memset(m, v, 0x4000);
            memset(n, v, 0x3000);
        }
        uint32_t s = next() % (0x3000 - 4 * count - 8), d = next() % (0x3000 - 4 * count - 8);
        uint32_t hit = next() % (count * size + 1);
        uint8_t was = n[d + hit];
        n[d + hit] ^= (uint8_t)next();
        struct regs r = {(uint32_t)m + s + (down ? hit + 4 : 0), (uint32_t)n + d + (down ? hit + 4 : 0), count, 0, 0};
        if (down && count > (s < d ? s : d) / 4) count = r.ecx = (s < d ? s : d) / 4;
        r.eax = next() % 2 ? at((uint32_t)n + d + hit / size * size, 4) : m[0] * 0x01010101u;
        check(forms[kind][which], r, kind, size, down);
        n[d + hit] = was;
    }
    printf("%d runs, %d differ\n", ran, bad);

    /* up to the last element before the page nobody may touch, and into it */
    struct sigaction action = {.sa_sigaction = fault, .sa_flags = SA_SIGINFO}, old;
    memset(m, 'a', 0x4000);
    memset(n, 'a', 0x3000);
    sigaction(SIGBUS, &action, &old);
    sigaction(SIGSEGV, &action, &old);
    for (int turn = 0; turn < 40; ++turn)
        for (int kind = 0; kind < 3; ++kind)
            for (unsigned which = 0; which < 3; ++which) {
                unsigned size = 1u << which, left = turn % 5 ? 16 + 8 * (turn % 9) : 1 + turn % 3;
                struct regs r = {(uint32_t)m + 0x4000 - left * size, kind ? (uint32_t)m + 0x4000 - left * size : (uint32_t)n, left, kind == 1 ? 0x61616162 : 0x61616161, 0};
                check(forms[kind][which], r, kind, size, 0);
                r.ecx = left + 1000;
                if (!sigsetjmp(back, 1)) {
                    forms[kind][which](&r, 0);
                    printf("kind %d size %u: no fault\n", kind, size);
                } else if (seen.ecx != 1000 || seen.edi != r.edi + left * size || seen.esi != r.esi + (kind ? 0 : left * size) ||
                           address != (uint32_t)m + 0x4000 || seen.flags != 0x81) {
                    if (bad++ < 5) printf("kind %d size %u: ecx %u flags %x edi %d esi %d at %d\n", kind, size, seen.ecx, seen.flags, (int)(seen.edi - r.edi),
                                          (int)(seen.esi - r.esi), (int)(address - (uint32_t)m));
                }
                if (kind) continue;
                m[0x3fff] = 'b';
                r = (struct regs){(uint32_t)m + 0x4000 - left * size, (uint32_t)n, 0xffffffffu, 0, 0};
                check(forms[kind][which], r, kind, size, 0);
                m[0x3fff] = 'a';
            }
    printf("%d runs, %d differ\n", ran, bad);

    /* fills with patterns, and copies onto themselves in both directions */
    static uint8_t want[0x3000];
    int wrong = 0;
    for (int turn = 0; turn < 3000; ++turn) {
        for (unsigned k = 0; k < 0x3000; k += 4) {
            uint32_t v = next() * 7;
            memcpy(n + k, &v, 4);
        }
        memcpy(want, n, 0x3000);
        unsigned which = next() % 3, size = 1u << which, count = next() % 4 ? next() % 60 : next() % 1000;
        uint32_t s = next() % 4000, d = next() % 2 ? s + next() % 40 : s - (s < 40 ? s : next() % 40), v = next() * 5;
        if (turn & 1) {
            for (unsigned k = 0; k < count * size; k += size) memcpy(want + d + k, &v, size);
            void *to = n + d;
            unsigned c = count;
            if (which == 0) __asm__ volatile("rep stosb" : "+D"(to), "+c"(c) : "a"(v) : "memory");
            else if (which == 1) __asm__ volatile("rep stosw" : "+D"(to), "+c"(c) : "a"(v) : "memory");
            else __asm__ volatile("rep stosl" : "+D"(to), "+c"(c) : "a"(v) : "memory");
            wrong += c || to != n + d + count * size;
        } else {
            for (unsigned k = 0; k < count * size; k += size) {
                uint32_t x;
                memcpy(&x, want + s + k, size);
                memcpy(want + d + k, &x, size);
            }
            void *to = n + d, *from = n + s;
            unsigned c = count;
            if (which == 0) __asm__ volatile("rep movsb" : "+D"(to), "+S"(from), "+c"(c) : : "memory");
            else if (which == 1) __asm__ volatile("rep movsw" : "+D"(to), "+S"(from), "+c"(c) : : "memory");
            else __asm__ volatile("rep movsl" : "+D"(to), "+S"(from), "+c"(c) : : "memory");
            wrong += c || to != n + d + count * size || from != n + s + count * size;
        }
        wrong += memcmp(want, n, 0x3000) != 0;
    }
    printf("%d fills and copies differ\n", wrong);
    return 0;
}
