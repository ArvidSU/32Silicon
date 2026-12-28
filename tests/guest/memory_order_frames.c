#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Functions that copy esp, for a buffer of variable size or a structure passed by value. Each of the first ones writes
   data and then a flag on its stack. Another thread has the address of both, though the code comes close to showing that
   nobody has: they keep their order. */

struct line { volatile uint32_t v; uint32_t pad[31]; };

static struct line source[4] __attribute__((aligned(128)));
static struct line tail __attribute__((aligned(128)));
static volatile uint32_t *volatile told;
static uint32_t rounds;

typedef void writer(struct line *source, volatile uint32_t *volatile *tell, volatile uint32_t *seen, uint32_t rounds);

/* 8(%ebp) to 20(%ebp): the arguments */
#define FUNCTION(name, body)                                                                                           \
    writer name;                                                                                                       \
    __asm__(".text\n.p2align 4\n.globl _" #name "\n_" #name ":\n"                                                      \
            "pushl %ebp\n movl %esp, %ebp\n pushl %ebx\n pushl %edi\n pushl %esi\n subl $1036, %esp\n" body            \
            "leal -12(%ebp), %esp\n popl %esi\n popl %edi\n popl %ebx\n popl %ebp\n ret\n");
#define TELL(reg) "movl 12(%ebp), %edx\n movl " reg ", (%edx)\n"
/* for each number: the data 256 bytes above the flag, then the flag, no more than seven ahead of the reader. The word
   beside the flag is written before and after, which keeps the flag's line busy: the data often gets there last then,
   if nothing orders the two. */
#define BESIDE(base, at) "movl $20, %esi\n 6: movl %esi, " #at "+4(" base ")\n decl %esi\n jne 6b\n"
#define WRITE(space, base, at)                                                                                         \
    "movl $1, %ecx\n"                                                                                                  \
    "1: movl 16(%ebp), %edx\n movl %ecx, %eax\n subl (%edx), %eax\n cmpl $7, %eax\n ja 1b\n"                           \
    BESIDE(base, at) space " movl %ecx, " #at "+256(" base ")\n movl %ecx, " #at "(" base ")\n" BESIDE(base, at)        \
    "incl %ecx\n cmpl 20(%ebp), %ecx\n jbe 1b\n"                                                                       \
    "movl 16(%ebp), %edx\n 2: movl (%edx), %eax\n cmpl 20(%ebp), %eax\n jne 2b\n"
#define START(base, at) "movl $0, " #at "(" base ")\n movl $0, " #at "+256(" base ")\n"
#define BUFFER "movl $2048, %ecx\n movl %esp, %ebx\n subl %ecx, %ebx\n movl %ebx, %esp\n"
#define COPY(after) "leal 8(%esp), %edi\n movl $128, %ecx\n movl 8(%ebp), %esi\n" after "rep movsl\n"

/* the start of the buffer, through esp */
FUNCTION(buffer_start, BUFFER START("%esp", 0) TELL("%ebx") WRITE("", "%esp", 0))
/* the same, where only another way there makes space first */
FUNCTION(buffer_jump, BUFFER START("%esp", 0) TELL("%ebx") WRITE("testl %ecx, %ecx\n jne 3f\n subl $512, %esp\n 3:", "%esp", 0))
/* the same, where a call takes back the space that was made */
FUNCTION(buffer_call, BUFFER START("%esp", 0) TELL("%ebx") WRITE("pushl %ecx\n subl $508, %esp\n call _gives_back\n", "%esp", 0))
__asm__(".p2align 4\n_gives_back:\n movl (%esp), %eax\n addl $516, %esp\n jmp *%eax\n");
/* a buffer made from ebp, which a jump into the code that makes it leads to: it holds the variables */
FUNCTION(buffer_inside, "leal (%ebp), %ebx\n movl $512, %ecx\n testl %ecx, %ecx\n jne 3f\n"
         "movl %esp, %ebx\n 3: subl %ecx, %ebx\n movl %ebx, %esp\n" START("%ebp", -512) TELL("%ebx") WRITE("", "%ebp", -512))
