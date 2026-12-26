// sdk: 10.6
#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <unistd.h>

// fills the first 16 KB of the program with code, so that nothing but page zero is below 0x4000
__asm__(".text\n.space 0x4000, 0x90\n");

// Each function loads every register, runs one instruction that faults, and folds all registers into its result.
#define FAULT(name, insn)                                                                                   \
    __asm__(".text\n.align 4,0x90\n.globl _" #name ",_" #name "_at,_" #name "_after\n_" #name ":\n"          \
            " pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"                                           \
            " movl 20(%esp),%eax\n movl $0x11223344,%ebx\n movl $0x01020304,%ecx\n movl $0x21222324,%edx\n" \
            " movl $0x31323334,%esi\n movl $0x41424344,%edi\n movl $0x51525354,%ebp\n fld1\n"               \
            " pushl $0x40490fdb\n movss (%esp),%xmm3\n addl $4,%esp\n stc\n_" #name "_at:\n " insn          \
            "\n_" #name "_after:\n movl $0,%eax\n adcl $0,%eax\n leal (%eax,%ebx,2),%eax\n roll $3,%eax\n xorl %ecx,%eax\n roll $3,%eax\n" \
            " xorl %edx,%eax\n roll $3,%eax\n xorl %esi,%eax\n roll $3,%eax\n xorl %edi,%eax\n roll $3,%eax\n" \
            " xorl %ebp,%eax\n roll $3,%eax\n subl $8,%esp\n movss %xmm3,(%esp)\n xorl (%esp),%eax\n"         \
            " fstps (%esp)\n addl (%esp),%eax\n addl $8,%esp\n popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret\n"); \
    extern uint32_t name(uint32_t a);                                                                       \
    extern char name##_at[], name##_after[];

FAULT(load, "movl (%eax),%eax")
FAULT(load_byte, "movzbl 3(%eax),%eax")
FAULT(load_sse, "movups (%eax),%xmm1")
FAULT(load_x87, "fadds (%eax)")
FAULT(store, "movl %ecx,(%eax)")
FAULT(add_to, "addl %ecx,(%eax)")
FAULT(call_to, "call *%eax")
FAULT(jump_to, "jmp *%eax")
FAULT(call_through, "call *4(%eax)")
FAULT(push_from, "pushl (%eax)")
FAULT(copy_up, "movl %eax,%esi\n movl %esp,%edi\n subl $32,%edi\n movl $16,%ecx\n cld\n rep\n movsb")
FAULT(fill_up, "movl %eax,%edi\n movl $16,%ecx\n movb $7,%al\n cld\n rep\n stosb")
FAULT(divide, "movl $0,%edx\n divl %eax")
FAULT(divide_signed, "movl $0,%edx\n idivl %eax")
FAULT(divide_overflow, "movl $0x80000000,%eax\n movl $-1,%edx\n movl $-1,%ecx\n idivl %ecx")
FAULT(undefined, "ud2")
FAULT(breakpoint, "int3")
FAULT(halt, "hlt")
FAULT(privileged, "cli")

struct probe {
    const char *name;
    uint32_t (*run)(uint32_t);
    char *at, *after;
};
#define P(name) {#name, name, name##_at, name##_after}

static const struct probe *now;
static uint32_t asked;
static int mode, seen, nested;
static sigjmp_buf back;
static uint8_t *page;
static vm_address_t gone;
enum { SKIP, JUMP, REPAIR, NEST, ONCE };

static const char *place(uint32_t eip)
{
    static char s[2][32];
    static int k;
    k ^= 1;
    if (eip == asked) return "target";
    if (eip >= (uint32_t)now->at && eip <= (uint32_t)now->after) snprintf(s[k], 32, "at+%d of %d", (int)(eip - (uint32_t)now->at), (int)(now->after - now->at));
    else snprintf(s[k], 32, "elsewhere");
    return s[k];
}

