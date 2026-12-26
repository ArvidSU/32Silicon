// Calls and returns that do not pair up: longjmp out of nested calls, a callee that replaces its return address,
// call/pop for eip, recursion deep enough for return-stack entries to collide, indirect calls, tail jumps, ret imm16
// and two threads recursing at once; every result is checked against plain C.
#include <pthread.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>

static jmp_buf escape;
static volatile int depth_hit;

__attribute__((noinline)) static int dive(int n)
{
    if (n == 0) {
        depth_hit = 1;
        longjmp(escape, 7);
    }
    return dive(n - 1) + 1;
}

__attribute__((noinline)) static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

__attribute__((noinline)) static int deep(int n) { return n ? deep(n - 1) + (n & 3) : 0; }

static int expect_deep(int n)
{
    int s = 0;
    for (int k = 1; k <= n; ++k) s += k & 3;
    return s;
}

static volatile int landed;

__asm__(".text\n"
        ".globl _outer_hijack, _get_eip, _call_stdcall, _tail_caller\n"
        "_redirect_target:\n"
        "    movl $1, _landed\n"
        "    movl $0x2a, %eax\n"
        "    ret\n"
        "_hijack:\n"
        "    movl $_redirect_target, (%esp)\n"
        "    ret\n"
        "_outer_hijack:\n"
        "    call _hijack\n"
        "    movl $0x55, %eax\n"
        "    ret\n"
        "_get_eip:\n"
        "    call 1f\n"
        "1:  popl %eax\n"
        "    ret\n"
        "_stdcall_sum:\n"
        "    movl 4(%esp), %eax\n"
        "    addl 8(%esp), %eax\n"
        "    ret $8\n"
        "_call_stdcall:\n"
        "    pushl $40\n"
        "    pushl $2\n"
        "    call _stdcall_sum\n"
        "    ret\n"
        "_tail_target:\n"
        "    movl 4(%esp), %eax\n"
        "    imull $3, %eax\n"
        "    ret\n"
        "_tail_caller:\n"
        "    jmp _tail_target\n");
int outer_hijack(void);
uint32_t get_eip(void);
int call_stdcall(void);
int tail_caller(int);

typedef int (*op_fn)(int, int);
__attribute__((noinline)) static int op_add(int a, int b) { return a + b; }
__attribute__((noinline)) static int op_mul(int a, int b) { return a * b; }
__attribute__((noinline)) static int op_sub(int a, int b) { return a - b; }
static op_fn ops[3] = {op_add, op_mul, op_sub};

__attribute__((noinline)) static int apply_all(int x)
{
    int s = 0;
    for (int k = 0; k < 300; ++k) s += ops[(k * 7 + x) % 3](k, x) & 0xff;
    return s;
}

static int expect_apply(int x)
{
    int s = 0;
    for (int k = 0; k < 300; ++k) {
        int m = (k * 7 + x) % 3;
        s += (m == 0 ? k + x : m == 1 ? k * x : k - x) & 0xff;
    }
    return s;
}

static void *recurse_thread(void *arg)
{
    int n = (int)(intptr_t)arg, bad = 0;
    for (int r = 0; r < 200; ++r) {
        if (deep(n + r) != expect_deep(n + r)) bad = 1;
        if (fib(12) != 144) bad = 1;
    }
    return (void *)(intptr_t)bad;
}

int main(void)
{
    int ok = 1;
    for (int r = 0; r < 50; ++r) {
        int v = setjmp(escape);
        if (v == 0) {
            dive(300 + r);
            ok = 0;
        } else if (v != 7 || !depth_hit) {
            ok = 0;
        }
        if (fib(15) != 610) ok = 0;
    }
    printf("longjmp out of nested calls: %s\n", ok ? "ok" : "wrong");
    ok = 1;
    for (int r = 0; r < 100; ++r) {
        landed = 0;
        if (outer_hijack() != 0x2a || !landed) ok = 0;
    }
    printf("replaced return address: %s\n", ok ? "ok" : "wrong");
    uint32_t e1 = get_eip(), e2 = get_eip();
    uint32_t base = (uint32_t)(uintptr_t)get_eip;
    printf("call/pop eip: %s\n", e1 == e2 && e1 == base + 5 ? "ok" : "wrong");
    ok = 1;
    for (int n = 100; n < 6000; n += 977)
        if (deep(n) != expect_deep(n)) ok = 0;
    printf("deep recursion: %s\n", ok ? "ok" : "wrong");
    ok = 1;
    for (int r = 0; r < 100; ++r)
        if (call_stdcall() != 42 || tail_caller(r) != 3 * r) ok = 0;
    printf("ret imm16 and tail jumps: %s\n", ok ? "ok" : "wrong");
    ok = 1;
    for (int x = 1; x < 40; ++x)
        if (apply_all(x) != expect_apply(x)) ok = 0;
    printf("indirect calls: %s\n", ok ? "ok" : "wrong");
    pthread_t t[2];
    pthread_create(&t[0], NULL, recurse_thread, (void *)(intptr_t)700);
    pthread_create(&t[1], NULL, recurse_thread, (void *)(intptr_t)1300);
    void *b0, *b1;
    pthread_join(t[0], &b0);
    pthread_join(t[1], &b1);
    printf("two threads recursing: %s\n", !b0 && !b1 ? "ok" : "wrong");
    return 0;
}
