// needs: base
#include <stdio.h>
extern int base_next(void);
static int calls;
static char zeroed[70000];
__attribute__((constructor)) static void start(void) { printf("  top starts, calls %d, zeroed %d\n", calls, zeroed[69999]); }
__attribute__((destructor)) static void end(void) { printf("  top ends, calls %d\n", calls); }
int top_call(void)
{
    zeroed[69999] = 1;
    ++calls;
    return base_next();
}
