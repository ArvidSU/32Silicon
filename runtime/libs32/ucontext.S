/* ucontext_t: uc_sigmask 4, uc_stack 8, uc_link 20, uc_mcontext 28, and the registers and float state inside the
   machine context that follows it */
#define AT_SIGMASK 4
#define AT_LINK 20
#define AT_EAX 44
#define AT_EBX 48
#define AT_ECX 52
#define AT_EDX 56
#define AT_EDI 60
#define AT_ESI 64
#define AT_EBP 68
#define AT_ESP 72
#define AT_EIP 84
#define AT_CONTROL 116
#define AT_VECTOR_CONTROL 140
#define SET_MASK 3

.text

.macro save_context
    movl 4(%esp), %ecx
    xorl %eax, %eax
    movl %eax, AT_EAX(%ecx)
    movl %ebx, AT_EBX(%ecx)
    movl %edi, AT_EDI(%ecx)
    movl %esi, AT_ESI(%ecx)
    movl %ebp, AT_EBP(%ecx)
    leal 4(%esp), %eax
    movl %eax, AT_ESP(%ecx)
    movl (%esp), %eax
    movl %eax, AT_EIP(%ecx)
    fnstcw AT_CONTROL(%ecx)
    stmxcsr AT_VECTOR_CONTROL(%ecx)
    leal -4(%esp), %esp
    pushl %esp
    pushl %ecx
    call _s32_context_describe
    leal 12(%esp), %esp
.endm

.globl _getcontext
.p2align 4
_getcontext:
    save_context
    xorl %eax, %eax
    ret

.globl _swapcontext
.p2align 4
_swapcontext:
    save_context
    movl 8(%esp), %eax
    movl %eax, 4(%esp)
    jmp _setcontext

.globl _setcontext
.p2align 4
_setcontext:
    movl 4(%esp), %esi
    leal AT_SIGMASK(%esi), %eax
    pushl $0
    pushl %eax
    pushl $SET_MASK
    call _sigprocmask
    movl %esi, %eax
    fldcw AT_CONTROL(%eax)
    ldmxcsr AT_VECTOR_CONTROL(%eax)
    movl AT_EBX(%eax), %ebx
    movl AT_EDI(%eax), %edi
    movl AT_ESI(%eax), %esi
    movl AT_EBP(%eax), %ebp
    movl AT_ESP(%eax), %esp
    pushl AT_EIP(%eax)
    movl AT_ECX(%eax), %ecx
    movl AT_EDX(%eax), %edx
    movl AT_EAX(%eax), %eax
    ret

/* a made context's function returns here, with its context in %esi */
.private_extern _s32_context_done
.globl _s32_context_done
.p2align 4
_s32_context_done:
    andl $-16, %esp
    movl AT_LINK(%esi), %eax
    testl %eax, %eax
    je 1f
    subl $12, %esp
    pushl %eax
    call _setcontext
1:
    subl $12, %esp
    pushl $0
    call _exit
    ud2