static const char *relative(uint32_t a)
{
    static char s[2][32];
    static int k;
    k ^= 1;
    if (a == asked && asked) return "target";
    if (page && a - (uint32_t)page < 0x4000) snprintf(s[k], 32, "page+%x", a - (uint32_t)page);
    else if (a >= (uint32_t)now->at && a <= (uint32_t)now->after) return place(a);
    else if (gone && a - (uint32_t)gone < 0x8000) snprintf(s[k], 32, "gone+%x", a - (uint32_t)gone);
    else snprintf(s[k], 32, "%x", a);
    return s[k];
}

static void change(ucontext_t *u)
{
    _STRUCT_X86_THREAD_STATE32 *r = &u->uc_mcontext->__ss;
    if (r->__eip == asked && now->run == call_to) r->__esp += 4;
    r->__eip = (uint32_t)now->after;
    if (now->run == copy_up || now->run == fill_up) r->__esi = r->__edi = 0x1234;
    r->__ebx += 1;
    r->__ecx += 2;
    r->__edx += 3;
    r->__esi += 4;
    r->__edi += 5;
    r->__ebp += 6;
    r->__eflags &= ~1u;
    float f = 2.5f;
    memcpy(&u->uc_mcontext->__fs.__fpu_xmm3, &f, 4);
}

static void clobber(void)
{
    __asm__ volatile("fldpi\n fstp %%st(0)\n xorps %%xmm3,%%xmm3\n" ::: "xmm3");
    char text[64];
    snprintf(text, sizeof(text), "%f", 1.25);
}

static void on_fault(int sig, siginfo_t *info, void *context)
{
    ucontext_t *u = context;
    _STRUCT_MCONTEXT32 *m = u->uc_mcontext;
    static int all;
    ++seen;
    if (++all > 300) _exit(3);
    float x;
    memcpy(&x, &m->__fs.__fpu_xmm3, 4);
    printf("  signal %d code %d errno %d addr %s", sig, info->si_code, info->si_errno, relative((uint32_t)info->si_addr));
    printf(" | trap %d error %x address %s", m->__es.__trapno, (unsigned)m->__es.__err, m->__es.__trapno == 14 ? relative(m->__es.__faultvaddr) : "-");
    printf(" | eip %s cf %d", place(m->__ss.__eip), m->__ss.__eflags & 1);
    printf(" ebx %x ecx %x edx %x esi %x edi %x ebp %x", m->__ss.__ebx, now->run == copy_up || now->run == fill_up ? m->__ss.__ecx : m->__ss.__ecx & 0xffff, m->__ss.__edx,
           now->run == copy_up ? m->__ss.__esi - asked : m->__ss.__esi, now->run == fill_up ? m->__ss.__edi - asked : now->run == copy_up ? 0 : m->__ss.__edi, m->__ss.__ebp);
    printf(" xmm3 %g size %d segments %d\n", x, (int)u->uc_mcsize, (m->__ss.__cs & 3) == 3 && m->__ss.__ds == m->__ss.__ss);
    if (seen == 1 && mode == SKIP) {
        const uint8_t *st = (const uint8_t *)&m->__fs.__fpu_stmm0;
        printf("  x87 control %x status %x tags %x mxcsr %x st0 %02x%02x %02x\n", *(unsigned short *)&m->__fs.__fpu_fcw, *(unsigned short *)&m->__fs.__fpu_fsw & 0x3800, m->__fs.__fpu_ftw,
               m->__fs.__fpu_mxcsr & 0xffc0, st[9], st[8], st[7]);
        printf("  context onstack %d link %d stack size %d flags %d\n", u->uc_onstack, u->uc_link != NULL, (int)u->uc_stack.ss_size, u->uc_stack.ss_flags);
    }
    clobber();
    if (mode == JUMP) siglongjmp(back, seen);
    if (mode == REPAIR) {
        mprotect(page, 0x4000, PROT_READ | PROT_WRITE);
        return;
    }
    if (mode == NEST && nested < 3) {
        ++nested;
        const struct probe *outer = now;
        uint32_t was = asked;
        static const struct probe inner[] = {P(divide), P(undefined), P(breakpoint)};
        now = &inner[nested - 1];
        asked = 0;
        printf("  inner result %x\n", now->run(0));
        now = outer;
        asked = was;
        --nested;
    }
    change(u);
}

