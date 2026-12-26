// sdk: 10.6
// link: -libsystem_version 125.2.11
// Old programs sometimes read memory they have just freed: large blocks of up to a few megabytes stay as they were.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <setjmp.h>
#include <unistd.h>
static sigjmp_buf out;
static void bad(int s) { siglongjmp(out, s); }
static void *(*volatile get)(size_t) = malloc;
static void (*volatile give)(void *) = free;
static void try(const char *name, size_t n)
{
    unsigned char *volatile p = get(n);
    memset(p, 0x5a, n);
    give(p);
    int s = sigsetjmp(out, 1);
    if (s) { printf("%s: signal %d\n", name, s); return; }
    unsigned a = p[n / 4], b = p[n / 2], c = p[n - 1];
    printf("%s: read after free %02x %02x %02x\n", name, a, b, c);
    s = sigsetjmp(out, 1);
    if (s) { printf("%s: write: signal %d\n", name, s); return; }
    p[n / 2] = 7;
    printf("%s: write after free: %02x\n", name, p[n / 2]);
}
int main(void)
{
    signal(SIGBUS, bad);
    signal(SIGSEGV, bad);
    setvbuf(stdout, NULL, _IONBF, 0);
    try("200 KB", 200000);
    try("1 MB", 1 << 20);
    try("8 MB", 8 << 20);
    try("64 MB", 64 << 20);
    try("200 MB", 200 << 20);
    try("20 KB", 20000);
    return 0;
}
