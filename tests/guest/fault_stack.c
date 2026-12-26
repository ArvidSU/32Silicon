// sdk: 10.6
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

// x87, MMX and SSE code whose last access faults, with values, a rounding, stale slots or register moves still to be
// written: the handler must see the state the same code has when it stops there, and the code must end as it does on good
// memory. SSE accesses that must be aligned also fault for not being it.
static uint8_t input[512] __attribute__((aligned(16)));
uint8_t start[512] __attribute__((aligned(16))), stopped[512] __attribute__((aligned(16))), finished[512] __attribute__((aligned(16)));
uint32_t outside_esp;
static uint8_t seen[512];
enum { SIDE = 0x4000 };
static uint8_t *page;
static int faults;
static unsigned skewed;

__asm__(".text\n.globl _run_probe\n_run_probe:\n movl 4(%esp),%eax\n movl 8(%esp),%edx\n movl 12(%esp),%ecx\n pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
        " movl %esp,_outside_esp\n movl %edx,%edi\n movl %ecx,%esi\n fxrstor _start\n jmp *%eax\n"
        ".globl _stop\n_stop:\n fxsave _stopped\n jmp 1f\n"
        ".globl _finish\n_finish:\n fxsave _finished\n1:\n movl _outside_esp,%esp\n fninit\n pushl $0x1f80\n ldmxcsr (%esp)\n addl $4,%esp\n cld\n"
        " popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret\n");
extern void run_probe(void (*code)(void), const void *edi, const void *esi);

