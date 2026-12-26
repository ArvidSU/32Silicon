#include <mach-o/arch.h>
#include <mach-o/fat.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const NXArchInfo *local = NXGetLocalArchInfo();
    printf("local %s %d %d order %d\n", local->name, local->cputype, local->cpusubtype, local->byteorder);

    struct fat_arch archs[] = {
        {CPU_TYPE_POWERPC, CPU_SUBTYPE_POWERPC_ALL, 4096, 100, 12},
        {CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, 8192, 200, 12},
        {CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, 16384, 300, 12},
    };
    struct fat_arch *best = NXFindBestFatArch(local->cputype, local->cpusubtype, archs, 3);
    printf("best for local %ld\n", best ? (long)(best - archs) : -1L);
    best = NXFindBestFatArch(CPU_TYPE_POWERPC, CPU_SUBTYPE_POWERPC_7400, archs, 3);
    printf("ppc7400 falls back to %ld\n", best ? (long)(best - archs) : -1L);
    best = NXFindBestFatArch(CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, archs, 3);
    printf("x86_64 %ld\n", best ? (long)(best - archs) : -1L);
    printf("ppc only for i386 %d\n", NXFindBestFatArch(CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, archs, 1) == NULL);
    printf("empty %d\n", NXFindBestFatArch(CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, archs, 0) == NULL);

    const NXArchInfo *ppc = NXGetArchInfoFromName("ppc");
    printf("ppc %s %d order %d\n", ppc->name, ppc->cputype, ppc->byteorder);
    printf("x86_64 type %x\n", NXGetArchInfoFromName("x86_64")->cputype);
    printf("unknown name %d\n", NXGetArchInfoFromName("vax11780") == NULL);
    printf("i386 family %s\n", NXGetArchInfoFromCpuType(CPU_TYPE_I386, CPU_SUBTYPE_MULTIPLE)->name);
    printf("ppc family %s\n", NXGetArchInfoFromCpuType(CPU_TYPE_POWERPC, CPU_SUBTYPE_POWERPC_ALL)->name);
    printf("unknown type %d\n", NXGetArchInfoFromCpuType(0x7777, CPU_SUBTYPE_MULTIPLE) == NULL);

    int found_i386 = 0, found_ppc = 0, count = 0;
    for (const NXArchInfo *p = NXGetAllArchInfos(); p->name; p++, count++) {
        found_i386 |= !strcmp(p->name, "i386");
        found_ppc |= !strcmp(p->name, "ppc");
    }
    printf("all has i386 %d ppc %d, several %d\n", found_i386, found_ppc, count > 4);
    printf("combine same %d\n", NXCombineCpuSubtypes(CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, CPU_SUBTYPE_I386_ALL));
    return 0;
}
