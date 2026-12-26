// sdk: 10.6
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <unistd.h>

// Every instruction runs on good memory, then on memory that a handler makes good: the state the handler sees must be
// the one before the instruction, and both runs must end alike.
struct state {
    uint32_t r[8], flags;
    uint32_t pad[3];
    uint8_t fx[512];
};
struct state start __attribute__((aligned(16))), end __attribute__((aligned(16)));
struct state good __attribute__((aligned(16)));
uint32_t outside_esp;
extern void run_probe(void (*code)(void));
extern void finish_probe(void);
__asm__(".text\n.globl _run_probe\n_run_probe:\n movl 4(%esp),%eax\n pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n movl %esp,_outside_esp\n"
        " fxrstor _start+48\n movl %eax,_target\n pushl _start+32\n popfl\n movl _start+16,%esp\n movl _start,%eax\n movl _start+4,%ecx\n"
        " movl _start+8,%edx\n movl _start+12,%ebx\n movl _start+20,%ebp\n movl _start+24,%esi\n movl _start+28,%edi\n jmp *_target\n"
        ".globl _finish_probe\n_finish_probe:\n movl %eax,_end\n movl %ecx,_end+4\n movl %edx,_end+8\n movl %ebx,_end+12\n movl %esp,_end+16\n movl %ebp,_end+20\n"
        " movl %esi,_end+24\n movl %edi,_end+28\n movl _outside_esp,%esp\n pushfl\n popl _end+32\n fxsave _end+48\n fninit\n cld\n popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret\n");
uint32_t target;

