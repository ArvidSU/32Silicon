// Two calls newer than 10.7, apart from mach_arch so that program runs there.
#include <mach-o/arch.h>
#include <mach-o/fat.h>
#include <stdio.h>

int main(void)
{
    struct fat_arch_64 archs[] = {
        {CPU_TYPE_POWERPC, CPU_SUBTYPE_POWERPC_ALL, 4096, 100, 12, 0},
        {CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, 8192, 200, 12, 0},
    };
    struct fat_arch_64 *best = NXFindBestFatArch_64(CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, archs, 2);
    if (best >= archs && best < archs + 2) printf("best 64 %ld offset %llu\n", (long)(best - archs), best->offset);
    NXFreeArchInfo(NXGetArchInfoFromName("ppc"));
    return 0;
}
