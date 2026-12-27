#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>

static void number(const char *name)
{
    int value = -1;
    size_t size = sizeof(value);
    int r = sysctlbyname(name, &value, &size, NULL, 0);
    printf("%s: %d %d size %zu\n", name, r, value, size);
}

static void text(const char *name)
{
    char value[256];
    size_t size = sizeof(value);
    memset(value, 0, sizeof(value));
    int r = sysctlbyname(name, value, &size, NULL, 0);
    printf("%s: %d \"%s\" size %zu\n", name, r, value, size);
}

int main(void)
{
    number("hw.optional.sse2");
    number("hw.optional.sse3");
    number("hw.optional.supplementalsse3");
    number("hw.optional.sse4_1");
    number("hw.optional.x86_64");
    number("machdep.cpu.family");
    number("machdep.cpu.cache.linesize");
    number("machdep.cpu.cache.L2_associativity");
    number("machdep.cpu.cache.size");
    text("machdep.cpu.vendor");
    text("machdep.cpu.features");
    size_t size = 0;
    int r = sysctlbyname("machdep.cpu.vendor", NULL, &size, NULL, 0);
    printf("vendor size query: %d %zu\n", r, size);
    return 0;
}
