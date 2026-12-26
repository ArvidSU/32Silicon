// Changing a program's own read-only code the ways a real Mac allows: after mprotect or vm_protect made the page
// writable, from the same thread, from inside a loop that calls the code, and while another thread runs it.
// A small program's code shares its 16 KB host page with writable data. Expected output is written by hand.
#include <libkern/OSCacheControl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

int value_a(void);
int value_b(void);
int count_loop(int n, void (*f)(int));
extern uint8_t value_a_imm[], value_b_imm[], count_loop_imm[];

__asm__(".text\n .p2align 4, 0x90\n"
        ".globl _value_a\n_value_a:\n nop\n nop\n nop\n .byte 0xb8\n.globl _value_a_imm\n_value_a_imm:\n .long 1\n ret\n"
        ".p2align 4, 0x90\n"
        ".globl _value_b\n_value_b:\n nop\n nop\n nop\n .byte 0xb8\n.globl _value_b_imm\n_value_b_imm:\n .long 1\n ret\n"
        ".p2align 4, 0x90\n"
        ".globl _count_loop\n_count_loop:\n pushl %ebx\n pushl %esi\n pushl %edi\n movl 16(%esp), %ebx\n xorl %esi, %esi\n"
        " subl $16, %esp\n .p2align 2, 0x90\n"
        "2: nop\n nop\n nop\n .byte 0xb8\n.globl _count_loop_imm\n_count_loop_imm:\n .long 1\n addl %eax, %esi\n movl %ebx, (%esp)\n"
        " calll *36(%esp)\n decl %ebx\n jne 2b\n addl $16, %esp\n movl %esi, %eax\n popl %edi\n popl %esi\n popl %ebx\n ret\n");

static uint8_t *page_of(const uint8_t *p) { return (uint8_t *)((uintptr_t)p & ~(uintptr_t)4095); }

static void set(uint8_t *at, uint32_t v, int how)
{
    uint8_t *page = page_of(at);
    if (how) vm_protect(mach_task_self(), (vm_address_t)page, 4096, 0, VM_PROT_ALL);
    else mprotect(page, 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    *(volatile uint32_t *)at = v;
    if (how) vm_protect(mach_task_self(), (vm_address_t)page, 4096, 0, VM_PROT_READ | VM_PROT_EXECUTE);
    else mprotect(page, 4096, PROT_READ | PROT_EXEC);
}

static void midway(int n)
{
    if (n == 500) set(count_loop_imm, 3, 0);
}

static void *caller(void *a)
{
    while (value_b() != 77) {}
    *(volatile int *)a = 1;
    return a;
}

int main(void)
{
    int sum = 0;
    for (int k = 0; k < 1000; ++k) sum += value_a();
    printf("before %d\n", sum);
    for (int v = 2; v < 6; ++v) {
        set(value_a_imm, (uint32_t)v, v & 1);
        sum = 0;
        for (int k = 0; k < 1000; ++k) sum += value_a();
        printf("patched %d\n", sum);
    }
    printf("other %d\n", value_b());

    printf("loop %d\n", count_loop(1000, midway));
    printf("again %d\n", count_loop(1000, midway));

    pthread_t t;
    volatile int done = 0;
    pthread_create(&t, NULL, caller, (void *)&done);
    usleep(20000);
    printf("done %d\n", done);
    set(value_b_imm, 77, 1);
    pthread_join(t, NULL);
    printf("done %d\n", done);

    uint8_t *made = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    static const uint8_t code[] = {0xb8, 1, 0, 0, 0, 0xc3};
    for (int v = 1; v < 4; ++v) {
        mprotect(made, 4096, PROT_READ | PROT_WRITE);
        memcpy(made, code, sizeof(code));
        made[1] = (uint8_t)v;
        mprotect(made, 4096, PROT_READ | PROT_EXEC);
        sys_icache_invalidate(made, sizeof(code));
        sum = 0;
        for (int k = 0; k < 100; ++k) sum += ((int (*)(void))made)();
        printf("made %d\n", sum);
    }
    munmap(made, 4096);
    return 0;
}