/* a variable */
FUNCTION(buffer_variable, BUFFER "leal -512(%ebp), %esi\n" START("%ebp", -512) TELL("%esi") WRITE("", "%ebp", -512))
FUNCTION(copy_variable, COPY("") "leal -512(%ebp), %edi\n" START("%ebp", -512) TELL("%edi") WRITE("", "%ebp", -512))
/* the copy, whose address is still used after it, on one of two ways */
FUNCTION(copy_after, COPY("") "cmpl $0, 20(%ebp)\n jne 3f\n movl $0, %edi\n 3: subl $512, %edi\n" START("%esp", 8)
         TELL("%edi") WRITE("", "%esp", 8))
/* and before it */
FUNCTION(copy_before, COPY("movl %edi, %ebx\n") "movl $0, %edi\n" START("%esp", 8) TELL("%ebx") WRITE("", "%esp", 8))

static void *read_flags(void *a)
{
    while (!told) {}
    volatile uint32_t *flag = told;
    uint32_t bad = 0;
    for (uint32_t last = 0; last < rounds;) {
        uint32_t v = *flag, data = flag[64];
        if (v == last) continue;
        if (data < v) ++bad;
        tail.v = last = v;
    }
    *(uint32_t *)a = bad;
    return a;
}

/* what compilers make of a structure passed by value and an array of variable size */
struct big { uint32_t v[33]; };

static __attribute__((noinline)) uint32_t take(uint32_t first, struct big b, uint32_t *last)
{
    uint32_t sum = first;
    for (int k = 0; k < 33; ++k) sum = sum * 3 + b.v[k];
    *last += sum;
    return sum;
}

static __attribute__((noinline)) uint32_t give(struct big *b, uint32_t n)
{
    uint32_t many[n], last = n;
    memset(many, 0, sizeof(many));
    for (uint32_t k = 0; k < n; ++k) {
        b->v[k % 33] += k;
        many[k] = take(k, *b, &last);
    }
    for (uint32_t k = 0; k < n; ++k) last = last * 5 + many[k];
    return last;
}

static void *give_often(void *a)
{
    struct big b;
    uint32_t sum = 0;
    for (uint32_t k = 0; k < 33; ++k) b.v[k] = k * k;
    for (uint32_t k = 1; k < 400; ++k) sum += give(&b, k);
    *(uint32_t *)a = sum;
    return a;
}

int main(int argc, char **argv)
{
    static const struct { const char *name; writer *run; } cases[] = {
        {"the start of a buffer", buffer_start},       {"after a jump past the space", buffer_jump},
        {"after a call that takes it", buffer_call},   {"a buffer around a variable", buffer_inside},
        {"a variable above a buffer", buffer_variable}, {"a variable above a copy", copy_variable},
        {"a copy used later", copy_after},             {"a copy used before", copy_before},
    };
    rounds = argc > 1 ? (uint32_t)atoi(argv[1]) : 300000;
    for (unsigned k = 0; k < sizeof(cases) / sizeof(*cases); ++k) {
        uint32_t bad = 0;
        pthread_t t;
        told = NULL;
        tail.v = 0;
        pthread_create(&t, NULL, read_flags, &bad);
        cases[k].run(source, &told, &tail.v, rounds);
        pthread_join(t, NULL);
        printf("%s: %u stale\n", cases[k].name, bad);
    }
    uint32_t sums[4];
    pthread_t threads[4];
    for (int k = 0; k < 4; ++k) pthread_create(&threads[k], NULL, give_often, &sums[k]);
    for (int k = 0; k < 4; ++k) pthread_join(threads[k], NULL);
    printf("by value: %08x %d\n", sums[0], sums[0] == sums[1] && sums[1] == sums[2] && sums[2] == sums[3]);
    return 0;
}
