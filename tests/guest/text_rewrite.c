#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

const unsigned char text_rewrite_pad[65536] = {1};

__asm__(".text\n"
        ".globl _value\n"
        "_value:\n"
        "movl $1, %eax\n"
        "ret\n"
        ".p2align 14\n"
        ".globl _value2\n"
        "_value2:\n"
        "movl $1, %eax\n"
        "ret\n");

int value(void);
int value2(void);

static volatile int ready;

static void set(int (*fn)(void), int v)
{
    uintptr_t page = (uintptr_t)fn & ~(uintptr_t)4095;
    mprotect((void *)page, 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
    int32_t imm = v;
    memcpy((unsigned char *)fn + 1, &imm, 4);
}

static void *worker(void *arg)
{
    long n = 0;
    while (value2() != 3) {
        ready = 1;
        ++n;
    }
    return arg;
}

int main(void)
{
    int sum = 0;
    for (int k = 0; k < 1000; ++k) sum += value();
    printf("before %d\n", sum / 1000);
    set(value, 2);
    sum = 0;
    for (int k = 0; k < 1000; ++k) sum += value();
    printf("after %d\n", sum / 1000);
    pthread_t thread;
    pthread_create(&thread, NULL, worker, NULL);
    while (!ready) usleep(1000);
    usleep(20000);
    set(value2, 3);
    pthread_join(thread, NULL);
    printf("thread saw 3\n");
    return 0;
}
