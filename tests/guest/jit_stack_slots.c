#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Pushes, pops, calls and frames through a stack pointer that moved by a constant after an access below or above it,
   near and far: the translator reaches them from the address it has already computed. */

enum { MIDDLE = 8192, WORDS = 16384 };
static uint32_t area[WORDS], model[WORDS];
uint32_t entry, start, left, out[7], back;
uint32_t in[7] = {0xa0a0a0a0u, 0xc1c1c1c1u, 0xd2d2d2d2u, 0xb3b3b3b3u, 0xe4e4e4e4u, 0x51515151u, 0x71717171u};
enum { EAX, ECX, EDX, EBX, EBP, ESI, EDI };

#define BODY(name, by, text)                                                                                         \
    extern void name(void);                                                                                          \
    __asm__(".text\n.align 4, 0x90\n.globl _" #name "\n_" #name ": pushal\n movl %esp, _entry\n movl _in, %eax\n"    \
            " movl _in+4, %ecx\n movl _in+8, %edx\n movl _in+12, %ebx\n movl _in+16, %ebp\n movl _in+20, %esi\n"     \
            " movl _in+24, %edi\n movl _start, %esp\n jmp 1f\n1: movl %eax, 4(%esp)\n addl $" #by ", %esp\n" text    \
            "\n movl %esp, _left\n movl %eax, _out\n movl %ecx, _out+4\n movl %edx, _out+8\n movl %ebx, _out+12\n"   \
            " movl %ebp, _out+16\n movl %esi, _out+20\n movl %edi, _out+24\n movl _entry, %esp\n popal\n ret\n");

#define SHAPES(tag, by)                                                                                              \
    BODY(push1_##tag, by, "pushl %ecx")                                                                              \
    BODY(push2_##tag, by, "pushl %ecx\n pushl %edx")                                                                 \
    BODY(push3_##tag, by, "pushl %ecx\n pushl %edx\n pushl %ebx")                                                    \
    BODY(push7_##tag, by, "pushl %eax\n pushl %ecx\n pushl %edx\n pushl %ebx\n pushl %ebp\n pushl %esi\n pushl %edi") \
    BODY(pushi_##tag, by, "pushl $0x12345678\n pushl $0")                                                            \
    BODY(pushm_##tag, by, "pushl 8(%esp)\n pushl _in+4")                                                             \
    BODY(pop1_##tag, by, "popl %ecx")                                                                                \
    BODY(pop3_##tag, by, "popl %ecx\n popl %edx\n popl %ebx")                                                        \
    BODY(call_##tag, by, "call 2f\n nop\n2: popl _back\n pushl %ecx\n movl _back, %ecx\n movl -1(%ecx), %ecx")        \
    BODY(call_ret_##tag, by, "call 2f\n jmp 3f\n2: movl (%esp), %eax\n movl %eax, _back\n ret\n3: pushl %edx")       \
    BODY(frame_##tag, by, "pushl %ebp\n movl %esp, %ebp\n subl $40, %esp\n movl %ecx, -8(%ebp)\n leave\n pushl %ebx")

#define EVERY(X)                                                                                                     \
    X(p4, 4) X(p250, 250) X(p256, 256) X(p260, 260) X(p264, 264) X(p512, 512) X(p1030, 1030) X(p4092, 4092)          \
    X(p4100, 4100) X(p8000, 8000) X(p16384, 16384) X(p20000, 20000) X(m200, -200) X(m260, -260) X(m512, -512)        \
    X(m4096, -4096) X(m8000, -8000)

EVERY(SHAPES)

static uint32_t seen[7];

static void put(uint32_t at, uint32_t v) { memcpy((uint8_t *)model + (at - (uint32_t)area), &v, 4); }

static uint32_t get(uint32_t at)
{
    uint32_t v;
    memcpy(&v, (uint8_t *)model + (at - (uint32_t)area), 4);
    return v;
}

static int bad;

static void check(const char *shape, int by, uint32_t esp)
{
    int wrong = memcmp(area, model, sizeof(area)) != 0, regs = memcmp(out, seen, sizeof(out)) != 0;
    if (!wrong && !regs && left == esp) return;
    if (++bad > 20) return;
    printf("%s after %d:%s%s%s\n", shape, by, wrong ? " memory" : "", regs ? " registers" : "", left != esp ? " esp" : "");
}

static uint32_t begin(int by)
{
    for (int k = 0; k < WORDS; ++k) area[k] = model[k] = (uint32_t)k * 2654435761u;
    start = (uint32_t)&area[MIDDLE];
    put(start + 4, in[EAX]);
    memcpy(seen, in, sizeof(seen));
    return start + (uint32_t)by;
}

#define PUSH(v) (esp -= 4, put(esp, v))
#define POP(r) (seen[r] = get(esp), esp += 4)
#define RUN(shape, tag, by, steps)                                                                                   \
    do {                                                                                                             \
        uint32_t esp = begin(by);                                                                                    \
        shape##_##tag();                                                                                             \
        steps;                                                                                                       \
        check(#shape, by, esp);                                                                                      \
    } while (0);

#define RUNS(tag, by)                                                                                                \
    RUN(push1, tag, by, PUSH(in[ECX]))                                                                               \
    RUN(push2, tag, by, (PUSH(in[ECX]), PUSH(in[EDX])))                                                              \
    RUN(push3, tag, by, (PUSH(in[ECX]), PUSH(in[EDX]), PUSH(in[EBX])))                                               \
    RUN(push7, tag, by, for (int k = 0; k < 7; ++k) PUSH(in[k]))                                                     \
    RUN(pushi, tag, by, (PUSH(0x12345678), PUSH(0)))                                                                 \
    RUN(pushm, tag, by, uint32_t v = get(esp + 8); (PUSH(v), PUSH(in[ECX])))                                         \
    RUN(pop1, tag, by, POP(ECX))                                                                                     \
    RUN(pop3, tag, by, (POP(ECX), POP(EDX), POP(EBX)))                                                               \
    RUN(call, tag, by, (PUSH(in[ECX]), memcpy(&seen[ECX], (void *)(back - 1), 4)))                                   \
    RUN(call_ret, tag, by, (seen[EAX] = back, PUSH(back), esp += 4, PUSH(in[EDX])))                                  \
    RUN(frame, tag, by, (PUSH(in[EBP]), put(esp - 8, in[ECX]), esp += 4, PUSH(in[EBX])))

int main(void)
{
    for (int k = 0; k < 3; ++k) {
        EVERY(RUNS)
        printf("round %d: %d wrong\n", k, bad);
        fflush(stdout);
    }
    return 0;
}
