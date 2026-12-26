// sdk: 10.6
// What a program learns about the machine and the system from uname, sysctl and host_info.
#include <errno.h>
#include <mach/mach.h>
#include <mach-o/arch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#include <unistd.h>

static void number(const char *name)
{
    union { int32_t i; int64_t q; unsigned char b[16]; } v;
    memset(&v, 0xee, sizeof(v));
    size_t size = sizeof(v);
    int r = sysctlbyname(name, &v, &size, NULL, 0);
    if (r) printf("%s: error %d\n", name, errno);
    else printf("%s: size %d positive %d\n", name, (int)size, size == 8 ? v.q > 0 : v.i > 0);
}

static void value(const char *name)
{
    int v = -7;
    size_t size = sizeof(v);
    int r = sysctlbyname(name, &v, &size, NULL, 0);
    printf("%s: %d %d size %d\n", name, r ? errno : 0, v, (int)size);
}

static void text(const char *name, int show)
{
    char s[256] = "";
    size_t size = sizeof(s), needed = 0;
    int r = sysctlbyname(name, s, &size, NULL, 0), q = sysctlbyname(name, NULL, &needed, NULL, 0);
    printf("%s: %d %s terminated %d query %d same size %d\n", name, r ? errno : 0, show ? s : "-", size && s[size - 1] == 0, q,
           needed == size);
}

static void mib2(const char *label, int a, int b)
{
    union { int32_t i; int64_t q; char s[128]; } v;
    memset(&v, 0, sizeof(v));
    size_t size = 4;
    int mib[2] = {a, b};
    int r = sysctl(mib, 2, &v, &size, NULL, 0);
    printf("%s: %d size %d positive %d\n", label, r ? errno : 0, (int)size, v.i > 0);
}

