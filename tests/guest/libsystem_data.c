// sdk: 10.6
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <time.h>

extern void *malloc_logger;

static long gmtoff_at(int month)
{
    struct tm when = {0};
    when.tm_year = 101;
    when.tm_mon = month;
    when.tm_mday = 15;
    when.tm_hour = 12;
    when.tm_isdst = -1;
    time_t t = mktime(&when);
    struct tm local;
    localtime_r(&t, &local);
    return local.tm_gmtoff;
}

int main(void)
{
    printf("vm page size %u mask %#x shift %d\n", (unsigned)vm_page_size, (unsigned)vm_page_mask, vm_page_shift);
    printf("in6addr any %d loopback %d.%d nodelocal %02x%02x..%d linklocal %02x%02x..%d routers %d\n",
           in6addr_any.s6_addr[0] | in6addr_any.s6_addr[15], in6addr_loopback.s6_addr[0], in6addr_loopback.s6_addr[15],
           in6addr_nodelocal_allnodes.s6_addr[0], in6addr_nodelocal_allnodes.s6_addr[1],
           in6addr_nodelocal_allnodes.s6_addr[15], in6addr_linklocal_allnodes.s6_addr[0],
           in6addr_linklocal_allnodes.s6_addr[1], in6addr_linklocal_allnodes.s6_addr[15],
           in6addr_linklocal_allrouters.s6_addr[15]);
    tzset();
    long january = gmtoff_at(0), july = gmtoff_at(6);
    long standard = january < july ? january : july;
    printf("timezone is the standard offset %d, daylight %d\n", timezone == -standard, daylight == (january != july));
    printf("h_errno %d malloc_logger %d\n", h_errno, malloc_logger != NULL);
    printf("CoreFoundation version %.2f\n", kCFCoreFoundationVersionNumber);
    return 0;
}
