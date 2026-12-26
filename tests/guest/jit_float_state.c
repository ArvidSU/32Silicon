#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile int ready, stop;

static void *spin(void *arg)
{
    static const double one = 1.0;
    __asm__ volatile("movsd %0, %%xmm7\n"
                     "xorpd %%xmm6, %%xmm6\n"
                     "xorl %%eax, %%eax\n"
                     "movl $1, %1\n"
                     "1: addsd %%xmm7, %%xmm6\n"
                     "incl %%eax\n"
                     "cmpl $0, %2\n"
                     "je 1b\n"
                     :
                     : "m"(one), "m"(ready), "m"(stop)
                     : "eax", "xmm6", "xmm7", "memory");
    return arg;
}

int main(void)
{
    pthread_t thread;
    pthread_create(&thread, NULL, spin, NULL);
    while (!ready) usleep(1000);
    usleep(50000);
    mach_port_t port = pthread_mach_thread_np(thread);
    thread_suspend(port);
    x86_thread_state32_t regs;
    x86_float_state32_t fpu;
    mach_msg_type_number_t count = x86_THREAD_STATE32_COUNT;
    kern_return_t r1 = thread_get_state(port, x86_THREAD_STATE32, (thread_state_t)&regs, &count);
    count = x86_FLOAT_STATE32_COUNT;
    kern_return_t r2 = thread_get_state(port, x86_FLOAT_STATE32, (thread_state_t)&fpu, &count);
    double v;
    memcpy(&v, &fpu.__fpu_xmm6, sizeof(v));
    double diff = v - (double)regs.__eax;
    printf("states %d %d, loop ran %d, xmm6 matches eax %d\n", r1, r2, regs.__eax > 1000, diff >= -1 && diff <= 1);
    thread_resume(port);
    stop = 1;
    pthread_join(thread, NULL);
    return 0;
}