int main(void)
{
    struct utsname u;
    printf("uname %d\n", uname(&u));
    char release[256] = "", type[256] = "", host[256] = "";
    size_t size = sizeof(release);
    sysctlbyname("kern.osrelease", release, &size, NULL, 0);
    size = sizeof(type);
    sysctlbyname("kern.ostype", type, &size, NULL, 0);
    gethostname(host, sizeof(host));
    printf("sysname %s machine %s release same %d ostype same %d node is host %d\n", u.sysname, u.machine,
           !strcmp(u.release, release), !strcmp(u.sysname, type), !strcmp(u.nodename, host));
    printf("release %s\n", u.release);
    char start[64];
    snprintf(start, sizeof(start), "Darwin Kernel Version %s:", u.release);
    printf("version names the release %d ends %s\n", !strncmp(u.version, start, strlen(start)), strrchr(u.version, '/'));
    text("kern.osrelease", 1);
    text("kern.ostype", 1);
    text("kern.osversion", 1);
    text("kern.version", 0);
    text("kern.hostname", 0);
    text("hw.machine", 1);
    text("hw.model", 0);
    text("machdep.cpu.vendor", 1);
    text("machdep.cpu.brand_string", 0);
    value("hw.cputype");
    value("hw.cpusubtype");
    value("hw.byteorder");
    value("hw.pagesize");
    number("hw.cachelinesize");
    value("hw.vectorunit");
    value("hw.optional.floatingpoint");
    value("hw.optional.mmx");
    value("hw.optional.sse");
    value("hw.optional.sse2");
    value("hw.optional.sse3");
    value("hw.optional.supplementalsse3");
    value("hw.optional.altivec");
    value("hw.cpu64bit_capable");
    value("hw.no_such_thing");
    number("hw.ncpu");
    number("hw.activecpu");
    number("hw.physicalcpu");
    number("hw.logicalcpu");
    number("hw.cpufamily");
    number("hw.memsize");
    number("hw.cpufrequency");
    number("hw.busfrequency");
    number("hw.tbfrequency");
    number("hw.l1icachesize");
    number("hw.l1dcachesize");
    number("hw.l2cachesize");
    number("hw.packages");
    number("machdep.cpu.family");
    number("machdep.cpu.model");
    number("machdep.cpu.stepping");
    number("machdep.cpu.core_count");
    number("kern.maxproc");
    number("kern.argmax");
    mib2("HW_NCPU", CTL_HW, HW_NCPU);
    mib2("HW_AVAILCPU", CTL_HW, HW_AVAILCPU);
    mib2("HW_PHYSMEM", CTL_HW, HW_PHYSMEM);
    mib2("HW_USERMEM", CTL_HW, HW_USERMEM);
    mib2("HW_PAGESIZE", CTL_HW, HW_PAGESIZE);
    mib2("HW_BYTEORDER", CTL_HW, HW_BYTEORDER);
    mib2("HW_CPU_FREQ", CTL_HW, HW_CPU_FREQ);
    mib2("HW_BUS_FREQ", CTL_HW, HW_BUS_FREQ);
    mib2("HW_CACHELINE", CTL_HW, HW_CACHELINE);
    mib2("HW_L2CACHESIZE", CTL_HW, HW_L2CACHESIZE);
    mib2("HW_VECTORUNIT", CTL_HW, HW_VECTORUNIT);
    unsigned physical = 0;
    size_t four = 4;
    int which[2] = {CTL_HW, HW_PHYSMEM};
    int answer = sysctl(which, 2, &physical, &four, NULL, 0);
    printf("physical memory in 32 bits %d %u size %d", answer, physical, (int)four);
    four = 4;
    answer = sysctlbyname("hw.physmem", &physical, &four, NULL, 0);
    printf(" by name %d %u size %d", answer, physical, (int)four);
    four = 4;
    answer = sysctlbyname("hw.usermem", &physical, &four, NULL, 0);
    printf(" user %d %d size %d", answer, physical > 1000000000 && physical < 0x80000000u, (int)four);
    unsigned long long eight = 0;
    four = 8;
    answer = sysctlbyname("hw.physmem", &eight, &four, NULL, 0);
    printf(" in 64 %d %llu size %d", answer, eight, (int)four);
    four = 0;
    answer = sysctlbyname("hw.physmem", NULL, &four, NULL, 0);
    printf(" asked size %d %d\n", answer, (int)four);
    uint64_t memory = 0;
    size = sizeof(memory);
    int mib[2] = {CTL_HW, HW_MEMSIZE};
    int r = sysctl(mib, 2, &memory, &size, NULL, 0);
    printf("HW_MEMSIZE: %d size %d whole megabytes %d\n", r, (int)size, memory && memory % (1 << 20) == 0);
    struct timeval boot;
    size = sizeof(boot);
    int mib_boot[2] = {CTL_KERN, KERN_BOOTTIME};
    r = sysctl(mib_boot, 2, &boot, &size, NULL, 0);
    printf("KERN_BOOTTIME: %d size %d in the past %d\n", r, (int)size, boot.tv_sec > 1000000000 && boot.tv_sec < time(NULL));

    host_basic_info_data_t basic;
    mach_msg_type_number_t count = HOST_BASIC_INFO_COUNT;
    memset(&basic, 0, sizeof(basic));
    printf("host_info %d type %d subtype %d", host_info(mach_host_self(), HOST_BASIC_INFO, (host_info_t)&basic, &count),
           basic.cpu_type, basic.cpu_subtype);
    int cpus = 0;
    size = sizeof(cpus);
    sysctlbyname("hw.ncpu", &cpus, &size, NULL, 0);
    printf(" cpus %d physical %d logical %d memory %d\n", basic.max_cpus == cpus, basic.physical_cpu > 0, basic.logical_cpu == cpus,
           basic.max_mem == memory);
    const NXArchInfo *arch = NXGetLocalArchInfo();
    printf("arch %s %d %d %s\n", arch->name, arch->cputype, arch->cpusubtype, arch->description);
    printf("sysconf page %ld cpus %d online %d\n", sysconf(_SC_PAGESIZE), sysconf(_SC_NPROCESSORS_CONF) == cpus,
           sysconf(_SC_NPROCESSORS_ONLN) > 0);
    return 0;
}
