#include <stdio.h>
#include <stdlib.h>
int base_count = 5;
static void leave(void) { printf("  base atexit, count %d\n", base_count); }
__attribute__((constructor)) static void start(void)
{
    printf("  base starts, count %d\n", base_count);
    atexit(leave);
}
__attribute__((destructor)) static void end(void) { printf("  base ends\n"); }
__attribute__((weak)) int base_next(void) { return ++base_count; }
