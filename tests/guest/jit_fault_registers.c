#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

/* The registers a fault handler sees when an access fails after moves, address arithmetic, pushes and pops that the
   translator folds into one another or into the address. Every body runs often enough with good addresses first. */

uint32_t in[7], entry;
static uint32_t area[1024] __attribute__((aligned(4096)));
static uint32_t readable, closed; /* a page that can only be read and one that cannot */
static sigjmp_buf back;
static uint32_t at[9], low; /* area + 4 * low is in the closed page */

#define BODY(name, text)                                                                                          \
    extern void name(void);                                                                                       \
    __asm__(".text\n.align 4, 0x90\n.globl _" #name "\n_" #name ": pushal\n movl %esp, _entry\n movl _in, %eax\n" \
            " movl _in+4, %ecx\n movl _in+8, %edx\n movl _in+12, %ebx\n movl _in+16, %ebp\n movl _in+20, %esi\n"  \
            " movl _in+24, %edi\n" text "\n movl _entry, %esp\n popal\n ret\n")

BODY(moved_base, "movl 4(%eax), %ecx\n addl $16, %eax\n movl 4(%eax), %edx\n leal 8(%eax), %ebx\n movl (%ebx), %ebp\n"
                 " incl %esi\n movl (%eax,%esi,4), %edi");
BODY(copied_index, "movl %esi, %ecx\n movl (%eax,%esi,4), %edx\n movl %ecx, %ebp\n addl $2, %ebp\n movl 4(%eax,%ecx,4), %ebx\n"
                   " movl %edx, (%eax,%ebp,4)\n decl %ecx\n movl (%eax,%ecx,4), %edi");
BODY(pushed_base, "pushl %eax\n pushl %esi\n movl (%eax), %ecx\n popl %edx\n popl %ebx\n movl 8(%ebx), %ebp\n"
                  " movl 8(%ebx,%edx,4), %edi");
BODY(copy_and_add, "movl %esi, %ecx\n addl %edi, %ecx\n movl %esi, %edx\n shll $2, %edx\n movl (%eax,%edx), %ebx\n"
                   " movl %edi, %ebp\n subl $1, %ebp\n movl (%eax,%ecx,4), %esi");
BODY(high_half, "movl %eax, %ebx\n movl $0xaaaaaaab, %edx\n movl %esi, %eax\n mull %edx\n shrl $1, %edx\n"
                " movl (%ebx,%edx,4), %ecx\n movl (%ebx,%edi,4), %edi");
BODY(chased, "movl (%eax,%esi,4), %ecx\n movl (%ecx), %edx\n leal 4(%ecx), %ebx\n movl (%ebx), %ebp\n movl (%ebp), %edi");
BODY(read_and_write, "cmpl %edi, %esi\n adcl $0, (%eax,%esi,4)\n leal 1(%esi,%edi), %ecx\n movl %ecx, (%eax,%ecx,4)\n xorl %edx, %edx");
BODY(framed, "pushl %ebp\n movl %esp, %ebp\n subl $24, %esp\n movl %esi, -8(%ebp)\n movl %eax, (%esp)\n pushl -8(%ebp)\n"
             " movl 4(%esp), %ecx\n popl %edx\n movl (%ecx,%edx,4), %ebx\n leave\n movl (%eax,%edi,4), %ecx");

static void on_fault(int sig, siginfo_t *info, void *context)
{
    const ucontext_t *u = context;
    uint32_t r[9] = {u->uc_mcontext->__ss.__eax, u->uc_mcontext->__ss.__ecx, u->uc_mcontext->__ss.__edx,
                     u->uc_mcontext->__ss.__ebx, u->uc_mcontext->__ss.__ebp, u->uc_mcontext->__ss.__esi,
                     u->uc_mcontext->__ss.__edi, u->uc_mcontext->__ss.__esp, (uint32_t)info->si_addr};
    memcpy(at, r, sizeof(at));
    siglongjmp(back, 1);
}

static void show(const char *name, uint32_t v)
{
    uint32_t a = (uint32_t)area, s = entry;
    if (v == 4 * low) printf(" %s=4*low", name);
    else if (v - closed < 0x4000u) printf(" %s=closed+%x", name, v - closed);
    else if (v - readable < 0x4000u) printf(" %s=readable+%x", name, v - readable);
    else if (v - low + 0x1000u < 0x1040u) printf(" %s=low%+d", name, (int)(v - low));
    else if (v - a < sizeof(area)) printf(" %s=area+%x", name, v - a);
    else if (s - v < 0x1000u) printf(" %s=esp-%x", name, s - v);
    else printf(" %s=%x", name, v);
}

static void run(const char *name, void (*body)(void), uint32_t eax, uint32_t esi, uint32_t edi)
{
    static const char *const names[9] = {"eax", "ecx", "edx", "ebx", "ebp", "esi", "edi", "esp", "at"};
    for (int k = 0; k < 1024; ++k) area[k] = (uint32_t)&area[(k * 7 + 3) & 511];
    area[600] = closed + 0x40;
    area[601] = (uint32_t)&area[602];
    area[603] = closed + 0x50;
    for (int k = 0; k < 3000; ++k) {
        uint32_t good[7] = {(uint32_t)area, 1, 2, 3, 4, 6 + 3 * (k & 3), 6};
        memcpy(in, good, sizeof(in));
        body();
    }
    uint32_t bad[7] = {eax, 0x11, 0x22, 0x33, 0x44, esi, edi};
    memcpy(in, bad, sizeof(in));
    printf("%s:", name);
    if (sigsetjmp(back, 1)) {
        for (int k = 0; k < 9; ++k) show(names[k], at[k]);
        printf("\n");
        return;
    }
    body();
    printf(" no fault\n");
}

int main(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = on_fault;
    action.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &action, NULL);
    sigaction(SIGBUS, &action, NULL);
    uint32_t a = (uint32_t)area;
    readable = (uint32_t)mmap(NULL, 0x8000, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
    closed = readable + 0x4000;
    mprotect((void *)closed, 0x4000, PROT_NONE);
    low = (closed + 0x100 - a) / 4;
    run("moved base", moved_base, a, low + 3, 9);
    run("moved base, no base", moved_base, closed + 0x30, 1, 9);
    run("copied index", copied_index, a, low, 9);
    run("copied index, store", copied_index, a, low - 0x1000, 9);
    run("pushed base", pushed_base, a, low + 7, 9);
    run("copy and add", copy_and_add, a, 3, low);
    run("copy and add, first access", copy_and_add, a, low, 4);
    run("high half", high_half, a, 30, low);
    run("high half, first access", high_half, closed + 0x200, 30, 9);
    run("chased", chased, a, low, 9);
    run("chased, second access", chased, a, 600, 9);
    run("chased, last access", chased, a, 601, 9);
    run("read and write", read_and_write, a, low, 4);
    run("read and write, second access", read_and_write, a, 7, low);
    run("framed", framed, a, low, 9);
    run("framed, after leave", framed, a, 5, low);
    return 0;
}
