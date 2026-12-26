// sdk: 10.6
// malloc_good_size gives the sizes real macOS rounds requests to; malloc_size is at least what was asked for.
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    static const unsigned sizes[] = {0, 1, 15, 16, 17, 100, 255, 256, 257, 495, 496, 497, 512, 513, 1000, 1024, 1025, 2047, 4096, 4097,
                                     10000, 15360, 15361, 16384, 20000, 65536, 65537, 100000, 130048, 130049, 1000000};
    for (unsigned k = 0; k < sizeof(sizes) / sizeof(sizes[0]); ++k) {
        void *p = malloc(sizes[k]);
        printf("%u: good %lu size enough %d aligned %d\n", sizes[k], (unsigned long)malloc_good_size(sizes[k]), malloc_size(p) >= sizes[k],
               ((unsigned long)p & 15) == 0);
        free(p);
    }
    unsigned long total = 0;
    for (unsigned k = 0; k < 256; ++k) total += malloc_good_size(k);
    printf("sum to 255 %lu\n", total);
    char *p = malloc(100);
    p = realloc(p, 0);
    printf("realloc to 0: %d some size %d\n", p != NULL, malloc_size(p) > 0);
    printf("size of null %lu, of the stack %lu\n", (unsigned long)malloc_size(NULL), (unsigned long)malloc_size(&total));
    void *c = calloc(0, 8);
    printf("calloc of nothing %d\n", c != NULL);
    void *v = valloc(100);
    printf("valloc page aligned %d size enough %d\n", ((unsigned long)v & 4095) == 0, malloc_size(v) >= 100);

    vm_statistics_data_t vm;
    mach_msg_type_number_t count = HOST_VM_INFO_COUNT;
    kern_return_t r = host_statistics(mach_host_self(), HOST_VM_INFO, (host_info_t)&vm, &count);
    host_basic_info_data_t basic;
    mach_msg_type_number_t basic_count = HOST_BASIC_INFO_COUNT;
    host_info(mach_host_self(), HOST_BASIC_INFO, (host_info_t)&basic, &basic_count);
    vm_size_t page = 0;
    host_page_size(mach_host_self(), &page);
    unsigned long long used = ((unsigned long long)vm.free_count + vm.active_count + vm.inactive_count + vm.wire_count) * page;
    printf("host_statistics %d count %u page %lu\n", r, count, (unsigned long)page);
    printf("pages cover at least a third of memory %d and no more than all %d\n", used > basic.max_mem / 3, used <= basic.max_mem);
    return 0;
}