static void install(int flags)
{
    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = on_fault;
    a.sa_flags = SA_SIGINFO | flags;
    static const int signals[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGTRAP};
    for (int k = 0; k < 5; ++k) sigaction(signals[k], &a, NULL);
}

static void ask(const struct probe *p, const char *what, uint32_t a)
{
    now = p;
    asked = a;
    printf("%s, %s\n", p->name, what);
    fflush(stdout);
    uint32_t r = p->run(a);
    printf("  result %x\n", r);
}

static const struct probe loads[] = {P(load), P(load_byte), P(load_sse), P(load_x87), P(push_from), P(copy_up)};
static const struct probe stores[] = {P(store), P(add_to), P(fill_up)};

static int plain_seen;
static void plain(int sig)
{
    ++plain_seen;
    printf("  plain handler for %d\n", sig);
    mprotect(page, 0x4000, PROT_READ | PROT_WRITE);
}

static void divide_plain(int sig)
{
    printf("  plain handler for %d jumps\n", sig);
    siglongjmp(back, 9);
}

static int compare(const void *a, const void *b)
{
    static int calls;
    if (++calls == 3) {
        static const struct probe p = P(store);
        ask(&p, "in a comparison", (uint32_t)page);
    }
    return *(const int *)a - *(const int *)b;
}

static __attribute__((noinline)) uint32_t deep(uint32_t n)
{
    volatile char room[4000];
    room[n % 4000] = 1;
    return n == ~0u ? 0 : deep(n + 1) + room[(n + 1) % 4000];
}

static int on_alternate;
static char *alternate;
static void overflowed(int sig, siginfo_t *info, void *context)
{
    char here;
    ucontext_t *u = context;
    on_alternate = &here > alternate && &here < alternate + 65536;
    printf("  overflow: signal %d code %d trap %d onstack %d in it %d fault near esp %d\n", sig, info->si_code, u->uc_mcontext->__es.__trapno, u->uc_onstack, on_alternate,
           (uint32_t)info->si_addr - (u->uc_mcontext->__ss.__esp - 8192) < 16384);
    stack_t now_stack;
    sigaltstack(NULL, &now_stack);
    int set = sigaltstack(&(stack_t){alternate, 65536, 0}, NULL);
    printf("  setting it now %d error %d\n", set, errno);
    printf("  stack now: same %d flags %d, context stack size %d flags %d\n", now_stack.ss_sp == alternate, now_stack.ss_flags, (int)u->uc_stack.ss_size, u->uc_stack.ss_flags);
    siglongjmp(back, 5);
}

static void *second(void *unused)
{
    static const struct probe p = P(load);
    ask(&p, "on a second thread", (uint32_t)page);
    mode = JUMP;
    if (!sigsetjmp(back, 1)) ask(&p, "second thread jumps", (uint32_t)page);
    else printf("  back on the second thread\n");
    mode = SKIP;
    return (void *)17;
}

static void *third(void *unused)
{
    stack_t s = {alternate, 65536, 0};
    sigaltstack(&s, NULL);
    if (!sigsetjmp(back, 1)) printf("deep %x\n", deep(0));
    else printf("back from the second thread's overflow %d\n", on_alternate);
    return NULL;
}

