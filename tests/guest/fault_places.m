// sdk: 10.6
#import <Foundation/Foundation.h>
#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <sys/wait.h>
#include <unistd.h>

// Constants among the code, in the same 16 KB as page zero, and enough code to fill those 16 KB.
extern const uint32_t words[16];
extern const double reals[4];
extern const char text[32];
extern int choose(int k);
extern uint8_t patched[];
extern int call_patched(void);
__asm__(".text\n.align 4,0x90\n.globl _words,_reals,_text,_choose,_patched,_call_patched\n"
        "_words: .long 1,2,3,4,0x80000005,6,0xffff8007,8,9,10,11,12,13,14,15,0xfffffff0\n"
        "_reals: .double 1.5, 2.25, -3.125, 1e10\n"
        "_text: .asciz \"constant text among the code\"\n .space 3\n"
        ".align 4,0x90\n_choose:\n movl 4(%esp),%eax\n call 9f\n9: popl %ecx\n movl 8f-9b(%ecx,%eax,4),%edx\n addl %ecx,%edx\n jmp *%edx\n"
        "1: movl $100,%eax\n ret\n2: movl $200,%eax\n ret\n3: movl $300,%eax\n ret\n.align 2\n8: .long 1b-9b,2b-9b,3b-9b\n"
        ".align 4,0x90\n_patched: movl $7,%eax\n ret\n.align 4,0x90\n_call_patched: jmp _patched\n"
        ".space 0x4000, 0x90\n");

static sigjmp_buf back;
static uint8_t *page;
static char *volatile null;
static volatile int seen, code, repair, depth, deepest;
static volatile uint32_t where;

static void on_fault(int sig, siginfo_t *info, void *context)
{
    ucontext_t *u = context;
    ++seen;
    code = sig * 100 + info->si_code;
    where = (uint32_t)info->si_addr;
    if (repair) {
        mprotect(page, 0x4000, PROT_READ | PROT_WRITE);
        return;
    }
    (void)u;
    siglongjmp(back, 1);
}

static void install(int flags, sigset_t mask)
{
    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = on_fault;
    a.sa_flags = SA_SIGINFO | flags;
    a.sa_mask = mask;
    sigaction(SIGSEGV, &a, NULL);
    sigaction(SIGBUS, &a, NULL);
    sigaction(SIGFPE, &a, NULL);
}

static __attribute__((noinline)) int load(const volatile int *p) { return *p; }
static __attribute__((noinline)) int divide(int a, int b) { volatile int r = a / b; return r; }

static void tell(const char *what)
{
    printf("%s: %d", what, code);
    if (where < 0x1000) printf(" at %x", where);
    else if (where >= (uint32_t)page && where < (uint32_t)page + 0x4000) printf(" at page+%x", where - (uint32_t)page);
    printf("\n");
    fflush(stdout);
}

#define TRY(what, ...)                  \
    do {                                \
        code = where = 0;               \
        if (!sigsetjmp(back, 1)) {      \
            __VA_ARGS__;                \
            printf("%s: ", what);       \
            printf("no fault\n");       \
        } else {                        \
            tell(what);                 \
        }                               \
    } while (0)

static void constants(void)
{
    uint32_t sum = 0, copy[16];
    double real = 0;
    for (int k = 0; k < 16; ++k) sum = sum * 3 + words[k];
    for (int k = 0; k < 4; ++k) real += reals[k];
    const int8_t *bytes = (const int8_t *)words;
    const int16_t *halves = (const int16_t *)words;
    int small = 0;
    for (int k = 0; k < 64; ++k) small = small * 5 + bytes[k] + ((const uint8_t *)bytes)[k];
    for (int k = 0; k < 32; ++k) small = small * 5 + halves[k] + ((const uint16_t *)halves)[k];
    uint32_t block[16] __attribute__((aligned(16)));
    __asm__ volatile("movaps (%0),%%xmm0\n movups 4(%0),%%xmm1\n movdqa 16(%0),%%xmm2\n movsd 8(%0),%%xmm3\n paddd 32(%0),%%xmm2\n"
                     "movhps 24(%0),%%xmm3\n movaps %%xmm0,(%1)\n movaps %%xmm1,16(%1)\n movaps %%xmm2,32(%1)\n movaps %%xmm3,48(%1)"
                     : : "r"(words), "r"(block) : "memory", "xmm0", "xmm1", "xmm2", "xmm3");
    uint32_t packed = 0;
    for (int k = 0; k < 16; ++k) packed = packed * 7 + block[k];
    double x87;
    __asm__ volatile("fldl (%1)\n faddl 8(%1)\n fmull 16(%1)\n fstpl %0" : "=m"(x87) : "r"(reals) : "st");
    uint32_t from = (uint32_t)words, to = (uint32_t)copy, count = 16;
    __asm__ volatile("cld\n rep\n movsl" : "+S"(from), "+D"(to), "+c"(count) : : "memory");
    uint32_t pushed;
    __asm__ volatile("pushl 20(%1)\n addl 24(%1),%0\n popl %0" : "=r"(pushed) : "r"(words));
    printf("constants %x %g %x %x %g %d %x\n", sum, real, small, packed, x87, memcmp(copy, words, 64), pushed);
    printf("text %s %d %d %s\n", text, (int)strlen(text), strcmp(text, "constant"), strchr(text, 'a'));
    char joined[64] = "a ";
    strcat(joined, text);
    memcpy(copy, words, 64);
    printf("text %s %x %d %d %d\n", joined, copy[15], choose(0), choose(1), choose(2));
    printf("text %s\n", [[NSString stringWithUTF8String:text] UTF8String]);
}

