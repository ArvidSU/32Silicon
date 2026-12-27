// Leaving a saved processor state with iret, as the eON games do.
#include <stdio.h>

static unsigned flags_after, taken;

__attribute__((naked, noinline)) static void leave(void)
{
    __asm__("pushl %ebp\n\t"
            "movl %esp, %ebp\n\t"
            "pushl %ebx\n\t"
            "calll 1f\n"
            "1: popl %ebx\n\t"
            "pushfl\n\t"
            "popl %eax\n\t"
            "andl $~0x8d5, %eax\n\t"
            "orl $0x841, %eax\n\t" /* carry, zero, overflow */
            "pushl %eax\n\t"
            "pushl %cs\n\t"
            "leal 2f-1b(%ebx), %ecx\n\t"
            "pushl %ecx\n\t"
            "xorl %eax, %eax\n\t"
            "incl %eax\n\t" /* other flags than the saved ones */
            "iretl\n\t"
            "ud2\n"
            "2: pushfl\n\t"
            "popl %eax\n\t"
            "popl %ebx\n\t"
            "popl %ebp\n\t"
            "retl");
}

int main(void)
{
    unsigned (*call)(void) = (unsigned (*)(void))leave;
    for (int k = 0; k < 2000; ++k) {
        flags_after = call();
        taken += (flags_after & 0x8d5) == 0x841;
    }
    printf("flags %x, right %u times\n", flags_after & 0x8d5, taken);
    return 0;
}
