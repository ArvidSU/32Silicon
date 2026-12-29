#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

/* The flags a fault handler sees when the program itself never reads them: the block after the access overwrites them.
   Each body also exists with a pushf before the access, which gives the right answer, and starts with every flag set
   the other way. The code fills whole pages of its
   own, so that it counts as constant and the translator looks at the next block. The program's first fault comes where
   it still reads the flags itself: those are right from the start, the others from the second fault on. */

uint32_t in[4], truth, stale, word;
static uint32_t page, seen, faults;

#define LOAD " movl (%esi), %edi\n"
#define HEAD " pushal\n movl _in, %eax\n movl _in+4, %ecx\n movl _in+8, %edx\n movl _in+12, %esi\n pushl _stale\n popfl\n jmp 1f\n .align 4, 0x90\n1: "
#define NEXT " jmp 3f\n .align 4, 0x90\n3: "
#define TAIL " jmp 2f\n .align 4, 0x90\n2: addl %edx, %edx\n popal\n ret\n"
#define BODY(name, before, after)                                                                                    \
    extern void name(void), name##_truth(void);                                                                      \
    __asm__(".text\n .align 4, 0x90\n.globl _" #name ", _" #name "_truth\n_" #name ":" HEAD before "\n" LOAD after TAIL \
            " .align 4, 0x90\n_" #name "_truth:" HEAD before "\n pushfl\n popl _truth\n" LOAD after TAIL);

__asm__(".text\n .space 0x4000, 0x90\n");
BODY(first, "shll $3, %eax", " pushfl\n popl %ebx\n")
BODY(shl_, "shll $3, %eax", "")
BODY(shr_, "shrl $5, %eax", "")
BODY(sar_, "sarl $31, %eax", "")
BODY(shl_cl, "shll %cl, %eax", "")
BODY(shl_byte, "shlb $2, %al", "")
BODY(shl_memory, "shll $4, _word", "")
BODY(shld_, "shldl $5, %ecx, %eax", "")
BODY(imul_, "imull %ecx, %eax", "")
BODY(mul_, "mull %ecx", "")
BODY(divided, "mull %ecx\n shrl $3, %edx", "")
BODY(add_, "addl %ecx, %eax", "")
BODY(sub_, "subl %ecx, %eax", "")
BODY(and_, "andl %ecx, %eax", "")
BODY(cmp_, "cmpl %ecx, %eax", "")
BODY(cmp_byte, "cmpb $77, %al", "")
BODY(inc_, "incl %eax", "")
BODY(neg_, "negl %eax", "")
BODY(copied, "movl %eax, %ebx\n shrl $9, %ebx", "")
BODY(test_shr, "testl %ecx, %eax", NEXT "shrl $7, %edx\n")
BODY(cmp_mul, "cmpl %ecx, %eax", NEXT "imull %edx, %edx\n")
BODY(pushed, "shrl $1, %eax\n pushl %eax\n popl %ebx", NEXT "shrl $7, %edx\n")
__asm__(".text\n .space 0x4000, 0x90\n");

static void on_fault(int sig, siginfo_t *info, void *context)
{
    const ucontext_t *u = context;
    seen = (uint32_t)u->uc_mcontext->__ss.__eflags;
    ++faults;
    mprotect((void *)page, 0x4000, PROT_READ | PROT_WRITE);
}

static void run(const char *name, void (*body)(void), void (*with_truth)(void))
{
    static const uint32_t inputs[6][3] = {{0x80000001u, 3, 5}, {0, 0, 0}, {0x7fffffffu, 0xffffffffu, 1},
                                          {0x12345678u, 0x9abcdef0u, 0xffffffffu}, {77, 77, 77}, {0xfffffff0u, 0x10u, 0x80u}};
    printf("%s:", name);
    for (int k = 0; k < 6; ++k) {
        memcpy(in, inputs[k], 12);
        in[3] = page;
        for (int warm = 0; warm < 5; ++warm) {
            word = in[0];
            if (warm < 3) body();
            else with_truth();
            if (warm == 3) stale = ~truth & 0x8d5;
        }
        mprotect((void *)page, 0x4000, PROT_NONE);
        word = in[0];
        faults = 0;
        body();
        if (faults != 1) printf(" %u faults", faults);
        if ((seen ^ truth) & 0x8d5) printf(" %x for %x", seen & 0x8d5, truth & 0x8d5);
        else printf(" ok");
    }
    printf("\n");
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
#define RUN(name) run(#name, name, name##_truth);
    RUN(first) RUN(shl_) RUN(shr_) RUN(sar_) RUN(shl_cl) RUN(shl_byte) RUN(shl_memory) RUN(shld_) RUN(imul_) RUN(mul_) RUN(divided)
    RUN(add_) RUN(sub_) RUN(and_) RUN(cmp_) RUN(cmp_byte) RUN(inc_) RUN(neg_) RUN(copied) RUN(test_shr) RUN(cmp_mul)
    RUN(pushed)
    return 0;
}