static void timer(CFRunLoopTimerRef t, void *info)
{
    (void)t;
    printf("timer %s\n", (const char *)info);
    fflush(stdout);
    load((const int *)8);
}

@interface Thing : NSObject
- (void)fire:(id)note;
- (BOOL)isEqual:(id)other;
- (NSUInteger)hash;
@end
@implementation Thing
- (void)fire:(id)note { printf("note %s\n", [[note name] UTF8String]); fflush(stdout); divide(5, seen - seen); }
- (BOOL)isEqual:(id)other { load((const int *)12); return self == other; }
- (NSUInteger)hash { return 1; }
@end

static int compare(const void *a, const void *b)
{
    if (*(const int *)a == 3) load((const int *)16);
    return *(const int *)a - *(const int *)b;
}

// Each round is entered through qsort and left by a jump out of a deeper qsort; it still has to return to its own caller.
static jmp_buf out;
static int rounds;
static int jumper(const void *a, const void *b) { (void)a; (void)b; longjmp(out, 1); }
static int jump_out(int n);
static int going(const void *a, const void *b)
{
    int r = jump_out(rounds - 1);
    printf("round returned %d\n", r);
    return *(const int *)a - *(const int *)b;
}
static __attribute__((noinline)) int jump_out(int n)
{
    int two[2] = {2, 1};
    if (!n) return 0;
    if (!setjmp(out)) qsort(two, 2, sizeof(int), jumper);
    rounds = n;
    qsort(two, 2, sizeof(int), going);
    return two[0] * 10 + two[1] + n * 100;
}

static int calls;
static NSInteger raising(id a, id b, void *context)
{
    if (++calls == 3 && context) {
        if (*(int *)context == 1) CFArrayAppendValue((CFMutableArrayRef)[NSArray arrayWithObject:@"only"], @"more");
        load((const int *)20);
    }
    return [a compare:b];
}

static void sort_list(int how)
{
    NSMutableArray *list = [NSMutableArray arrayWithObjects:@"d", @"b", @"c", @"a", @"e", nil];
    calls = 0;
    @try {
        [list sortUsingFunction:raising context:how ? &how : NULL];
        printf("sorted %s\n", [[list componentsJoinedByString:@""] UTF8String]);
    } @catch (NSException *e) {
        printf("caught %s\n", [[e name] UTF8String]);
    }
}

