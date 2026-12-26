// sdk: 10.6
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

static volatile int faults;

static void on_fault(int sig, siginfo_t *info, void *context)
{
    ++faults;
}

// f(a, b, out): out[0] = a; out[1] = b; if (a) return a + b; then a call or a jump to where nothing can be read
static int run(uint8_t *code, uint32_t target, int form)
{
    uint8_t *p = code;
    static const uint8_t head[] = {0x8b, 0x4c, 0x24, 0x0c, 0x8b, 0x44, 0x24, 0x04, 0x89, 0x01, 0x8b, 0x54, 0x24, 0x08,
                                   0x89, 0x51, 0x04, 0x01, 0xc2, 0x85, 0xc0};
    memcpy(p, head, sizeof(head));
    p += sizeof(head);
    if (form < 2) {
        *p++ = 0x75; // jne past the call
        *p++ = form ? 6 : 5;
    } else {
        *p++ = 0x0f; // je there
        *p++ = 0x84;
        uint32_t rel = target - (uint32_t)(p + 4);
        memcpy(p, &rel, 4);
        p += 4;
    }
    if (form == 0) {
        uint32_t rel = target - (uint32_t)(p + 5);
        *p++ = 0xe8;
        memcpy(p, &rel, 4);
        p += 4;
    } else if (form == 1) {
        *p++ = 0xff; // call *(target)
        *p++ = 0x15;
        memcpy(p, &target, 4);
        p += 4;
    }
    *p++ = 0x89;
    *p++ = 0xd0;
    *p++ = 0xc3;
    int wrong = 0;
    for (int k = 1; k <= 300; ++k) {
        int out[2] = {0, 0};
        int r = ((int (*)(int, int, int *))code)(k, 2 * k, out);
        wrong += r != 3 * k || out[0] != k || out[1] != 2 * k;
    }
    return wrong;
}

int main(void)
{
    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = on_fault;
    a.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &a, NULL);
    sigaction(SIGBUS, &a, NULL);
    uint8_t *code = mmap(NULL, 0x4000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_ANON | MAP_PRIVATE, -1, 0);
    uint8_t *closed = mmap(NULL, 0x8000, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);
    static const char *const names[] = {"call", "call through memory", "jump"};
    for (int form = 0; form < 3; ++form) {
        int wrong = run(code + 0x400 * form, (uint32_t)closed + 0x4004, form);
        printf("a %s that is not taken: %d wrong, %d faults\n", names[form], wrong, faults);
    }
    return 0;
}
