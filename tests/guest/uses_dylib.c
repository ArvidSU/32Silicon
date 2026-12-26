#include <stdio.h>
#include "demo.h"

static int triple(int x)
{
    return 3 * x;
}

int *counter_ptr = &demo_counter;
int (*apply_ptr)(int, int, int) = demo_apply;
const char **label_ptr = &demo_label;

int main(void)
{
    printf("dylib constructor ran: %d\n", demo_ctor_ran());
    printf("name: %s / %s\n", demo_name(), *label_ptr);
    printf("apply direct: %d\n", demo_apply(0, 6, 7));
    printf("apply via data pointer: %d\n", apply_ptr(1, 6, 7));
    printf("callback: %d\n", demo_call(triple, 5));
    printf("div: %llu\n", demo_div(1000000000000ULL, 7ULL));
    demo_counter += 10;
    printf("counter: %d %d\n", demo_counter, *counter_ptr);
    demo_print("hi");
    return 0;
}
