// A program that patches its own read-only code and leaves the fault to its handler, which makes the page writable: once
// the store is done the new code runs, whether the page shares a 16 KB host page with data or not, and whether the code
// first ran before the handler was there or after.
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define VALUE(name) \
    int name(void); \
    extern uint8_t name##_imm[]; \
    __asm__(".text\n .p2align 4, 0x90\n.globl _" #name "\n_" #name ":\n nop\n nop\n nop\n .byte 0xb8\n" \
            ".globl _" #name "_imm\n_" #name "_imm:\n .long 1\n ret\n .p2align 4\n");

VALUE(first)
__asm__(".text\n .space 81920, 0x90\n");
VALUE(middle)
VALUE(beside)
__asm__(".text\n .space 81920, 0x90\n");
VALUE(last)
VALUE(late)

static void handler(int s, siginfo_t *i, void *c)
{
    (void)s, (void)c;
    if (mprotect((void *)((uintptr_t)i->si_addr & ~4095u), 4096, PROT_READ | PROT_WRITE | PROT_EXEC)) _exit(3);
}

static int sum(int (*f)(void))
{
    int s = 0;
    for (int k = 0; k < 1000; ++k) s += f();
    return s;
}

static void patch(const char *name, int (*f)(void), uint8_t *imm)
{
    printf("%s: %d", name, sum(f));
    *(volatile uint32_t *)imm = 5;
    printf(" %d", sum(f));
    *(volatile uint32_t *)imm = 7;
    printf(" %d\n", sum(f));
}

int main(void)
{
    int before = sum(first) + sum(middle) + sum(beside) + sum(last);
    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = handler;
    a.sa_flags = SA_SIGINFO;
    sigaction(SIGBUS, &a, NULL);
    sigaction(SIGSEGV, &a, NULL);
    printf("before %d\n", before);
    patch("first", first, first_imm);
    patch("middle", middle, middle_imm);
    patch("beside", beside, beside_imm);
    patch("last", last, last_imm);
    patch("late", late, late_imm);
    return 0;
}
