#include <stdio.h>
#include <stdlib.h>

static int order[4];
static int count;

__attribute__((constructor)) static void first(void)
{
    order[count++] = 1;
    puts("constructor 1");
}

__attribute__((constructor)) static void second(void)
{
    order[count++] = 2;
    puts("constructor 2");
}

__attribute__((destructor)) static void goodbye(void)
{
    puts("destructor");
}

static void at_exit_handler(void)
{
    puts("atexit handler");
}

int main(void)
{
    printf("constructors before main: %d\n", count);
    for (int i = 0; i < count; i++)
        printf("order[%d] = %d\n", i, order[i]);
    atexit(at_exit_handler);
    puts("main calls exit(0)");
    exit(0);
}
