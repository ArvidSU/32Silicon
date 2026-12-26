// Null and nearly null strings in a program with its own fault handler and enough code to fill the memory page that page
// zero shares: strlen, memcpy and the like fault, and the functions that take such pointers without harm read zeros. The
// program's constants in that page can be read by all of them. A real Mac faults in every one of these calls; expected
// output is written by hand.
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define S16 "abcdefghijklmnop"
#define S64 S16 "qrstuvwxyz012345" "ABCDEFGHIJKLMNOP" "QRSTUVWXYZ6789+-"
__attribute__((section("__TEXT,__text"))) const char constant[] = S64 S64 S64 S64;
__attribute__((section("__TEXT,__text"))) const char filler[20000] = {1};

#define NAMED(result, name, ...) extern result d_##name(__VA_ARGS__) __asm__("_" #name)
NAMED(uint32_t, strlen, const char *);
NAMED(int, strcmp, const char *, const char *);
NAMED(int, memcmp, const void *, const void *, uint32_t);
NAMED(void *, memcpy, void *, const void *, uint32_t);
NAMED(void *, memset, void *, int, uint32_t);
NAMED(char *, strchr, const char *, int);
NAMED(char *, strcpy, char *, const char *);
NAMED(char *, strcat, char *, const char *);
NAMED(int, strncmp, const char *, const char *, uint32_t);
NAMED(int, strcasecmp, const char *, const char *);
NAMED(char *, strstr, const char *, const char *);
NAMED(char *, strncpy, char *, const char *, uint32_t);

static sigjmp_buf back;
static volatile uintptr_t at;

static void on_fault(int sig, siginfo_t *info, void *context)
{
    (void)sig;
    (void)context;
    at = (uintptr_t)info->si_addr;
    siglongjmp(back, 1);
}

static char copy[1024];

#define TRY(name, call) do { \
        printf("%s:", name); \
        for (int k = 0; k < 3; ++k) { \
            const char *volatile p = (const char *)pointers[k]; \
            volatile int r = 0; \
            at = 1000000; \
            if (!sigsetjmp(back, 1)) r = (int)(call); \
            if (at == 1000000) printf(" %d", r); \
            else printf(" fault at %lx", (unsigned long)at); \
        } \
        printf("\n"); \
    } while (0)

int main(void)
{
    static const uintptr_t pointers[] = {0, 1, 0x800};
    struct sigaction act;
    memset(&act, 0, sizeof(act));
    act.sa_sigaction = on_fault;
    act.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &act, NULL);
    sigaction(SIGBUS, &act, NULL);
    printf("low %d\n", (uintptr_t)constant + sizeof(constant) <= 0x4000 && (uintptr_t)filler + sizeof(filler) > 0x4000);
    int bad = 0;
    static char expected[257], copy2[257];
    for (int k = 0; k < 256; ++k) expected[k] = (S64)[k & 63];
    for (unsigned from = 0; from < 40; from += 13)
        for (unsigned n = 1; n < 70; n += 11) {
            d_memset(copy, 0, sizeof(copy));
            d_memcpy(copy, constant + from, n);
            bad += d_memcmp(copy, expected + from, n) != 0 || copy[n];
            bad += d_memcmp(copy, constant + from, n) != 0;
            bad += d_strlen(constant + from) != 256 - from;
            d_strcpy(copy2, constant + from);
            bad += d_strcmp(copy2, constant + from) != 0 || d_strcmp(copy2, expected + from) != 0;
        }
    printf("constants %d\n", bad);
    TRY("strlen", d_strlen(p));
    TRY("strcmp", d_strcmp(p, "abc"));
    TRY("strcmp second", d_strcmp("abc", p));
    TRY("memcmp", d_memcmp(p, "abcdefghijkl", 12));
    TRY("memcpy from", d_memcpy(copy, p, 12) == copy);
    TRY("memcpy to", d_memcpy((char *)p, "abcdefghijkl", 12) == p);
    TRY("memset", d_memset((char *)p, 1, 12) == p);
    TRY("strchr", d_strchr(p, 'a') == NULL);
    TRY("strcpy", (d_strcpy(copy, p), copy[0]));
    TRY("strcat", (d_strcpy(copy, "ab"), d_strcat(copy, p), d_strlen(copy)));
    TRY("strncmp", d_strncmp(p, "", 3));
    TRY("strcasecmp", d_strcasecmp(p, ""));
    TRY("strstr", d_strstr(p, "abc") == NULL);
    TRY("strncpy", (d_strncpy(copy, p, 8), copy[0]));
    return 0;
}
