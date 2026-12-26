#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>

/* Two operands that must be aligned, off one register, which may change between them: each faults exactly when its own
   address is not a multiple of 16, whatever the first one showed. */
static uint8_t data[256] __attribute__((aligned(16)));
static uint8_t *code;
static sigjmp_buf back;
static volatile uint32_t where;

static void handler(int sig, siginfo_t *info, void *context)
{
    (void)sig, (void)info;
    where = ((ucontext_t *)context)->uc_mcontext->__ss.__eip;
    siglongjmp(back, 1);
}

static int stops(uint8_t *base)
{
    if (sigsetjmp(back, 1)) return where - (uint32_t)code == 0 ? 1 : 2;
    __asm__ volatile("call *%1" : : "D"(base), "r"(code) : "xmm0", "memory", "cc");
    return 0;
}

int main(void)
{
    static const int8_t moves[] = {0, 4, 8, 12, 16, -16, -4, -8};
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = handler;
    action.sa_flags = SA_SIGINFO;
    sigaction(SIGBUS, &action, NULL);
    sigaction(SIGSEGV, &action, NULL);
    uint8_t *buffer = mmap(NULL, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
    unsigned wrong = 0, count[3] = {0, 0, 0};
    for (unsigned a = 0; a < 8; ++a)
        for (unsigned b = 0; b < 8; ++b)
            for (unsigned add = 0; add < 4; ++add) {
                uint8_t bytes[] = {0x0f, 0x28, 0x47, (uint8_t)moves[a], 0x83, 0xc7, (uint8_t)(4 * add), 0x0f, 0x58, 0x47, (uint8_t)moves[b], 0xc3};
                code = buffer + 16 * (4 * (8 * a + b) + add);
                if (!add) memmove(bytes + 4, bytes + 7, 5);
                memcpy(code, bytes, sizeof(bytes));
                for (int skew = 0; skew < 48; skew += 4) {
                    int want = (skew + moves[a]) & 15 ? 1 : (skew + (int)(4 * add) + moves[b]) & 15 ? 2 : 0;
                    wrong += stops(data + 64 + skew) != want;
                    ++count[want];
                }
            }
    printf("%u run, %u stop at the first, %u at the second, %u wrong\n", count[0], count[1], count[2], wrong);
    return 0;
}
