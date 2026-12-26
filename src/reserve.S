#if defined(__x86_64__)
.macro s32_reserve_mib
.zerofill __LEGACY,__reserve,_s32_low_reservation_\@,1048576,12
.endm

.globl _s32_low_reservation
.zerofill __LEGACY,__reserve,_s32_low_reservation,1048576,12
.rept 4094
s32_reserve_mib
.endr
.zerofill __LEGACY,__reserve,_s32_low_reservation_tail,1044480,12
#endif
