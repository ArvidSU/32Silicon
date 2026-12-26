// target: 10.7
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>

__thread int counter = 42;
__thread char buffer[64];
__thread double scale = 1.5;

static int edx_kept(void)
{
    int edx;
    __asm__ volatile("movl $0x12345678, %%edx\n\t"
                     "movl _counter@TLVP, %%eax\n\t"
                     "calll *(%%eax)\n\t"
                     "movl %%edx, %0" : "=r"(edx) : : "eax", "ecx", "edx", "memory");
    return edx == 0x12345678;
}

static void *worker(void *arg)
{
    int id = (int)(long)arg;
    int ok = edx_kept() && edx_kept();
    ok &= counter == 42 && buffer[0] == 0 && buffer[63] == 0 && scale == 1.5;
    int *first = &counter;
    counter += id;
    buffer[0] = (char)('a' + id);
    for (int k = 0; k < 1000; ++k) sched_yield();
    ok &= counter == 42 + id && buffer[0] == 'a' + id && first == &counter;
    return (void *)(long)ok;
}

int main(void)
{
    counter = 100;
    strcpy(buffer, "main");
    int *mine = &counter;
    pthread_t threads[4];
    for (long k = 0; k < 4; ++k) pthread_create(&threads[k], NULL, worker, (void *)(k + 1));
    int all = 1;
    for (int k = 0; k < 4; ++k) {
        void *result;
        pthread_join(threads[k], &result);
        all &= result != NULL;
    }
    printf("threads ok %d\n", all);
    printf("main kept %d %s %d\n", counter, buffer, mine == &counter);
    printf("edx kept %d\n", edx_kept());
    return 0;
}
