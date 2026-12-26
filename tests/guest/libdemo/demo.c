#include <stdio.h>
#include "demo.h"

int demo_counter = 100;
const char *demo_label = "libdemo";
static int ctor_ran;

static int add(int a, int b) { return a + b; }
static int mul(int a, int b) { return a * b; }

static int (*const ops[])(int, int) = {add, mul};
static const char *const op_names[] = {"add", "mul"};

__attribute__((constructor)) static void demo_init(void)
{
    ctor_ran = 1;
    demo_counter += 1;
    puts("libdemo constructor");
}

int demo_ctor_ran(void)
{
    return ctor_ran;
}

int demo_apply(int which, int a, int b)
{
    printf("libdemo: %s(%d, %d)\n", op_names[which], a, b);
    return ops[which](a, b);
}

int demo_call(int (*fn)(int), int x)
{
    return fn(x) + 1;
}

const char *demo_name(void)
{
    return demo_label;
}

unsigned long long demo_div(unsigned long long a, unsigned long long b)
{
    return a / b;
}

void demo_print(const char *what)
{
    printf("libdemo says %s (counter %d)\n", what, demo_counter);
}
