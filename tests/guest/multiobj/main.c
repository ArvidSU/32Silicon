#include <stdio.h>
#include "shared.h"

int shared_tentative;

int shared_hook(void)
{
    return 7;
}

int *local_view = &shared_total;

int main(void)
{
    shared_tentative = 3;
    printf("add: %d\n", shared_add(5));
    printf("total via own pointer: %d\n", *local_view);
    printf("total via other object's pointer: %d\n", *shared_total_ptr);
    printf("names: %s %s %s\n", shared_names[0], shared_names[1], shared_names[2]);
    printf("strong hook wins over weak: %d\n", shared_hook());
    printf("hidden: %d\n", shared_hidden(4));
    return 0;
}
