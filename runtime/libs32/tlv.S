.text

.globl _s32_tlv_get_addr
.p2align 4
_s32_tlv_get_addr:
    movl 4(%eax), %ecx
    movl %gs:(,%ecx,4), %ecx
    testl %ecx, %ecx
    je _s32_tlv_get_addr_slow
    addl 8(%eax), %ecx
    movl %ecx, %eax
    ret

.globl _s32_tlv_get_addr_slow
.p2align 4
_s32_tlv_get_addr_slow:
    pushl %edx
    subl $8, %esp
    pushl %eax
    call _s32_tlv_address
    addl $12, %esp
    popl %edx
    ret
