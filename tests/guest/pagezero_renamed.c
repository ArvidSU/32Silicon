// link: -pagezero_name __RESERVED
#include <mach-o/dyld.h>
#include <stdio.h>

int main(void)
{
    printf("header at %p, slide %ld\n", (void *)_dyld_get_image_header(0), _dyld_get_image_vmaddr_slide(0));
    return 0;
}