#define PROBE(name, before, access, after)                                                                             \
    __asm__(".text\n.globl _" #name ",_" #name "_stop\n"                                                               \
            "_" #name ":\n" before "\n" access "\n" after "\n jmp _finish\n"                                             \
            "_" #name "_stop:\n" before "\n jmp _stop\n");                                                              \
    extern void name(void);                                                                                             \
    extern void name##_stop(void);

PROBE(p0, "fldl (%esi)\n fldl 8(%esi)\n fmul %st(1),%st\n fadd %st,%st(1)", "fldl (%edi)", "faddp\n fstpl 64(%esi)")
PROBE(p1, "fldl (%esi)\n fldl 8(%esi)\n faddp\n fldl 16(%esi)\n fsts 72(%esi)", "fstpl (%edi)", "fstps 64(%esi)")
PROBE(p2, "fldl (%esi)\n fsts 72(%esi)", "fildl (%edi)", "faddp\n fistpl 64(%esi)")
PROBE(p3, "fldl (%esi)\n fldl 16(%esi)\n fistl 72(%esi)", "movl (%edi),%ecx", "fistpl 76(%esi)\n fstpl 64(%esi)")
PROBE(p4, "fldl (%esi)\n fldl 16(%esi)\n fxch\n fchs\n fld %st(1)", "fistpl (%edi)", "fcompp\n fnstsw %ax\n movw %ax,64(%esi)")
PROBE(p5, "fldl 24(%esi)\n fldl 16(%esi)\n fcomi %st(1),%st\n fstp %st(1)", "faddl (%edi)", "fstpl 64(%esi)")
PROBE(p6, "fld1\n fldpi\n fldl2e\n fstp %st(0)\n fstp %st(0)", "fldl (%edi)", "faddp\n fstpl 64(%esi)")
PROBE(p7, "movq (%esi),%mm0\n movq 8(%esi),%mm3\n paddw %mm0,%mm3\n pxor %mm5,%mm5", "movq (%edi),%mm6", "paddb %mm6,%mm3\n movq %mm3,64(%esi)")
PROBE(p8, "movq (%esi),%mm1\n psrlw $3,%mm1\n movq %mm1,%mm7", "movq %mm7,(%edi)", "movq %mm1,64(%esi)\n emms")
PROBE(p9, "movq (%esi),%mm1\n movq %mm1,%mm2\n emms\n fldl 8(%esi)\n fmull 16(%esi)", "fstpl (%edi)", "fldz\n fstpl 64(%esi)")
PROBE(p10, "fldl (%esi)\n fldl 8(%esi)\n fmulp\n movaps 32(%esi),%xmm1\n addps %xmm1,%xmm1", "movups (%edi),%xmm2", "fstpl 64(%esi)")
PROBE(p11, "fldl 8(%esi)\n frndint\n fldl 16(%esi)\n fabs\n fsqrt", "fcomps (%edi)", "fstpl 64(%esi)")
PROBE(p12, "fldl (%esi)\n fldl 8(%esi)\n fmulp", "fldl -4(%edi)", "faddp\n fstpl 64(%esi)")
PROBE(p13, "fldl (%esi)\n fldl 8(%esi)\n fadd %st,%st(1)", "fstpl -4(%edi)", "fstpl 64(%esi)")
/* a load after a loop */
PROBE(l0, "fldz\n fld1\n movl $2,%ecx\n leal -16(%edi),%edx\n1:\n fldl (%edx)\n fmul %st(1),%st\n faddp %st,%st(2)\n fsqrt\n addl $8,%edx\n decl %ecx\n jnz 1b",
      "2: fldl (%edx)", " fmul %st(1),%st\n faddp %st,%st(2)\n fstp %st(0)\n fstpl 64(%esi)")

PROBE(c0, "movaps 32(%esi),%xmm1\n addps %xmm1,%xmm1\n movaps %xmm1,%xmm2\n mulps %xmm1,%xmm1\n movaps %xmm2,%xmm5", "addps (%edi),%xmm2",
      "movups %xmm2,64(%esi)\n movups %xmm5,80(%esi)")
PROBE(c1, "movaps 32(%esi),%xmm1\n movaps %xmm1,%xmm3\n addps %xmm3,%xmm1\n movaps %xmm1,%xmm2\n movaps %xmm1,%xmm4", "mulps (%edi),%xmm1",
      "movups %xmm1,64(%esi)\n addps %xmm2,%xmm4\n movups %xmm4,80(%esi)")
PROBE(c2, "movsd (%esi),%xmm0\n movsd 8(%esi),%xmm3\n addsd %xmm3,%xmm0\n movapd %xmm0,%xmm1\n movapd %xmm3,%xmm7", "addsd (%edi),%xmm0",
      "movups %xmm0,64(%esi)\n movups %xmm1,80(%esi)")
PROBE(c3, "movaps 32(%esi),%xmm1\n shufps $0,%xmm1,%xmm1\n movaps %xmm1,%xmm6\n movaps %xmm6,%xmm0", "movaps %xmm6,(%edi)",
      "rsqrtps %xmm0,%xmm0\n movups %xmm0,64(%esi)")
PROBE(c4, "movaps %xmm2,%xmm1\n mulsd (%esi),%xmm2\n movapd %xmm2,%xmm6", "xorps (%edi),%xmm2", "movups %xmm2,64(%esi)")

extern void loop0(void), loop1(void), loop2(void), loop3(void);
/* one block that branches to itself: rounds 0 to 2 load below the page, round 3 on it */
__asm__(".text\n.globl _loop0,_loop1,_loop2,_loop3\n"
        "_loop0:\n fldz\n fldl 8(%esi)\n leal -24(%edi),%edx\n movl $6,%ecx\n"
        "1: fldl (%edx)\n fmul %st(1),%st\n faddp %st,%st(2)\n fxch\n fxch\n addl $8,%edx\n decl %ecx\n jnz 1b\n"
        " fstpl 64(%esi)\n fstpl 72(%esi)\n jmp _finish\n"
        "_loop1:\n movq (%esi),%mm0\n pxor %mm5,%mm5\n leal -24(%edi),%edx\n movl $6,%ecx\n"
        "1: movq (%edx),%mm1\n paddw %mm0,%mm1\n paddd %mm1,%mm5\n psrlw $1,%mm0\n addl $8,%edx\n decl %ecx\n jnz 1b\n"
        " movq %mm5,64(%esi)\n jmp _finish\n"
        "_loop2:\n fldl (%esi)\n leal -12(%edi),%edx\n movl $6,%ecx\n"
        "1: fld %st(0)\n fmuls 40(%esi)\n fistpl (%edx)\n fadds 44(%esi)\n addl $4,%edx\n decl %ecx\n jnz 1b\n"
        " fstpl 64(%esi)\n jmp _finish\n"
        "_loop3:\n movaps 32(%esi),%xmm3\n fldl (%esi)\n leal -24(%edi),%edx\n movl $6,%ecx\n"
        "1: addps %xmm3,%xmm3\n fadds 44(%esi)\n fsts 64(%esi)\n fstl (%edx)\n addl $8,%edx\n decl %ecx\n jnz 1b\n"
        " fstpl 64(%esi)\n movups %xmm3,72(%esi)\n jmp _finish\n");

static void handler(int number, siginfo_t *info, void *context)
{
    ucontext_t *uc = context;
    memcpy(seen, &uc->uc_mcontext->__fs.__fpu_fcw, 288);
    uc->uc_mcontext->__ss.__edi -= skewed;
    mprotect(page, SIDE, PROT_READ | PROT_WRITE);
    ++faults;
    (void)number;
    (void)info;
}

static uint32_t rng;
static uint32_t rnd(void) { return rng = rng * 1664525u + 1013904223u, rng ^ (rng >> 13); }

static void fill(unsigned run)
{
    rng = run * 7919 + 5;
    double *d = (double *)(void *)input;
    float *f = (float *)(void *)(input + 32);
    memset(input, 0, sizeof(input));
    for (int k = 0; k < 4; ++k) d[k] = (double)(int32_t)rnd() / 65536.0 + 0.1;
    for (int k = 0; k < 4; ++k) f[k] = (float)(rnd() % 1000) / 16.0f;
    f[2] = 3.75f;
    f[3] = 0.33f;
    for (int k = 0; k < 40; ++k) ((double *)(void *)(page - 160))[k] = (double)(int32_t)rnd() / 4096.0;
    __asm__ volatile("fninit\n fxsave %0" : "=m"(start));
    for (int k = 0; k < 128; ++k) start[160 + k] = (uint8_t)rnd();
}

/* the image without fields 32Silicon and processors leave to the last instruction's address */
static int same(const uint8_t *a, const uint8_t *b, const char *name, const char *what, unsigned run)
{
    int bad = memcmp(a, b, 5) || memcmp(a + 160, b + 160, 128);
    for (int k = 0; k < 8; ++k) bad |= memcmp(a + 32 + 16 * k, b + 32 + 16 * k, 10) != 0;
    if (!bad) return 1;
    printf("%s, run %u: %s differs\n", name, run, what);
    printf("  cw %02x%02x %02x%02x sw %02x%02x %02x%02x tags %02x %02x\n", a[1], a[0], b[1], b[0], a[3], a[2], b[3], b[2], a[4], b[4]);
    for (int k = 0; k < 8; ++k)
        if (memcmp(a + 32 + 16 * k, b + 32 + 16 * k, 10)) printf("  st(%d)\n", k);
    for (int k = 0; k < 8; ++k)
        if (memcmp(a + 160 + 16 * k, b + 160 + 16 * k, 16)) printf("  xmm%d\n", k);
    return 0;
}

int main(void)
{
    static const struct { const char *name; void (*code)(void), (*stop)(void); } probes[] = {
        {"load into a full expression", p0, p0_stop}, {"store after a rounded store", p1, p1_stop},
        {"integer load after a rounded store", p2, p2_stop}, {"plain load after a rounded integer", p3, p3_stop},
        {"integer store after an exchange", p4, p4_stop}, {"add after a compare", p5, p5_stop},
        {"load over popped values", p6, p6_stop}, {"mm load", p7, p7_stop}, {"mm store", p8, p8_stop},
        {"store after emms", p9, p9_stop}, {"xmm load", p10, p10_stop}, {"compare after a rounding", p11, p11_stop},
        {"load across a page boundary", p12, p12_stop}, {"store across a page boundary", p13, p13_stop},
        {"load after a loop", l0, l0_stop}, {"loop with a sum", loop0, NULL}, {"loop with mm registers", loop1, NULL},
        {"loop with integer stores", loop2, NULL}, {"loop with stores", loop3, NULL},
        {"copies of a sum", c0, c0_stop}, {"copies of the register written", c1, c1_stop}, {"scalar copies", c2, c2_stop},
        {"store of a copy", c3, c3_stop}, {"copy of a scalar result", c4, c4_stop},
    };
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = handler;
    action.sa_flags = SA_SIGINFO;
    sigaction(SIGBUS, &action, NULL);
    sigaction(SIGSEGV, &action, NULL);
    page = mmap(NULL, 4 * SIDE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    page += 2 * SIDE - ((uint32_t)page & (SIDE - 1));
    for (unsigned k = 0; k < sizeof(probes) / sizeof(probes[0]); ++k) {
        int good = 1;
        for (unsigned run = 0; run < 6; ++run) {
            uint8_t want[512], out[96], below[160];
            fill(run);
            run_probe(probes[k].code, page, input);
            memcpy(want, finished, 512);
            memcpy(out, input + 64, 96);
            memcpy(below, page - 32, 160);
            if (probes[k].stop) {
                fill(run);
                run_probe(probes[k].stop, page, input);
            }
            fill(run);
            faults = 0;
            skewed = run & 1 && (probes[k].code == c0 || probes[k].code == c1 || probes[k].code == c3 || probes[k].code == c4) ? 4 : 0;
            if (!skewed) mprotect(page, SIDE, PROT_NONE);
            run_probe(probes[k].code, page + skewed, input);
            if (faults != 1) printf("%s, run %u: %d faults\n", probes[k].name, run, faults), good = 0;
            if (probes[k].stop) good &= same(stopped, seen, probes[k].name, "the state at the fault", run);
            good &= same(want, finished, probes[k].name, "the state at the end", run);
            if (memcmp(out, input + 64, 96) || memcmp(below, page - 32, 160)) printf("%s, run %u: memory differs\n", probes[k].name, run), good = 0;
        }
        printf("%s: %s\n", probes[k].name, good ? "ok" : "WRONG");
    }
    return 0;
}
