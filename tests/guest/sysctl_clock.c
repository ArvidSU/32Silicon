#include <stdint.h>
#include <stdio.h>
#include <sys/sysctl.h>

static void wide(const char *name)
{
    uint64_t value = 0;
    size_t size = sizeof(value);
    int r = sysctlbyname(name, &value, &size, NULL, 0);
    printf("%s: %d %llu size %zu\n", name, r, (unsigned long long)value, size);
}

int main(void)
{
    wide("hw.cpufrequency");
    wide("hw.cpufrequency_max");
    wide("hw.tbfrequency");
    uint32_t narrow = 0;
    size_t size = sizeof(narrow);
    int r = sysctlbyname("hw.cpufrequency", &narrow, &size, NULL, 0);
    printf("narrow: %d %u size %zu\n", r, narrow, size);
    int mib[2] = {CTL_HW, HW_CPU_FREQ};
    uint64_t value = 0;
    size = sizeof(value);
    r = sysctl(mib, 2, &value, &size, NULL, 0);
    printf("mib: %d %llu\n", r, (unsigned long long)value);
    size = 0;
    r = sysctlbyname("hw.cpufrequency", NULL, &size, NULL, 0);
    printf("size query: %d %zu\n", r, size);
    return 0;
}
