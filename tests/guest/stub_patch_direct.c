// System functions patched after their callers have run: a jump written over the function's first bytes (as mach_override
// does) is seen by calls that the translator had made straight to the function, by calls translated later, and in another
// thread; putting the old bytes back ends it, and the functions next to a patched one stay as they are.
// Expected output is written by hand.
#include <ctype.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { HOOKED = 0x1234 };
static int hook(void) { return HOOKED; }

extern char *d_strchr(const char *, int) __asm__("_strchr");
extern int d_memcmp(const void *, const void *, uint32_t) __asm__("_memcmp");
extern int d_strcmp(const char *, const char *) __asm__("_strcmp");
extern uint32_t d_strlen(const char *) __asm__("_strlen");
extern int d_strcasecmp(const char *, const char *) __asm__("_strcasecmp");
extern int d_isalpha(int) __asm__("_isalpha");

static void *const functions[] = {(void *)d_strlen, (void *)d_strchr, (void *)d_strcmp, (void *)d_memcmp,
                                  (void *)d_strcasecmp, (void *)d_isalpha, (void *)pthread_self, (void *)mach_absolute_time};
enum { COUNT = sizeof(functions) / sizeof(functions[0]) };
static uint8_t saved[COUNT][5];

static __attribute__((noinline)) unsigned calls(const char *text, const char *same)
{
    unsigned seen = 0;
    seen |= (d_strlen(text) == HOOKED) << 0;
    seen |= (d_strchr(text, 'x') == (char *)HOOKED) << 1;
    seen |= (d_strcmp(text, same) == HOOKED) << 2;
    seen |= (d_memcmp(text, same, 4) == HOOKED) << 3;
    seen |= (d_strcasecmp(text, same) == HOOKED) << 4;
    seen |= (d_isalpha('a') == HOOKED) << 5;
    seen |= (pthread_self() == (pthread_t)HOOKED) << 6;
    seen |= ((uint32_t)mach_absolute_time() == HOOKED) << 7;
    return seen;
}

static unsigned many(void)
{
    unsigned seen = 0;
    for (int k = 0; k < 200; ++k) seen |= calls("text", "text");
    return seen;
}

/* all at once, since another thread may be calling */
static void write_bytes(int k, const uint8_t bytes[5])
{
    volatile uint64_t *p = functions[k];
    if (vm_protect(mach_task_self(), (vm_address_t)p, 8, 0, VM_PROT_ALL | VM_PROT_COPY) != KERN_SUCCESS) printf("no access to %d\n", k);
    uint64_t old = *p, new = old;
    for (int i = 0; i < 5; ++i) ((uint8_t *)&new)[i] = bytes[i];
    if (!__sync_bool_compare_and_swap(p, old, new)) printf("%d changed\n", k);
}

static void patch(int k)
{
    uint8_t jump[5] = {0xe9};
    uint32_t to = (uint32_t)(uintptr_t)hook - ((uint32_t)(uintptr_t)functions[k] + 5);
    for (int i = 0; i < 4; ++i) jump[1 + i] = (uint8_t)(to >> (8 * i));
    for (int i = 0; i < 5; ++i) saved[k][i] = ((volatile uint8_t *)functions[k])[i];
    write_bytes(k, jump);
}

static volatile int turning, stop, finished;

static void *caller(void *unused)
{
    (void)unused;
    long hooked = 0;
    while (!stop) {
        if (d_strcasecmp("one", "one") == HOOKED) ++hooked;
        else turning = 1;
        if (hooked > 1000) break;
    }
    finished = 1;
    return (void *)(hooked > 1000 ? 1L : 0L);
}

int main(void)
{
    printf("before %02x\n", many());
    pthread_t thread;
    void *result = NULL;
    pthread_create(&thread, NULL, caller, NULL);
    while (!turning) {}
    patch(4);
    for (int k = 0; k < 500 && !finished; ++k) thread_switch(MACH_PORT_NULL, SWITCH_OPTION_WAIT, 10);
    stop = 1;
    pthread_join(thread, &result);
    printf("other thread %d\n", result != NULL);
    printf("one %02x\n", many());
    for (int k = 0; k < COUNT; ++k)
        if (k & 1) patch(k);
    printf("odd ones too %02x\n", many());
    patch(0);
    patch(2);
    patch(6);
    printf("all %02x\n", many());
    for (int k = 0; k < COUNT; ++k)
        if (k != 2) write_bytes(k, saved[k]);
    printf("one left %02x\n", many());
    write_bytes(2, saved[2]);
    printf("after %02x\n", many());
    printf("%u %s %d %d\n", d_strlen("text"), d_strchr("text", 'x'), d_strcmp("b", "a"), d_memcmp("aaaa", "aaab", 4));
    return 0;
}
