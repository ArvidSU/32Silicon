#include <stdio.h>
#include <string.h>

/* What an initializer leaves on the stack must not show up in the variables main never sets: Deus Ex: Human Revolution
   takes such a value for a pointer and writes through it. */

enum { SIZE = 0x4000 };

__attribute__((noinline)) static void fill(void)
{
    volatile unsigned char used[2 * SIZE];
    for (int k = 0; k < 2 * SIZE; ++k) used[k] = 0xa5;
}

__attribute__((constructor)) static void initialize(void)
{
    fill();
}

int main(void)
{
    volatile unsigned char never_set[SIZE];
    __asm__ volatile("" : : "r"(never_set) : "memory");
    int left = 0;
    for (int k = 0; k < SIZE; ++k) left += never_set[k] == 0xa5;
    printf("bytes left by the initializer: %d\n", left);
    return 0;
}
