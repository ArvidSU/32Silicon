#include <alloca.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// An initializer writes all over its stack. Just below main's frame none of that may be left: dyld's own frames were
// there on a Mac, and programs have uninitialized variables that only work for it.
enum { MARK = 0x4d41524b, FILLED = 64 * 1024, NEAR = 1024 };

__attribute__((constructor, noinline)) static void leave_marks(void)
{
    volatile uint32_t *words = alloca(FILLED);
    for (unsigned k = 0; k < FILLED / 4; ++k) words[k] = MARK;
}

__attribute__((noinline)) static unsigned marks_below(const volatile uint32_t *top)
{
    unsigned found = 0;
    for (unsigned k = 1; k <= NEAR / 4; ++k) found += top[-(int)k] == MARK;
    return found;
}

int main(void)
{
    uint32_t *sp;
    __asm__ volatile("movl %%esp, %0" : "=r"(sp));
    printf("marks left near main: %u\n", marks_below(sp));
    return 0;
}