int main(void)
{
    page = mmap(NULL, 0x10000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    page += -(uint32_t)page & 0x3fff;
    gone = 0x60000000;
    vm_allocate(mach_task_self(), &gone, 0x8000, 0);
    vm_deallocate(mach_task_self(), gone, 0x8000);
    memset(page, 0, 0x4000);
    install(0);

    for (int k = 0; k < 6; ++k) ask(&loads[k], "unmapped", (uint32_t)gone + 0x4000);
    for (int k = 0; k < 3; ++k) ask(&stores[k], "unmapped", (uint32_t)gone + 0x4000);
    static const struct probe calls[] = {P(call_to), P(jump_to), P(call_through)};
    for (int k = 0; k < 3; ++k) ask(&calls[k], "unmapped", (uint32_t)gone + 0x4000);
    mprotect(page, 0x4000, PROT_READ);
    for (int k = 0; k < 3; ++k) ask(&stores[k], "read-only", (uint32_t)page + 0x100);
    ask(&loads[0], "read-only is readable", (uint32_t)page);
    mprotect(page, 0x4000, PROT_NONE);
    for (int k = 0; k < 6; ++k) ask(&loads[k], "no access", (uint32_t)page + 0x100);
    for (int k = 0; k < 3; ++k) ask(&stores[k], "no access", (uint32_t)page + 0x100);
    for (int k = 0; k < 3; ++k) ask(&stores[k], "null", 0);
    for (int k = 0; k < 2; ++k) ask(&calls[k], "null", 0);

    static const struct probe others[] = {P(divide), P(divide_signed), P(divide_overflow), P(undefined), P(breakpoint), P(halt), P(privileged)};
    for (int k = 0; k < 7; ++k) ask(&others[k], "zero", 0);

    mode = JUMP;
    seen = 0;
    int came = sigsetjmp(back, 1);
    if (came < 4) ask(&stores[0], "jump out", (uint32_t)page);
    printf("jumped out %d times\n", came);
    mode = NEST;
    ask(&stores[0], "nested", (uint32_t)page);
    mode = REPAIR;
    seen = 0;
    ask(&stores[0], "repaired", (uint32_t)page);
    printf("stored %x after %d\n", *(uint32_t *)page, seen);
    mprotect(page, 0x4000, PROT_NONE);
    signal(SIGSEGV, plain);
    signal(SIGBUS, plain);
    ask(&stores[1], "plain handler repairs", (uint32_t)page + 8);
    printf("stored %x after %d\n", *(uint32_t *)(page + 8), plain_seen);
    signal(SIGFPE, divide_plain);
    if (!sigsetjmp(back, 1)) ask(&others[0], "plain handler jumps", 0);
    install(0);

    mode = SKIP;
    mprotect(page, 0x4000, PROT_NONE);
    int list[6] = {5, 3, 4, 1, 2, 0};
    qsort(list, 6, sizeof(int), compare);
    printf("sorted %d%d%d%d%d%d\n", list[0], list[1], list[2], list[3], list[4], list[5]);
    pthread_t t;
    void *result;
    pthread_create(&t, NULL, second, NULL);
    pthread_join(t, &result);
    printf("second thread returned %d\n", (int)result);

    struct sigaction a, old;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = on_fault;
    a.sa_flags = SA_SIGINFO | SA_RESETHAND;
    sigaction(SIGBUS, &a, NULL);
    ask(&loads[0], "once", (uint32_t)page);
    sigaction(SIGBUS, NULL, &old);
    printf("after once: default %d\n", old.sa_handler == SIG_DFL);

    alternate = malloc(65536);
    stack_t s = {alternate, 65536, 0};
    printf("alternate stack %d\n", sigaltstack(&s, NULL));
    a.sa_sigaction = overflowed;
    a.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGBUS, &a, NULL);
    sigaction(SIGSEGV, &a, NULL);
    for (int k = 0; k < 2; ++k)
        if (!sigsetjmp(back, 1)) printf("deep %x\n", deep(0));
        else printf("back from the overflow %d\n", on_alternate);
    pthread_create(&t, NULL, third, NULL);
    pthread_join(t, NULL);
    sigaltstack(NULL, &s);
    printf("stack flags %d\n", s.ss_flags);
    signal(SIGBUS, SIG_DFL);
    signal(SIGSEGV, SIG_DFL);
    sigaction(SIGSEGV, NULL, &old);
    printf("removed %d\n", old.sa_handler == SIG_DFL);
    return 0;
}
