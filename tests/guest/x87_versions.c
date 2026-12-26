#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

/* Code translated once for each state of the x87 stack and each control word it meets: called with up to seven values
   on the stack in changing orders, then changed and called again, then with values a loop cannot keep in registers. */
extern double mix(const double *p);
extern double rows(const double *p, int n);
extern double deeper(const double *p, int n);
extern uint8_t mix_op[], rows_op[];

__asm__(".text\n.align 12\n.globl _mix, _rows, _deeper, _mix_op, _rows_op\n"
        "_mix: movl 4(%esp), %eax\n fldl (%eax)\n"
        "_mix_op: fmull 8(%eax)\n fdivl 16(%eax)\n ret\n"
        "_rows: movl 4(%esp), %eax\n movl 8(%esp), %ecx\n fldl (%eax)\n"
        "1: fmull 8(%eax)\n"
        "_rows_op: faddl 16(%eax)\n decl %ecx\n jnz 1b\n ret\n"
        "_deeper: movl 4(%esp), %eax\n movl 8(%esp), %ecx\n fldz\n"
        "1: fldl (%eax)\n fdivl 16(%eax)\n decl %ecx\n jnz 1b\n movl 8(%esp), %ecx\n"
        "2: faddp\n decl %ecx\n jnz 2b\n ret\n.align 12\n");

static double v[4] = {1.25, 0.6, 2.7, 3.0};
static uint32_t sum;

static void note(double d)
{
    uint32_t w[2];
    memcpy(w, &d, 8);
    sum = (sum ^ w[0]) * 16777619u;
    sum = (sum ^ w[1]) * 16777619u;
}

static void at(int depth, int word, int what)
{
    static const uint16_t words[3] = {0x037f, 0x0f7f, 0x027f};
    uint16_t control = words[word];
    double left = 0, d;
    __asm__ volatile("fninit\n fldcw %0" : : "m"(control));
    for (int k = 0; k < depth; ++k) __asm__ volatile("fldpi");
    if (what == 0) __asm__ volatile("pushl %1\n call _mix\n addl $4, %%esp\n fstpl %0" : "=m"(d) : "r"(v) : "eax", "ecx", "edx", "cc", "memory");
    else if (what == 1) __asm__ volatile("pushl $9\n pushl %1\n call _rows\n addl $8, %%esp\n fstpl %0" : "=m"(d) : "r"(v) : "eax", "ecx", "edx", "cc", "memory");
    else __asm__ volatile("pushl $3\n pushl %1\n call _deeper\n addl $8, %%esp\n fstpl %0" : "=m"(d) : "r"(v) : "eax", "ecx", "edx", "cc", "memory");
    for (int k = 0; k < depth; ++k) {
        double pi;
        __asm__ volatile("fstpl %0" : "=m"(pi));
        left += pi;
    }
    uint16_t status;
    __asm__ volatile("fnstsw %0\n fninit" : "=m"(status));
    note(d);
    note(left + (status & 0x3800));
}

static void round_of(const char *name)
{
    static const int order[] = {0, 1, 0, 3, 1, 5, 2, 7, 6, 4, 0, 2, 7, 1, 1, 3, 3, 5, 0, 0, 6, 6, 4, 4, 2, 2, 7, 7};
    for (int what = 0; what < 3; ++what) {
        sum = 2166136261u;
        for (int turn = 0; turn < 40; ++turn)
            for (unsigned k = 0; k < sizeof(order) / sizeof(order[0]); ++k)
                if (what != 2 || order[k] < 5) at(order[k], turn < 20 ? 0 : (int)(k + (unsigned)turn) % 3, what);
        printf("%s %d: %08x\n", name, what, sum);
    }
}

static void change(uint8_t *at, uint8_t byte)
{
    void *page = (void *)((uintptr_t)at & ~(uintptr_t)4095);
    if (mprotect(page, 4096, PROT_READ | PROT_WRITE | PROT_EXEC)) perror("mprotect");
    at[1] = byte;
    if (mprotect(page, 4096, PROT_READ | PROT_EXEC)) perror("mprotect");
}

int main(void)
{
    round_of("first");
    change(mix_op, 0x40);  /* fmull 8(%eax) -> faddl 8(%eax) */
    round_of("mix changed");
    change(rows_op, 0x60); /* faddl 16(%eax) -> fsubl 16(%eax) */
    round_of("rows changed");
    static const uint64_t odd[4] = {0x7ff0000000000001ull, 0x7ff8000000000005ull, 0x7ff0000000000000ull, 1};
    for (int k = 0; k < 4; ++k) {
        memcpy(&v[k % 3], &odd[k], 8);
        round_of(k == 0 ? "signalling" : k == 1 ? "quiet" : k == 2 ? "infinite" : "tiny");
        v[k % 3] = 1.5;
    }
    round_of("last");
    return 0;
}
