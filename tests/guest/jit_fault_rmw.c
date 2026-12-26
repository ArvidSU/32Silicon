#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

/* Instructions that change memory, on a page that can only be read: the handler sees the flags from before the
   instruction, and after it has made the page writable the instruction runs again with them. The second body of each
   never reads the new flags. */

uint32_t set, got;
static uint32_t page, seen, faults;

#define HEAD " pushal\n movl _page, %esi\n movl $0x91234567, %eax\n movl $5, %ecx\n movl $0x80000011, %edx\n pushl _set\n popfl\n"
#define TAIL "\n popal\n ret\n"
#define BODY(n, insn)                                                                                   \
    extern void live##n(void), dead##n(void);                                                           \
    __asm__(".text\n .align 4, 0x90\n.globl _live" #n ", _dead" #n "\n_live" #n ":" HEAD insn           \
            "\n pushfl\n popl _got" TAIL " .align 4, 0x90\n_dead" #n ":" HEAD insn "\n xorl %ecx, %ecx" TAIL);
#define LIST(X)                                                                                                        \
    X(0, "addl %edx, (%esi)") X(1, "orl %edx, (%esi)") X(2, "adcl %edx, (%esi)") X(3, "sbbl %edx, (%esi)")             \
    X(4, "andl %edx, (%esi)") X(5, "subl %edx, (%esi)") X(6, "xorl %edx, (%esi)") X(7, "adcl $0, (%esi)")              \
    X(8, "sbbl $7, (%esi)") X(9, "addb %dl, (%esi)") X(10, "adcb %dl, (%esi)") X(11, "sbbb $3, (%esi)")                \
    X(12, "xorb %dl, (%esi)") X(13, "addw %dx, (%esi)") X(14, "adcw %dx, (%esi)") X(15, "sbbw $9, (%esi)")             \
    X(16, "andw %dx, (%esi)") X(17, "incl (%esi)") X(18, "decl (%esi)") X(19, "incb (%esi)") X(20, "decw (%esi)")      \
    X(21, "negl (%esi)") X(22, "negb (%esi)") X(23, "notl (%esi)") X(24, "shll $3, (%esi)") X(25, "shrl %cl, (%esi)")  \
    X(26, "sarl $1, (%esi)") X(27, "shlb $2, (%esi)") X(28, "sarw $3, (%esi)") X(29, "roll $3, (%esi)")                \
    X(30, "rorl $1, (%esi)") X(31, "rcll $1, (%esi)") X(32, "rcrl $1, (%esi)") X(33, "shldl $5, %edx, (%esi)")         \
    X(34, "shrdl %cl, %edx, (%esi)") X(35, "btsl $4, (%esi)") X(36, "btrl %ecx, (%esi)") X(37, "btcl $31, (%esi)")     \
    X(38, "xaddl %edx, (%esi)") X(39, "cmpxchgl %edx, (%esi)") X(40, "lock\n addl %edx, (%esi)")                       \
    X(41, "lock\n decl (%esi)") X(42, "lock\n xaddl %edx, (%esi)") X(43, "xchgl %edx, (%esi)") X(44, "sete (%esi)")
LIST(BODY)

static const struct test {
    const char *text;
    void (*live)(void), (*dead)(void);
} tests[] = {
#define ROW(n, insn) {insn, live##n, dead##n},
    LIST(ROW)
};

static void on_fault(int sig, siginfo_t *info, void *context)
{
    const ucontext_t *u = context;
    seen = (uint32_t)u->uc_mcontext->__ss.__eflags;
    ++faults;
    mprotect((void *)page, 0x4000, PROT_READ | PROT_WRITE);
}

int main(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = on_fault;
    action.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &action, NULL);
    sigaction(SIGBUS, &action, NULL);
    page = (uint32_t)mmap(NULL, 0x4000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    volatile uint32_t *word = (volatile uint32_t *)page;
    static const uint32_t values[4] = {0x91234567u, 0xffffffffu, 0, 0x7fffffeeu};
    unsigned wrong = 0, runs = 0;
    for (unsigned k = 0; k < sizeof(tests) / sizeof(*tests); ++k) {
        for (unsigned c = 0; c < 16; ++c) {
            void (*body)(void) = c & 1 ? tests[k].dead : tests[k].live;
            set = c & 2 ? 0xad7 : 0x202;
            uint32_t value = 0, flags = 0;
            got = 0;
            for (int warm = 0; warm < 5; ++warm) {
                *word = values[c >> 2];
                body();
                value = *word;
                flags = got;
            }
            *word = values[c >> 2];
            mprotect((void *)page, 0x4000, PROT_READ);
            faults = got = 0;
            body();
            ++runs;
            if (faults == 1 && !((seen ^ set) & 0x8d5) && *word == value && !((got ^ flags) & 0x8d5)) continue;
            ++wrong;
            printf("%s of %x after %x: %u faults, handler saw %x, result %x for %x, flags %x for %x\n", tests[k].text, values[c >> 2],
                   set, faults, seen & 0x8d5, *word, value, got & 0x8d5, flags & 0x8d5);
        }
    }
    printf("%u runs, %u wrong\n", runs, wrong);
    return 0;
}