static void nesting(int sig, siginfo_t *info, void *context)
{
    (void)info;
    (void)context;
    sigset_t now;
    sigprocmask(SIG_BLOCK, NULL, &now);
    if (++depth > deepest) deepest = depth;
    printf("handler %d depth %d blocked bus %d fpe %d usr1 %d\n", sig, depth, sigismember(&now, SIGBUS), sigismember(&now, SIGFPE),
           sigismember(&now, SIGUSR1));
    fflush(stdout);
    if (depth < 3) load((const int *)24);
    siglongjmp(back, 1);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    page = mmap(NULL, 0x10000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    page += -(uint32_t)page & 0x3fff;
    printf("low %d\n", (uint32_t)words < 0x4000 && (uint32_t)patched < 0x4000);
    constants();
    sigset_t none;
    sigemptyset(&none);
    install(0, none);
    constants();
    TRY("null load", load(NULL));
    TRY("load below a page", load((const int *)0xffc));

    TRY("strlen null", printf("%d\n", (int)strlen(null)));
    TRY("memcpy from null", memcpy(page, null, 64));
    TRY("memcpy to null", memcpy(null, page, 64));
    TRY("strcmp null", printf("%d\n", strcmp("a", null)));
    TRY("sqrt then null", load((const int *)(uint32_t)(strlen("four") * 4)));
    memset(page, 'x', 0x4000);
    mprotect(page, 0x4000, PROT_NONE);
    TRY("memset closed", memset(page, 'y', 4096));
    TRY("strlen closed", printf("%d\n", (int)strlen((char *)page + 0x100)));
    repair = 1;
    seen = 0;
    memset(page + 16, 'z', 100);
    printf("repaired %d %c%c%c\n", seen, page[15], page[16], page[116]);
    mprotect(page, 0x4000, PROT_READ);
    memcpy(page + 0x1f0, "hello", 6);
    printf("repaired %d %s\n", seen, page + 0x1f0);
    mprotect(page, 0x4000, PROT_NONE);
    int number = 0;
    sscanf("  42", "%d", &number);
    char line[64];
    sprintf(line, "%.5s %d", (char *)page + 0x1f0, number);
    printf("repaired %d %s\n", seen, line);
    repair = 0;

    CFRunLoopTimerContext context = {0, (void *)"one", NULL, NULL, NULL};
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() - 1, 1000, 0, 0, timer, &context);
    CFRunLoopAddTimer(CFRunLoopGetCurrent(), t, kCFRunLoopDefaultMode);
    TRY("in a timer", CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false));
    CFRunLoopTimerInvalidate(t);
    CFRelease(t);
    Thing *thing = [[Thing alloc] init], *other = [[Thing alloc] init];
    [[NSNotificationCenter defaultCenter] addObserver:thing selector:@selector(fire:) name:@"Fire" object:nil];
    TRY("in a notification", [[NSNotificationCenter defaultCenter] postNotificationName:@"Fire" object:nil]);
    NSArray *things = [NSArray arrayWithObjects:other, nil];
    TRY("in isEqual:", printf("%d\n", [things containsObject:thing]));
    int list[6] = {5, 3, 4, 1, 2, 0};
    TRY("in a comparison", qsort(list, 6, sizeof(int), compare));

    sort_list(0);
    TRY("in a sort", sort_list(2));
    TRY("exception", sort_list(1));
    TRY("after it", load((const int *)28));
    TRY("in a sort again", sort_list(2));
    sort_list(0);

    seen = 0;
    for (int k = 0; k < 2000; ++k) {
        volatile int kept = k;
        if (!sigsetjmp(back, 1)) load((const int *)(k & 0xffc));
        if (kept != k) printf("lost %d\n", k);
    }
    printf("faults %d\n", seen);

    seen = 0;
    for (int k = 0; k < 3000; ++k) {
        volatile int kept = k;
        if (!sigsetjmp(back, 1)) seen += strlen(null + (k & 0xffc));
        if (!sigsetjmp(back, 1)) qsort(list, 6, sizeof(int), compare);
        if (kept != k) printf("lost %d\n", k);
    }
    printf("faults %d\n", seen);
    printf("jumped out of a callback %d\n", jump_out(5));

    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = nesting;
    a.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaddset(&a.sa_mask, SIGUSR1);
    sigaddset(&a.sa_mask, SIGFPE);
    sigaction(SIGBUS, &a, NULL);
    TRY("nested without defer", load(NULL));
    sigset_t now;
    sigprocmask(SIG_BLOCK, NULL, &now);
    printf("deepest %d, blocked after: bus %d fpe %d usr1 %d\n", deepest, sigismember(&now, SIGBUS), sigismember(&now, SIGFPE), sigismember(&now, SIGUSR1));
    install(0, none);

    fflush(stdout);
    pid_t child = fork();
    if (!child) {
        TRY("in a child", load((const int *)32));
        printf("child constants %x %d\n", words[4], choose(2));
        fflush(stdout);
        _exit(9);
    }
    int status = 0;
    waitpid(child, &status, 0);
    printf("child returned %d\n", WEXITSTATUS(status));
    TRY("after the child", load((const int *)36));

    uint32_t sum = 0;
    for (int k = 0; k < 20000; ++k) sum += *(const volatile uint32_t *)&words[k & 15] + (uint32_t)choose(k % 3);
    printf("many constants %x\n", sum);

    TRY("store null", *(volatile int *)4 = 1);
    printf("patched %d\n", call_patched());
    int r = mprotect((void *)((uint32_t)patched & ~0xfffu), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
    if (!r) patched[1] = 8;
    printf("patched %d after %d\n", call_patched(), r);
    constants();
    TRY("divide", divide(1, 0));
    signal(SIGSEGV, SIG_DFL);
    signal(SIGBUS, SIG_DFL);
    signal(SIGFPE, SIG_DFL);
    printf("done\n");
    [pool release];
    return 0;
}
