#include "shared.h"

int shared_total = 10;
int shared_tentative;
int *shared_total_ptr = &shared_total;
const char *shared_names[] = {"zero", "one", "two"};

int shared_add(int value)
{
    shared_total += value;
    return shared_total;
}

__attribute__((weak)) int shared_hook(void)
{
    return -1;
}

int shared_hidden(int value)
{
    return value * 100 + shared_tentative;
}
