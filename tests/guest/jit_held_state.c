#include <mach/mach.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* thread_get_state on a thread stopped where only its own registers hold what it computed: ebx says which values must be
   there. */
static volatile int ready, stop;
static const uint32_t v[4] __attribute__((aligned(16))) = {0x11111111, 0x22222222, 0x33333333, 0x44444444};
static const uint64_t bytes = 0x0102030405060708;
static const double a = 1.5, b = -0.3125;

#define WORK ".rept 14\n leal 3(%%ecx,%%ecx,2), %%ecx\n .endr\n"

static void *spin(void *arg)
{
    __asm__ volatile("pushl %%ebx\n xorl %%ebx, %%ebx\n movl $1, %1\n"
                     "1: movaps %0, %%xmm0\n pxor %%xmm1, %%xmm1\n paddd %%xmm1, %%xmm1\n"
                     " movaps %%xmm0, %%xmm1\n paddd %%xmm0, %%xmm0\n movaps %%xmm1, %%xmm2\n movl $1, %%ebx\n" WORK
                     " xorl %%ebx, %%ebx\n pxor %%xmm1, %%xmm1\n"
                     " fninit\n fldl %3\n faddl %3\n fldl %4\n fxch\n movl $2, %%ebx\n" WORK
                     " xorl %%ebx, %%ebx\n fstp %%st(0)\n fstp %%st(0)\n"
                     " movq %5, %%mm3\n paddb %%mm3, %%mm3\n movq %%mm3, %%mm5\n movl $3, %%ebx\n" WORK
                     " xorl %%ebx, %%ebx\n pxor %%mm3, %%mm3\n emms\n"
                     " cmpl $0, %2\n je 1b\n popl %%ebx"
                     : : "m"(v), "m"(ready), "m"(stop), "m"(a), "m"(b), "m"(bytes)
                     : "ecx", "xmm0", "xmm1", "xmm2", "mm3", "mm5", "st", "st(1)", "memory", "cc");
    return arg;
}

static double real(const void *reg)
{
    long double x;
    memcpy(&x, reg, 10);
    return (double)x;
}

int main(void)
{
    pthread_t thread;
    pthread_create(&thread, NULL, spin, NULL);
    while (!ready) usleep(1000);
    usleep(50000);
    mach_port_t port = pthread_mach_thread_np(thread);
    unsigned seen[4] = {0}, wrong[4] = {0};
    for (int k = 0; k < 200000 && (seen[1] < 200 || seen[2] < 200 || seen[3] < 200); ++k) {
        x86_thread_state32_t regs;
        x86_float_state32_t fpu;
        thread_suspend(port);
        mach_msg_type_number_t count = x86_THREAD_STATE32_COUNT;
        thread_get_state(port, x86_THREAD_STATE32, (thread_state_t)&regs, &count);
        count = x86_FLOAT_STATE32_COUNT;
        thread_get_state(port, x86_FLOAT_STATE32, (thread_state_t)&fpu, &count);
        thread_resume(port);
        unsigned at = regs.__ebx & 3;
        ++seen[at];
        if (at == 1) {
            uint32_t twice[4];
            for (int n = 0; n < 4; ++n) twice[n] = 2 * v[n];
            wrong[1] += memcmp(&fpu.__fpu_xmm0, twice, 16) || memcmp(&fpu.__fpu_xmm1, v, 16) || memcmp(&fpu.__fpu_xmm2, v, 16);
        } else if (at == 2) {
            wrong[2] += real(&fpu.__fpu_stmm0) != 2 * a || real(&fpu.__fpu_stmm1) != b || fpu.__fpu_fsw.__tos != 6 || fpu.__fpu_ftw != 0xc0;
        } else if (at == 3) {
            uint64_t twice = 2 * bytes;
            wrong[3] += memcmp(&fpu.__fpu_stmm3, &twice, 8) || memcmp(&fpu.__fpu_stmm5, &twice, 8) || fpu.__fpu_fsw.__tos || fpu.__fpu_ftw != 0xff;
        }
        for (volatile int n = 0; n < 300 + k * 7 % 900; ++n) {}
    }
    stop = 1;
    pthread_join(thread, NULL);
    static const char *const name[] = {"", "xmm", "x87", "mm"};
    for (int k = 1; k < 4; ++k) printf("%s: stopped there %s, wrong %u\n", name[k], seen[k] >= 200 ? "often" : "rarely", wrong[k]);
    return 0;
}
