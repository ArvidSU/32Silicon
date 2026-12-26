#include <stdarg.h>
#include <stdint.h>

typedef struct {
    uint32_t onstack, sigmask, stack_base, stack_size, stack_flags, link, mcsize, mcontext;
    uint32_t trap[3];
    uint32_t eax, ebx, ecx, edx, edi, esi, ebp, esp, ss, eflags, eip, cs, ds, es, fs, gs;
} context;

int sigprocmask(int how, const uint32_t *set, uint32_t *old);
void *pthread_self(void);
unsigned long pthread_get_stacksize_np(void *thread);
void s32_context_done(void);

__attribute__((visibility("hidden"))) void s32_context_describe(context *c, uint32_t sp)
{
    c->stack_base = sp;
    c->stack_size = (uint32_t)pthread_get_stacksize_np(pthread_self());
    c->stack_flags = 0;
    c->mcontext = (uint32_t)(uintptr_t)c->trap;
    sigprocmask(1, 0, &c->sigmask);
}

void makecontext(context *c, void (*function)(void), int count, ...)
{
    uint32_t *sp = (uint32_t *)(uintptr_t)((c->stack_base + c->stack_size - 4 * (uint32_t)count) & ~15u);
    va_list ap;
    va_start(ap, count);
    for (int k = 0; k < count; ++k) sp[k] = va_arg(ap, uint32_t);
    va_end(ap);
    *--sp = (uint32_t)(uintptr_t)s32_context_done;
    c->esp = (uint32_t)(uintptr_t)sp;
    c->eip = (uint32_t)(uintptr_t)function;
    c->esi = (uint32_t)(uintptr_t)c;
    c->ebp = 0;
}
