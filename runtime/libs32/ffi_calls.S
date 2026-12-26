.text

/* s32_ffi_call(function, words, size, kind, result) */
.private_extern _s32_ffi_call
.globl _s32_ffi_call
.p2align 4
_s32_ffi_call:
    pushl %ebp
    movl %esp, %ebp
    pushl %esi
    pushl %edi
    movl 16(%ebp), %ecx
    subl %ecx, %esp
    andl $-16, %esp
    movl 12(%ebp), %esi
    movl %esp, %edi
    shrl $2, %ecx
    cld
    rep
    movsl
    call *8(%ebp)
    movl 20(%ebp), %ecx
    movl 24(%ebp), %esi
    cmpl $3, %ecx
    je 3f
    cmpl $4, %ecx
    je 4f
    cmpl $5, %ecx
    je 5f
    testl %esi, %esi
    je 9f
    cmpl $1, %ecx
    je 1f
    cmpl $2, %ecx
    je 2f
    cmpl $6, %ecx
    je 6f
    cmpl $7, %ecx
    je 7f
9:
    leal -8(%ebp), %esp
    popl %edi
    popl %esi
    popl %ebp
    ret
2:
    movl %edx, 4(%esi)
1:
    movl %eax, (%esi)
    jmp 9b
6:
    movb %al, (%esi)
    jmp 9b
7:
    movw %ax, (%esi)
    jmp 9b
3:
    testl %esi, %esi
    je 8f
    fstps (%esi)
    jmp 9b
4:
    testl %esi, %esi
    je 8f
    fstpl (%esi)
    jmp 9b
5:
    testl %esi, %esi
    je 8f
    fstpt (%esi)
    jmp 9b
8:
    fstp %st(0)
    jmp 9b

/* a closure jumps here with its own address in %eax */
.private_extern _s32_ffi_closure_entry
.globl _s32_ffi_closure_entry
.p2align 4
_s32_ffi_closure_entry:
    pushl %ebp
    movl %esp, %ebp
    subl $40, %esp
    movl $0, -24(%ebp)
    movl $0, -20(%ebp)
    leal -24(%ebp), %ecx
    movl %ecx, 8(%esp)
    leal 8(%ebp), %ecx
    movl %ecx, 4(%esp)
    movl %eax, (%esp)
    call _s32_ffi_closure_run
    cmpl $3, %eax
    je 3f
    cmpl $4, %eax
    je 4f
    cmpl $5, %eax
    je 5f
    cmpl $8, %eax
    je 8f
    movl -24(%ebp), %eax
    movl -20(%ebp), %edx
    leave
    ret
3:
    flds -24(%ebp)
    leave
    ret
4:
    fldl -24(%ebp)
    leave
    ret
5:
    fldt -24(%ebp)
    leave
    ret
8:
    movl 8(%ebp), %eax
    leave
    ret $4