__asm__(".globl _i0,_i0_at\n_i0:\n_i0_at:\n movl (%edi),%ecx\n jmp _finish_probe\n"); extern void i0(void); extern char i0_at[];
__asm__(".globl _i1,_i1_at\n_i1:\n_i1_at:\n movl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i1(void); extern char i1_at[];
__asm__(".globl _i2,_i2_at\n_i2:\n_i2_at:\n movl $0x55667788,(%edi)\n jmp _finish_probe\n"); extern void i2(void); extern char i2_at[];
__asm__(".globl _i3,_i3_at\n_i3:\n_i3_at:\n movw (%edi),%cx\n jmp _finish_probe\n"); extern void i3(void); extern char i3_at[];
__asm__(".globl _i4,_i4_at\n_i4:\n_i4_at:\n movw %cx,(%edi)\n jmp _finish_probe\n"); extern void i4(void); extern char i4_at[];
__asm__(".globl _i5,_i5_at\n_i5:\n_i5_at:\n movb (%edi),%ch\n jmp _finish_probe\n"); extern void i5(void); extern char i5_at[];
__asm__(".globl _i6,_i6_at\n_i6:\n_i6_at:\n movb %ch,(%edi)\n jmp _finish_probe\n"); extern void i6(void); extern char i6_at[];
__asm__(".globl _i7,_i7_at\n_i7:\n_i7_at:\n movzwl (%edi),%ecx\n jmp _finish_probe\n"); extern void i7(void); extern char i7_at[];
__asm__(".globl _i8,_i8_at\n_i8:\n_i8_at:\n movsbl (%edi),%ecx\n jmp _finish_probe\n"); extern void i8(void); extern char i8_at[];
__asm__(".globl _i9,_i9_at\n_i9:\n_i9_at:\n addl (%edi),%ecx\n jmp _finish_probe\n"); extern void i9(void); extern char i9_at[];
__asm__(".globl _i10,_i10_at\n_i10:\n_i10_at:\n addl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i10(void); extern char i10_at[];
__asm__(".globl _i11,_i11_at\n_i11:\n_i11_at:\n adcl (%edi),%ecx\n jmp _finish_probe\n"); extern void i11(void); extern char i11_at[];
__asm__(".globl _i12,_i12_at\n_i12:\n_i12_at:\n adcl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i12(void); extern char i12_at[];
__asm__(".globl _i13,_i13_at\n_i13:\n_i13_at:\n adcl $3,(%edi)\n jmp _finish_probe\n"); extern void i13(void); extern char i13_at[];
__asm__(".globl _i14,_i14_at\n_i14:\n_i14_at:\n sbbl (%edi),%ecx\n jmp _finish_probe\n"); extern void i14(void); extern char i14_at[];
__asm__(".globl _i15,_i15_at\n_i15:\n_i15_at:\n sbbl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i15(void); extern char i15_at[];
__asm__(".globl _i16,_i16_at\n_i16:\n_i16_at:\n adcw %cx,(%edi)\n jmp _finish_probe\n"); extern void i16(void); extern char i16_at[];
__asm__(".globl _i17,_i17_at\n_i17:\n_i17_at:\n sbbb %cl,(%edi)\n jmp _finish_probe\n"); extern void i17(void); extern char i17_at[];
__asm__(".globl _i18,_i18_at\n_i18:\n_i18_at:\n subl $5,(%edi)\n jmp _finish_probe\n"); extern void i18(void); extern char i18_at[];
__asm__(".globl _i19,_i19_at\n_i19:\n_i19_at:\n andl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i19(void); extern char i19_at[];
__asm__(".globl _i20,_i20_at\n_i20:\n_i20_at:\n orb $0x81,(%edi)\n jmp _finish_probe\n"); extern void i20(void); extern char i20_at[];
__asm__(".globl _i21,_i21_at\n_i21:\n_i21_at:\n xorl (%edi),%ecx\n jmp _finish_probe\n"); extern void i21(void); extern char i21_at[];
__asm__(".globl _i22,_i22_at\n_i22:\n_i22_at:\n cmpl (%edi),%ecx\n jmp _finish_probe\n"); extern void i22(void); extern char i22_at[];
__asm__(".globl _i23,_i23_at\n_i23:\n_i23_at:\n cmpl $0,(%edi)\n jmp _finish_probe\n"); extern void i23(void); extern char i23_at[];
__asm__(".globl _i24,_i24_at\n_i24:\n_i24_at:\n testl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i24(void); extern char i24_at[];
__asm__(".globl _i25,_i25_at\n_i25:\n_i25_at:\n incl (%edi)\n jmp _finish_probe\n"); extern void i25(void); extern char i25_at[];
__asm__(".globl _i26,_i26_at\n_i26:\n_i26_at:\n decl (%edi)\n jmp _finish_probe\n"); extern void i26(void); extern char i26_at[];
__asm__(".globl _i27,_i27_at\n_i27:\n_i27_at:\n incb (%edi)\n jmp _finish_probe\n"); extern void i27(void); extern char i27_at[];
__asm__(".globl _i28,_i28_at\n_i28:\n_i28_at:\n negl (%edi)\n jmp _finish_probe\n"); extern void i28(void); extern char i28_at[];
__asm__(".globl _i29,_i29_at\n_i29:\n_i29_at:\n notl (%edi)\n jmp _finish_probe\n"); extern void i29(void); extern char i29_at[];
__asm__(".globl _i30,_i30_at\n_i30:\n_i30_at:\n shll $3,(%edi)\n jmp _finish_probe\n"); extern void i30(void); extern char i30_at[];
__asm__(".globl _i31,_i31_at\n_i31:\n_i31_at:\n sarl %cl,(%edi)\n jmp _finish_probe\n"); extern void i31(void); extern char i31_at[];
__asm__(".globl _i32,_i32_at\n_i32:\n_i32_at:\n rcll $1,(%edi)\n jmp _finish_probe\n"); extern void i32(void); extern char i32_at[];
__asm__(".globl _i33,_i33_at\n_i33:\n_i33_at:\n rcrl $2,(%edi)\n jmp _finish_probe\n"); extern void i33(void); extern char i33_at[];
__asm__(".globl _i34,_i34_at\n_i34:\n_i34_at:\n rorw $3,(%edi)\n jmp _finish_probe\n"); extern void i34(void); extern char i34_at[];
__asm__(".globl _i35,_i35_at\n_i35:\n_i35_at:\n shldl $4,%ecx,(%edi)\n jmp _finish_probe\n"); extern void i35(void); extern char i35_at[];
__asm__(".globl _i36,_i36_at\n_i36:\n_i36_at:\n shrdl %cl,%edx,(%edi)\n jmp _finish_probe\n"); extern void i36(void); extern char i36_at[];
__asm__(".globl _i37,_i37_at\n_i37:\n_i37_at:\n imull (%edi),%ecx\n jmp _finish_probe\n"); extern void i37(void); extern char i37_at[];
__asm__(".globl _i38,_i38_at\n_i38:\n_i38_at:\n imull $7,(%edi),%ecx\n jmp _finish_probe\n"); extern void i38(void); extern char i38_at[];
__asm__(".globl _i39,_i39_at\n_i39:\n_i39_at:\n mull (%edi)\n jmp _finish_probe\n"); extern void i39(void); extern char i39_at[];
__asm__(".globl _i40,_i40_at\n_i40:\n_i40_at:\n imull (%edi)\n jmp _finish_probe\n"); extern void i40(void); extern char i40_at[];
__asm__(".globl _i41,_i41_at\n_i41:\n_i41_at:\n xchgl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i41(void); extern char i41_at[];
__asm__(".globl _i42,_i42_at\n_i42:\n_i42_at:\n xchgb %cl,(%edi)\n jmp _finish_probe\n"); extern void i42(void); extern char i42_at[];
__asm__(".globl _i43,_i43_at\n_i43:\n_i43_at:\n lock\n xaddl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i43(void); extern char i43_at[];
__asm__(".globl _i44,_i44_at\n_i44:\n_i44_at:\n xaddl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i44(void); extern char i44_at[];
__asm__(".globl _i45,_i45_at\n_i45:\n_i45_at:\n lock\n cmpxchgl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i45(void); extern char i45_at[];
__asm__(".globl _i46,_i46_at\n_i46:\n_i46_at:\n cmpxchgl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i46(void); extern char i46_at[];
__asm__(".globl _i47,_i47_at\n_i47:\n_i47_at:\n lock\n cmpxchg8b (%edi)\n jmp _finish_probe\n"); extern void i47(void); extern char i47_at[];
__asm__(".globl _i48,_i48_at\n_i48:\n_i48_at:\n lock\n addl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i48(void); extern char i48_at[];
__asm__(".globl _i49,_i49_at\n_i49:\n_i49_at:\n lock\n incl (%edi)\n jmp _finish_probe\n"); extern void i49(void); extern char i49_at[];
__asm__(".globl _i50,_i50_at\n_i50:\n_i50_at:\n lock\n adcl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i50(void); extern char i50_at[];
__asm__(".globl _i51,_i51_at\n_i51:\n_i51_at:\n btl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i51(void); extern char i51_at[];
__asm__(".globl _i52,_i52_at\n_i52:\n_i52_at:\n btsl $5,(%edi)\n jmp _finish_probe\n"); extern void i52(void); extern char i52_at[];
__asm__(".globl _i53,_i53_at\n_i53:\n_i53_at:\n btrl $5,(%edi)\n jmp _finish_probe\n"); extern void i53(void); extern char i53_at[];
__asm__(".globl _i54,_i54_at\n_i54:\n_i54_at:\n bsfl (%edi),%ecx\n jmp _finish_probe\n"); extern void i54(void); extern char i54_at[];
__asm__(".globl _i55,_i55_at\n_i55:\n_i55_at:\n bsrl (%edi),%ecx\n jmp _finish_probe\n"); extern void i55(void); extern char i55_at[];
__asm__(".globl _i56,_i56_at\n_i56:\n_i56_at:\n setc (%edi)\n jmp _finish_probe\n"); extern void i56(void); extern char i56_at[];
__asm__(".globl _i57,_i57_at\n_i57:\n_i57_at:\n cmovel (%edi),%ecx\n jmp _finish_probe\n"); extern void i57(void); extern char i57_at[];
__asm__(".globl _i58,_i58_at\n_i58:\n_i58_at:\n cmovcl (%edi),%ecx\n jmp _finish_probe\n"); extern void i58(void); extern char i58_at[];
__asm__(".globl _i59,_i59_at\n_i59:\n_i59_at:\n pushl (%edi)\n jmp _finish_probe\n"); extern void i59(void); extern char i59_at[];
__asm__(".globl _i60,_i60_at\n_i60:\n_i60_at:\n popl (%edi)\n jmp _finish_probe\n"); extern void i60(void); extern char i60_at[];
__asm__(".globl _i61,_i61_at\n_i61:\n pushl %ecx\n_i61_at:\n popl (%edi)\n jmp _finish_probe\n"); extern void i61(void); extern char i61_at[];
__asm__(".globl _i62,_i62_at\n_i62:\n_i62_at:\n fldl (%edi)\n jmp _finish_probe\n"); extern void i62(void); extern char i62_at[];
__asm__(".globl _i63,_i63_at\n_i63:\n_i63_at:\n flds (%edi)\n jmp _finish_probe\n"); extern void i63(void); extern char i63_at[];
__asm__(".globl _i64,_i64_at\n_i64:\n_i64_at:\n fldt (%edi)\n jmp _finish_probe\n"); extern void i64(void); extern char i64_at[];
__asm__(".globl _i65,_i65_at\n_i65:\n_i65_at:\n fildl (%edi)\n jmp _finish_probe\n"); extern void i65(void); extern char i65_at[];
__asm__(".globl _i66,_i66_at\n_i66:\n_i66_at:\n fildll (%edi)\n jmp _finish_probe\n"); extern void i66(void); extern char i66_at[];
__asm__(".globl _i67,_i67_at\n_i67:\n_i67_at:\n fstl (%edi)\n jmp _finish_probe\n"); extern void i67(void); extern char i67_at[];
__asm__(".globl _i68,_i68_at\n_i68:\n_i68_at:\n fstpl (%edi)\n jmp _finish_probe\n"); extern void i68(void); extern char i68_at[];
__asm__(".globl _i69,_i69_at\n_i69:\n_i69_at:\n fstps (%edi)\n jmp _finish_probe\n"); extern void i69(void); extern char i69_at[];
__asm__(".globl _i70,_i70_at\n_i70:\n_i70_at:\n fstpt (%edi)\n jmp _finish_probe\n"); extern void i70(void); extern char i70_at[];
__asm__(".globl _i71,_i71_at\n_i71:\n_i71_at:\n fistpl (%edi)\n jmp _finish_probe\n"); extern void i71(void); extern char i71_at[];
__asm__(".globl _i72,_i72_at\n_i72:\n_i72_at:\n fistl (%edi)\n jmp _finish_probe\n"); extern void i72(void); extern char i72_at[];
__asm__(".globl _i73,_i73_at\n_i73:\n_i73_at:\n fistpll (%edi)\n jmp _finish_probe\n"); extern void i73(void); extern char i73_at[];
__asm__(".globl _i74,_i74_at\n_i74:\n_i74_at:\n faddl (%edi)\n jmp _finish_probe\n"); extern void i74(void); extern char i74_at[];
__asm__(".globl _i75,_i75_at\n_i75:\n_i75_at:\n fmuls (%edi)\n jmp _finish_probe\n"); extern void i75(void); extern char i75_at[];
__asm__(".globl _i76,_i76_at\n_i76:\n_i76_at:\n fdivrl (%edi)\n jmp _finish_probe\n"); extern void i76(void); extern char i76_at[];
__asm__(".globl _i77,_i77_at\n_i77:\n_i77_at:\n fcoml (%edi)\n jmp _finish_probe\n"); extern void i77(void); extern char i77_at[];
__asm__(".globl _i78,_i78_at\n_i78:\n_i78_at:\n fcomps (%edi)\n jmp _finish_probe\n"); extern void i78(void); extern char i78_at[];
__asm__(".globl _i79,_i79_at\n_i79:\n_i79_at:\n fiaddl (%edi)\n jmp _finish_probe\n"); extern void i79(void); extern char i79_at[];
__asm__(".globl _i80,_i80_at\n_i80:\n_i80_at:\n fldcw (%edi)\n jmp _finish_probe\n"); extern void i80(void); extern char i80_at[];
__asm__(".globl _i81,_i81_at\n_i81:\n_i81_at:\n fnstcw (%edi)\n jmp _finish_probe\n"); extern void i81(void); extern char i81_at[];
__asm__(".globl _i82,_i82_at\n_i82:\n_i82_at:\n fnstsw (%edi)\n jmp _finish_probe\n"); extern void i82(void); extern char i82_at[];
__asm__(".globl _i83,_i83_at\n_i83:\n_i83_at:\n movss (%edi),%xmm1\n jmp _finish_probe\n"); extern void i83(void); extern char i83_at[];
__asm__(".globl _i84,_i84_at\n_i84:\n_i84_at:\n movss %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i84(void); extern char i84_at[];
__asm__(".globl _i85,_i85_at\n_i85:\n_i85_at:\n movsd (%edi),%xmm1\n jmp _finish_probe\n"); extern void i85(void); extern char i85_at[];
__asm__(".globl _i86,_i86_at\n_i86:\n_i86_at:\n movsd %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i86(void); extern char i86_at[];
__asm__(".globl _i87,_i87_at\n_i87:\n_i87_at:\n movups (%edi),%xmm1\n jmp _finish_probe\n"); extern void i87(void); extern char i87_at[];
__asm__(".globl _i88,_i88_at\n_i88:\n_i88_at:\n movups %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i88(void); extern char i88_at[];
__asm__(".globl _i89,_i89_at\n_i89:\n_i89_at:\n movaps (%edi),%xmm1\n jmp _finish_probe\n"); extern void i89(void); extern char i89_at[];
__asm__(".globl _i90,_i90_at\n_i90:\n_i90_at:\n movaps %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i90(void); extern char i90_at[];
__asm__(".globl _i91,_i91_at\n_i91:\n_i91_at:\n movdqa (%edi),%xmm1\n jmp _finish_probe\n"); extern void i91(void); extern char i91_at[];
__asm__(".globl _i92,_i92_at\n_i92:\n_i92_at:\n movdqu %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i92(void); extern char i92_at[];
__asm__(".globl _i93,_i93_at\n_i93:\n_i93_at:\n movlps (%edi),%xmm1\n jmp _finish_probe\n"); extern void i93(void); extern char i93_at[];
__asm__(".globl _i94,_i94_at\n_i94:\n_i94_at:\n movhps (%edi),%xmm1\n jmp _finish_probe\n"); extern void i94(void); extern char i94_at[];
__asm__(".globl _i95,_i95_at\n_i95:\n_i95_at:\n movhps %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i95(void); extern char i95_at[];
__asm__(".globl _i96,_i96_at\n_i96:\n_i96_at:\n movd (%edi),%xmm1\n jmp _finish_probe\n"); extern void i96(void); extern char i96_at[];
__asm__(".globl _i97,_i97_at\n_i97:\n_i97_at:\n movd %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i97(void); extern char i97_at[];
__asm__(".globl _i98,_i98_at\n_i98:\n_i98_at:\n movq (%edi),%xmm1\n jmp _finish_probe\n"); extern void i98(void); extern char i98_at[];
__asm__(".globl _i99,_i99_at\n_i99:\n_i99_at:\n movq %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i99(void); extern char i99_at[];
__asm__(".globl _i100,_i100_at\n_i100:\n_i100_at:\n addss (%edi),%xmm1\n jmp _finish_probe\n"); extern void i100(void); extern char i100_at[];
__asm__(".globl _i101,_i101_at\n_i101:\n_i101_at:\n addps (%edi),%xmm1\n jmp _finish_probe\n"); extern void i101(void); extern char i101_at[];
__asm__(".globl _i102,_i102_at\n_i102:\n_i102_at:\n mulsd (%edi),%xmm1\n jmp _finish_probe\n"); extern void i102(void); extern char i102_at[];
__asm__(".globl _i103,_i103_at\n_i103:\n_i103_at:\n paddd (%edi),%xmm1\n jmp _finish_probe\n"); extern void i103(void); extern char i103_at[];
__asm__(".globl _i104,_i104_at\n_i104:\n_i104_at:\n pshufd $27,(%edi),%xmm1\n jmp _finish_probe\n"); extern void i104(void); extern char i104_at[];
__asm__(".globl _i105,_i105_at\n_i105:\n_i105_at:\n cvtsi2ss (%edi),%xmm1\n jmp _finish_probe\n"); extern void i105(void); extern char i105_at[];
__asm__(".globl _i106,_i106_at\n_i106:\n_i106_at:\n cvttss2si (%edi),%ecx\n jmp _finish_probe\n"); extern void i106(void); extern char i106_at[];
__asm__(".globl _i107,_i107_at\n_i107:\n_i107_at:\n cvtps2pd (%edi),%xmm1\n jmp _finish_probe\n"); extern void i107(void); extern char i107_at[];
__asm__(".globl _i108,_i108_at\n_i108:\n_i108_at:\n comiss (%edi),%xmm1\n jmp _finish_probe\n"); extern void i108(void); extern char i108_at[];
__asm__(".globl _i109,_i109_at\n_i109:\n_i109_at:\n ucomisd (%edi),%xmm1\n jmp _finish_probe\n"); extern void i109(void); extern char i109_at[];
__asm__(".globl _i110,_i110_at\n_i110:\n_i110_at:\n sqrtss (%edi),%xmm1\n jmp _finish_probe\n"); extern void i110(void); extern char i110_at[];
__asm__(".globl _i111,_i111_at\n_i111:\n_i111_at:\n movntps %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i111(void); extern char i111_at[];
__asm__(".globl _i112,_i112_at\n_i112:\n_i112_at:\n movq (%edi),%mm1\n jmp _finish_probe\n"); extern void i112(void); extern char i112_at[];
__asm__(".globl _i113,_i113_at\n_i113:\n_i113_at:\n movq %mm1,(%edi)\n jmp _finish_probe\n"); extern void i113(void); extern char i113_at[];
__asm__(".globl _i114,_i114_at\n_i114:\n_i114_at:\n paddd (%edi),%mm1\n jmp _finish_probe\n"); extern void i114(void); extern char i114_at[];
__asm__(".globl _i115,_i115_at\n_i115:\n_i115_at:\n ldmxcsr (%edi)\n jmp _finish_probe\n"); extern void i115(void); extern char i115_at[];
__asm__(".globl _i116,_i116_at\n_i116:\n_i116_at:\n stmxcsr (%edi)\n jmp _finish_probe\n"); extern void i116(void); extern char i116_at[];
__asm__(".globl _i117,_i117_at\n_i117:\n_i117_at:\n stosl\n jmp _finish_probe\n"); extern void i117(void); extern char i117_at[];
__asm__(".globl _i118,_i118_at\n_i118:\n_i118_at:\n stosb\n jmp _finish_probe\n"); extern void i118(void); extern char i118_at[];
__asm__(".globl _i119,_i119_at\n_i119:\n cld\n xchgl %esi,%edi\n_i119_at:\n lodsl\n jmp _finish_probe\n"); extern void i119(void); extern char i119_at[];
__asm__(".globl _i120,_i120_at\n_i120:\n_i120_at:\n scasl\n jmp _finish_probe\n"); extern void i120(void); extern char i120_at[];
__asm__(".globl _i121,_i121_at\n_i121:\n_i121_at:\n movsl\n jmp _finish_probe\n"); extern void i121(void); extern char i121_at[];
__asm__(".globl _i122,_i122_at\n_i122:\n_i122_at:\n xlatb\n jmp _finish_probe\n"); extern void i122(void); extern char i122_at[];
__asm__(".globl _i123,_i123_at\n_i123:\n cld\n_i123_at:\n rep\n stosl\n jmp _finish_probe\n"); extern void i123(void); extern char i123_at[];
__asm__(".globl _i124,_i124_at\n_i124:\n cld\n movl $5,%ecx\n_i124_at:\n rep\n movsl\n jmp _finish_probe\n"); extern void i124(void); extern char i124_at[];
__asm__(".globl _i125,_i125_at\n_i125:\n cld\n movl $5,%ecx\n_i125_at:\n repne\n scasb\n jmp _finish_probe\n"); extern void i125(void); extern char i125_at[];
__asm__(".globl _i126,_i126_at\n_i126:\n cld\n movl $5,%ecx\n_i126_at:\n repe\n cmpsb\n jmp _finish_probe\n"); extern void i126(void); extern char i126_at[];
__asm__(".globl _i127,_i127_at\n_i127:\n_i127_at:\n leave\n jmp _finish_probe\n"); extern void i127(void); extern char i127_at[];
__asm__(".globl _i128,_i128_at\n_i128:\n_i128_at:\n call *4(%edi)\n jmp _finish_probe\n"); extern void i128(void); extern char i128_at[];
__asm__(".globl _i129,_i129_at\n_i129:\n_i129_at:\n jmp *4(%edi)\n jmp _finish_probe\n"); extern void i129(void); extern char i129_at[];
__asm__(".globl _i130,_i130_at\n_i130:\n_i130_at:\n popl %ecx\n jmp _finish_probe\n"); extern void i130(void); extern char i130_at[];
__asm__(".globl _i131,_i131_at\n_i131:\n popl %ecx\n_i131_at:\n popl %edx\n jmp _finish_probe\n"); extern void i131(void); extern char i131_at[];
__asm__(".globl _i132,_i132_at\n_i132:\n_i132_at:\n popw %cx\n jmp _finish_probe\n"); extern void i132(void); extern char i132_at[];
__asm__(".globl _i133,_i133_at\n_i133:\n_i133_at:\n popal\n jmp _finish_probe\n"); extern void i133(void); extern char i133_at[];
__asm__(".globl _i134,_i134_at\n_i134:\n_i134_at:\n popfl\n jmp _finish_probe\n"); extern void i134(void); extern char i134_at[];
__asm__(".globl _i135,_i135_at\n_i135:\n_i135_at:\n pushl %ecx\n jmp _finish_probe\n"); extern void i135(void); extern char i135_at[];
__asm__(".globl _i136,_i136_at\n_i136:\n pushl %ecx\n pushl %edx\n_i136_at:\n pushl %ebx\n jmp _finish_probe\n"); extern void i136(void); extern char i136_at[];
__asm__(".globl _i137,_i137_at\n_i137:\n_i137_at:\n pushw %cx\n jmp _finish_probe\n"); extern void i137(void); extern char i137_at[];
__asm__(".globl _i138,_i138_at\n_i138:\n_i138_at:\n pushl $5\n jmp _finish_probe\n"); extern void i138(void); extern char i138_at[];
__asm__(".globl _i139,_i139_at\n_i139:\n_i139_at:\n pushal\n jmp _finish_probe\n"); extern void i139(void); extern char i139_at[];
__asm__(".globl _i140,_i140_at\n_i140:\n_i140_at:\n pushfl\n jmp _finish_probe\n"); extern void i140(void); extern char i140_at[];
__asm__(".globl _i141,_i141_at\n_i141:\n_i141_at:\n pushl (%esi)\n jmp _finish_probe\n"); extern void i141(void); extern char i141_at[];
__asm__(".globl _i142,_i142_at\n_i142:\n_i142_at:\n popl (%esi)\n jmp _finish_probe\n"); extern void i142(void); extern char i142_at[];
__asm__(".globl _i143,_i143_at\n_i143:\n call 1f\n_i143_at:\n 1: nop\n jmp _finish_probe\n"); extern void i143(void); extern char i143_at[];
__asm__(".globl _i144,_i144_at\n_i144:\n_i144_at:\n ret\n jmp _finish_probe\n"); extern void i144(void); extern char i144_at[];
__asm__(".globl _i145,_i145_at\n_i145:\n_i145_at:\n ret $8\n jmp _finish_probe\n"); extern void i145(void); extern char i145_at[];
__asm__(".globl _i146,_i146_at\n_i146:\n_i146_at:\n leave\n jmp _finish_probe\n"); extern void i146(void); extern char i146_at[];
__asm__(".globl _i147,_i147_at\n_i147:\n_i147_at:\n enter $16,$0\n jmp _finish_probe\n"); extern void i147(void); extern char i147_at[];
__asm__(".globl _i148,_i148_at\n_i148:\n_i148_at:\n movl 4(%esp),%ecx\n jmp _finish_probe\n"); extern void i148(void); extern char i148_at[];
__asm__(".globl _i149,_i149_at\n_i149:\n_i149_at:\n addl $4,(%esp)\n jmp _finish_probe\n"); extern void i149(void); extern char i149_at[];
__asm__(".globl _i150,_i150_at\n_i150:\n_i150_at:\n movl (%edi),%ecx\n jmp _finish_probe\n"); extern void i150(void); extern char i150_at[];
__asm__(".globl _i151,_i151_at\n_i151:\n_i151_at:\n movl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i151(void); extern char i151_at[];
__asm__(".globl _i152,_i152_at\n_i152:\n_i152_at:\n movw 1(%edi),%cx\n jmp _finish_probe\n"); extern void i152(void); extern char i152_at[];
__asm__(".globl _i153,_i153_at\n_i153:\n_i153_at:\n addl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i153(void); extern char i153_at[];
__asm__(".globl _i154,_i154_at\n_i154:\n_i154_at:\n adcl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i154(void); extern char i154_at[];
__asm__(".globl _i155,_i155_at\n_i155:\n_i155_at:\n movsd (%edi),%xmm1\n jmp _finish_probe\n"); extern void i155(void); extern char i155_at[];
__asm__(".globl _i156,_i156_at\n_i156:\n_i156_at:\n movups (%edi),%xmm1\n jmp _finish_probe\n"); extern void i156(void); extern char i156_at[];
__asm__(".globl _i157,_i157_at\n_i157:\n_i157_at:\n movups %xmm1,(%edi)\n jmp _finish_probe\n"); extern void i157(void); extern char i157_at[];
__asm__(".globl _i158,_i158_at\n_i158:\n_i158_at:\n fldl (%edi)\n jmp _finish_probe\n"); extern void i158(void); extern char i158_at[];
__asm__(".globl _i159,_i159_at\n_i159:\n_i159_at:\n fldt (%edi)\n jmp _finish_probe\n"); extern void i159(void); extern char i159_at[];
__asm__(".globl _i160,_i160_at\n_i160:\n_i160_at:\n fstpt (%edi)\n jmp _finish_probe\n"); extern void i160(void); extern char i160_at[];
__asm__(".globl _i161,_i161_at\n_i161:\n_i161_at:\n cmpxchg8b (%edi)\n jmp _finish_probe\n"); extern void i161(void); extern char i161_at[];
__asm__(".globl _i162,_i162_at\n_i162:\n_i162_at:\n lock\n xaddl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i162(void); extern char i162_at[];
__asm__(".globl _i163,_i163_at\n_i163:\n_i163_at:\n xchgl %ecx,(%edi)\n jmp _finish_probe\n"); extern void i163(void); extern char i163_at[];
__asm__(".globl _i164,_i164_at\n_i164:\n cld\n_i164_at:\n rep\n stosl\n jmp _finish_probe\n"); extern void i164(void); extern char i164_at[];
__asm__(".globl _i165,_i165_at\n_i165:\n cld\n_i165_at:\n rep\n stosb\n jmp _finish_probe\n"); extern void i165(void); extern char i165_at[];
__asm__(".globl _i166,_i166_at\n_i166:\n cld\n_i166_at:\n rep\n movsl\n jmp _finish_probe\n"); extern void i166(void); extern char i166_at[];
__asm__(".globl _i167,_i167_at\n_i167:\n cld\n_i167_at:\n repe\n cmpsb\n jmp _finish_probe\n"); extern void i167(void); extern char i167_at[];
__asm__(".globl _i168,_i168_at\n_i168:\n cld\n_i168_at:\n repne\n scasb\n jmp _finish_probe\n"); extern void i168(void); extern char i168_at[];
__asm__(".globl _i169,_i169_at\n_i169:\n std\n_i169_at:\n rep\n stosb\n jmp _finish_probe\n"); extern void i169(void); extern char i169_at[];
__asm__(".globl _i170,_i170_at\n_i170:\n cld\n xchgl %esi,%edi\n_i170_at:\n rep\n movsb\n jmp _finish_probe\n"); extern void i170(void); extern char i170_at[];

static const struct probe {
    const char *text;
    void (*code)(void);
    char *at;
    int kind;
} probes[] = {
    {"movl (%edi),%ecx", i0, i0_at, 0},
    {"movl %ecx,(%edi)", i1, i1_at, 0},
    {"movl $0x55667788,(%edi)", i2, i2_at, 0},
    {"movw (%edi),%cx", i3, i3_at, 0},
    {"movw %cx,(%edi)", i4, i4_at, 0},
    {"movb (%edi),%ch", i5, i5_at, 0},
    {"movb %ch,(%edi)", i6, i6_at, 0},
    {"movzwl (%edi),%ecx", i7, i7_at, 0},
    {"movsbl (%edi),%ecx", i8, i8_at, 0},
    {"addl (%edi),%ecx", i9, i9_at, 0},
    {"addl %ecx,(%edi)", i10, i10_at, 0},
    {"adcl (%edi),%ecx", i11, i11_at, 0},
    {"adcl %ecx,(%edi)", i12, i12_at, 0},
    {"adcl $3,(%edi)", i13, i13_at, 0},
    {"sbbl (%edi),%ecx", i14, i14_at, 0},
    {"sbbl %ecx,(%edi)", i15, i15_at, 0},
    {"adcw %cx,(%edi)", i16, i16_at, 0},
    {"sbbb %cl,(%edi)", i17, i17_at, 0},
    {"subl $5,(%edi)", i18, i18_at, 0},
    {"andl %ecx,(%edi)", i19, i19_at, 0},
    {"orb $0x81,(%edi)", i20, i20_at, 0},
    {"xorl (%edi),%ecx", i21, i21_at, 0},
    {"cmpl (%edi),%ecx", i22, i22_at, 0},
    {"cmpl $0,(%edi)", i23, i23_at, 0},
    {"testl %ecx,(%edi)", i24, i24_at, 0},
    {"incl (%edi)", i25, i25_at, 0},
    {"decl (%edi)", i26, i26_at, 0},
    {"incb (%edi)", i27, i27_at, 0},
    {"negl (%edi)", i28, i28_at, 0},
    {"notl (%edi)", i29, i29_at, 0},
    {"shll $3,(%edi)", i30, i30_at, 0},
    {"sarl %cl,(%edi)", i31, i31_at, 0},
    {"rcll $1,(%edi)", i32, i32_at, 0},
    {"rcrl $2,(%edi)", i33, i33_at, 0},
    {"rorw $3,(%edi)", i34, i34_at, 0},
    {"shldl $4,%ecx,(%edi)", i35, i35_at, 0},
    {"shrdl %cl,%edx,(%edi)", i36, i36_at, 0},
    {"imull (%edi),%ecx", i37, i37_at, 0},
    {"imull $7,(%edi),%ecx", i38, i38_at, 0},
    {"mull (%edi)", i39, i39_at, 0},
    {"imull (%edi)", i40, i40_at, 0},
    {"xchgl %ecx,(%edi)", i41, i41_at, 0},
    {"xchgb %cl,(%edi)", i42, i42_at, 0},
    {"lock; xaddl %ecx,(%edi)", i43, i43_at, 0},
    {"xaddl %ecx,(%edi)", i44, i44_at, 0},
    {"lock; cmpxchgl %ecx,(%edi)", i45, i45_at, 0},
    {"cmpxchgl %ecx,(%edi)", i46, i46_at, 0},
    {"lock; cmpxchg8b (%edi)", i47, i47_at, 0},
    {"lock; addl %ecx,(%edi)", i48, i48_at, 0},
    {"lock; incl (%edi)", i49, i49_at, 0},
    {"lock; adcl %ecx,(%edi)", i50, i50_at, 0},
    {"btl %ecx,(%edi)", i51, i51_at, 0},
    {"btsl $5,(%edi)", i52, i52_at, 0},
    {"btrl $5,(%edi)", i53, i53_at, 0},
    {"bsfl (%edi),%ecx", i54, i54_at, 0},
    {"bsrl (%edi),%ecx", i55, i55_at, 0},
    {"setc (%edi)", i56, i56_at, 0},
    {"cmovel (%edi),%ecx", i57, i57_at, 0},
    {"cmovcl (%edi),%ecx", i58, i58_at, 0},
    {"pushl (%edi)", i59, i59_at, 0},
    {"popl (%edi)", i60, i60_at, 0},
    {"pushl %ecx; popl (%edi)", i61, i61_at, 0},
    {"fldl (%edi)", i62, i62_at, 0},
    {"flds (%edi)", i63, i63_at, 0},
    {"fldt (%edi)", i64, i64_at, 0},
    {"fildl (%edi)", i65, i65_at, 0},
    {"fildll (%edi)", i66, i66_at, 0},
    {"fstl (%edi)", i67, i67_at, 0},
    {"fstpl (%edi)", i68, i68_at, 0},
    {"fstps (%edi)", i69, i69_at, 0},
    {"fstpt (%edi)", i70, i70_at, 0},
    {"fistpl (%edi)", i71, i71_at, 0},
    {"fistl (%edi)", i72, i72_at, 0},
    {"fistpll (%edi)", i73, i73_at, 0},
    {"faddl (%edi)", i74, i74_at, 0},
    {"fmuls (%edi)", i75, i75_at, 0},
    {"fdivrl (%edi)", i76, i76_at, 0},
    {"fcoml (%edi)", i77, i77_at, 0},
    {"fcomps (%edi)", i78, i78_at, 0},
    {"fiaddl (%edi)", i79, i79_at, 0},
    {"fldcw (%edi)", i80, i80_at, 0},
    {"fnstcw (%edi)", i81, i81_at, 0},
    {"fnstsw (%edi)", i82, i82_at, 0},
    {"movss (%edi),%xmm1", i83, i83_at, 0},
    {"movss %xmm1,(%edi)", i84, i84_at, 0},
    {"movsd (%edi),%xmm1", i85, i85_at, 0},
    {"movsd %xmm1,(%edi)", i86, i86_at, 0},
    {"movups (%edi),%xmm1", i87, i87_at, 0},
    {"movups %xmm1,(%edi)", i88, i88_at, 0},
    {"movaps (%edi),%xmm1", i89, i89_at, 0},
    {"movaps %xmm1,(%edi)", i90, i90_at, 0},
    {"movdqa (%edi),%xmm1", i91, i91_at, 0},
    {"movdqu %xmm1,(%edi)", i92, i92_at, 0},
    {"movlps (%edi),%xmm1", i93, i93_at, 0},
    {"movhps (%edi),%xmm1", i94, i94_at, 0},
    {"movhps %xmm1,(%edi)", i95, i95_at, 0},
    {"movd (%edi),%xmm1", i96, i96_at, 0},
    {"movd %xmm1,(%edi)", i97, i97_at, 0},
    {"movq (%edi),%xmm1", i98, i98_at, 0},
    {"movq %xmm1,(%edi)", i99, i99_at, 0},
    {"addss (%edi),%xmm1", i100, i100_at, 0},
    {"addps (%edi),%xmm1", i101, i101_at, 0},
    {"mulsd (%edi),%xmm1", i102, i102_at, 0},
    {"paddd (%edi),%xmm1", i103, i103_at, 0},
    {"pshufd $27,(%edi),%xmm1", i104, i104_at, 0},
    {"cvtsi2ss (%edi),%xmm1", i105, i105_at, 0},
    {"cvttss2si (%edi),%ecx", i106, i106_at, 0},
    {"cvtps2pd (%edi),%xmm1", i107, i107_at, 0},
    {"comiss (%edi),%xmm1", i108, i108_at, 0},
    {"ucomisd (%edi),%xmm1", i109, i109_at, 0},
    {"sqrtss (%edi),%xmm1", i110, i110_at, 0},
    {"movntps %xmm1,(%edi)", i111, i111_at, 0},
    {"movq (%edi),%mm1", i112, i112_at, 0},
    {"movq %mm1,(%edi)", i113, i113_at, 0},
    {"paddd (%edi),%mm1", i114, i114_at, 0},
    {"ldmxcsr (%edi)", i115, i115_at, 0},
    {"stmxcsr (%edi)", i116, i116_at, 0},
    {"stosl", i117, i117_at, 0},
    {"stosb", i118, i118_at, 0},
    {"cld; xchgl %esi,%edi; lodsl", i119, i119_at, 0},
    {"scasl", i120, i120_at, 0},
    {"movsl", i121, i121_at, 0},
    {"xlatb", i122, i122_at, 0},
    {"cld; rep; stosl", i123, i123_at, 0},
    {"cld; movl $5,%ecx; rep; movsl", i124, i124_at, 0},
    {"cld; movl $5,%ecx; repne; scasb", i125, i125_at, 0},
    {"cld; movl $5,%ecx; repe; cmpsb", i126, i126_at, 0},
    {"leave", i127, i127_at, 0},
    {"call *4(%edi)", i128, i128_at, 0},
    {"jmp *4(%edi)", i129, i129_at, 0},
    {"popl %ecx", i130, i130_at, 1},
    {"popl %ecx; popl %edx", i131, i131_at, 1},
    {"popw %cx", i132, i132_at, 1},
    {"popal", i133, i133_at, 1},
    {"popfl", i134, i134_at, 1},
    {"pushl %ecx", i135, i135_at, 1},
    {"pushl %ecx; pushl %edx; pushl %ebx", i136, i136_at, 1},
    {"pushw %cx", i137, i137_at, 1},
    {"pushl $5", i138, i138_at, 1},
    {"pushal", i139, i139_at, 1},
    {"pushfl", i140, i140_at, 1},
    {"pushl (%esi)", i141, i141_at, 1},
    {"popl (%esi)", i142, i142_at, 1},
    {"call 1f; 1: nop", i143, i143_at, 1},
    {"ret", i144, i144_at, 1},
    {"ret $8", i145, i145_at, 1},
    {"leave", i146, i146_at, 1},
    {"enter $16,$0", i147, i147_at, 1},
    {"movl 4(%esp),%ecx", i148, i148_at, 1},
    {"addl $4,(%esp)", i149, i149_at, 1},
    {"movl (%edi),%ecx", i150, i150_at, 2},
    {"movl %ecx,(%edi)", i151, i151_at, 2},
    {"movw 1(%edi),%cx", i152, i152_at, 2},
    {"addl %ecx,(%edi)", i153, i153_at, 2},
    {"adcl %ecx,(%edi)", i154, i154_at, 2},
    {"movsd (%edi),%xmm1", i155, i155_at, 2},
    {"movups (%edi),%xmm1", i156, i156_at, 2},
    {"movups %xmm1,(%edi)", i157, i157_at, 2},
    {"fldl (%edi)", i158, i158_at, 2},
    {"fldt (%edi)", i159, i159_at, 2},
    {"fstpt (%edi)", i160, i160_at, 2},
    {"cmpxchg8b (%edi)", i161, i161_at, 2},
    {"lock; xaddl %ecx,(%edi)", i162, i162_at, 2},
    {"xchgl %ecx,(%edi)", i163, i163_at, 2},
    {"cld; rep; stosl", i164, i164_at, 2},
    {"cld; rep; stosb", i165, i165_at, 2},
    {"cld; rep; movsl", i166, i166_at, 2},
    {"cld; repe; cmpsb", i167, i167_at, 2},
    {"cld; repne; scasb", i168, i168_at, 2},
    {"std; rep; stosb", i169, i169_at, 2},
    {"cld; xchgl %esi,%edi; rep; movsb", i170, i170_at, 2},
};

enum { NORMAL, STACK, EDGE };
enum { SIDE = 0x4000, WINDOW = 64 };
static uint8_t *page, *source, *closed;
static const struct probe *now;
static int faults, wrong;
static const char *const names[8] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};

static void on_fault(int sig, siginfo_t *info, void *context)
{
    ucontext_t *u = context;
    _STRUCT_X86_THREAD_STATE32 *s = &u->uc_mcontext->__ss;
    uint32_t r[8] = {s->__eax, s->__ecx, s->__edx, s->__ebx, s->__esp, s->__ebp, s->__esi, s->__edi};
    if (++faults > 3) _exit(3);
    printf("%-28s signal %d error %x at %d", now->text, sig, u->uc_mcontext->__es.__err, (int)(s->__eip - (uint32_t)now->at));
    if (u->uc_mcontext->__es.__trapno == 14) printf(" address %x", (uint32_t)info->si_addr - (uint32_t)page);
    for (int k = 0; k < 8; ++k)
        if (r[k] != start.r[k]) printf(" %s %x", names[k], r[k] - start.r[k]);
    if (((s->__eflags ^ start.flags) & 0x8d5) != 0) printf(" flags %x", s->__eflags & 0x8d5);
    const uint8_t *fx = (const uint8_t *)&u->uc_mcontext->__fs.__fpu_fcw;
    if (memcmp(fx, start.fx, 5)) printf(" x87 %x %x %x", *(const uint16_t *)fx, *(const uint16_t *)(fx + 2), fx[4]);
    if (memcmp(fx + 24, start.fx + 24, 4)) printf(" mxcsr");
    for (int k = 0; k < 8; ++k)
        if (memcmp(fx + 32 + 16 * k, start.fx + 32 + 16 * k, 10)) printf(" st%d", k);
    if (memcmp(fx + 160, start.fx + 160, 128)) printf(" xmm");
    printf("\n");
    fflush(stdout);
    mprotect(closed, SIDE, PROT_READ | PROT_WRITE);
}

static void fill(const struct probe *p, uint32_t at)
{
    mprotect(closed, SIDE, PROT_READ | PROT_WRITE);
    for (int k = -WINDOW; k < WINDOW; ++k) page[(int)at + k] = source[k] = (uint8_t)(k * 37 + 60);
    page[at] = source[0] = 0x60;
    static const uint8_t one[10] = {0, 0, 0, 0, 0, 0, 0, 0x80, 0xff, 0x3f};
    if (strstr(p->text, "fldt")) memcpy(page + at, one, 10);
    if (strstr(p->text, "ldmxcsr")) *(uint32_t *)(page + at) = 0x1f80;
    if (strstr(p->text, "fldcw")) *(uint16_t *)(page + at) = 0x27f;
    if (strstr(p->text, "popfl")) *(uint32_t *)(page + at) = 0x247;
    if (strstr(p->text, "ret")) *(void **)(page + at) = finish_probe;
    if (strstr(p->text, "*4(")) *(void **)(page + at + 4) = finish_probe;
}

static void one(const struct probe *p, uint32_t at)
{
    uint32_t there = (uint32_t)page + at, stack = p->kind == STACK ? there : (uint32_t)source + 0x2000;
    now = p;
    closed = p->kind == EDGE ? page + SIDE : page;
    memset(&start, 0, sizeof(start));
    memset(&end, 0, sizeof(end));
    uint32_t r[8] = {strstr(p->text, "xlat") ? 0x10 : 0x01020304, 9, 0x21222324, there, stack, 0x51525354, (uint32_t)source, there};
    if (strstr(p->text, "leave")) r[5] = there;
    if (p->kind == STACK && r[5] == there) r[4] = there - 16;
    memcpy(start.r, r, sizeof(r));
    start.flags = 0x203;
    __asm__ volatile("fninit; fld1; fldpi; fxsave %0; fninit" : "=m"(start.fx));
    float x[32];
    for (int k = 0; k < 32; ++k) x[k] = (float)(k + 1) * 1.25f;
    memcpy(start.fx + 160, x, sizeof(x));
    if (strstr(p->text, "mm") && !strstr(p->text, "xmm")) memset(start.fx + 2, 0, 3);
    fill(p, at);
    run_probe(p->code);
    good = end;
    uint8_t kept[2][2 * WINDOW], stack_word[4];
    memcpy(kept[0], page + at - WINDOW, 2 * WINDOW);
    memcpy(kept[1], source - WINDOW, 2 * WINDOW);
    memcpy(stack_word, (void *)(good.r[4]), 4);
    fill(p, at);
    faults = 0;
    mprotect(closed, SIDE, PROT_NONE);
    run_probe(p->code);
    mprotect(closed, SIDE, PROT_READ | PROT_WRITE);
    int same = !memcmp(end.r, good.r, 32) && !((end.flags ^ good.flags) & 0x8d5) && !memcmp(end.fx, good.fx, 5) && !memcmp(end.fx + 24, good.fx + 24, 264);
    int memory = !memcmp(kept[0], page + at - WINDOW, 2 * WINDOW) && !memcmp(kept[1], source - WINDOW, 2 * WINDOW) &&
                 !memcmp(stack_word, (void *)(end.r[4]), 4);
    if (!same || !memory) {
        ++wrong;
        printf("  ends differently: %s%s", same ? "" : "registers", memory ? "" : " memory");
        for (int k = 0; k < 8; ++k)
            if (end.r[k] != good.r[k]) printf(" %s %x", names[k], end.r[k] - good.r[k]);
        printf(" flags %x %x\n", end.flags & 0x8d5, good.flags & 0x8d5);
    }
    if (!faults) printf("%-28s no fault\n", p->text);
}

int main(void)
{
    page = mmap(NULL, 0x20000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    page += -(uint32_t)page & (SIDE - 1);
    source = page + 0x10400;
    static uint8_t other[0x8000];
    stack_t alternate = {.ss_sp = other, .ss_size = sizeof(other)};
    sigaltstack(&alternate, NULL);
    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = on_fault;
    a.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGSEGV, &a, NULL);
    sigaction(SIGBUS, &a, NULL);
    const char *left_out = getenv("LEFT_OUT_AT_EDGES");
    for (int round = 0; round < 3; ++round)
        for (unsigned k = 0; k < sizeof(probes) / sizeof(*probes); ++k) {
            const struct probe *p = &probes[k];
            if (p->kind == EDGE && left_out && strstr(p->text, left_out)) continue;
            if (p->kind == NORMAL) one(p, 128);
            else if (p->kind == STACK) one(p, 0x2000);
            else if (strstr(p->text, "std")) one(p, 2 * SIDE + 5);
            else one(p, SIDE - 2), one(p, SIDE - 8);
        }
    printf("%d wrong\n", wrong);
    return 0;
}
