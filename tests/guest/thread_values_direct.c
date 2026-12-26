#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/sysctl.h>

static pthread_key_t key;
static int offset;

static void *direct(pthread_key_t k)
{
    void *value;
    __asm__ volatile("movl %%gs:(%1,%2,4), %0" : "=r"(value) : "r"(offset), "r"((int)k));
    return value;
}

static void *worker(void *argument)
{
    long ok = direct(key) == NULL;
    pthread_setspecific(key, argument);
    ok &= direct(key) == argument && pthread_getspecific(key) == argument;
    pthread_setspecific(key, NULL);
    ok &= direct(key) == NULL;
    return (void *)ok;
}

int main(void)
{
    char release[64] = "";
    size_t size = sizeof(release);
    int name[] = {CTL_KERN, KERN_OSRELEASE};
    sysctl(name, 2, release, &size, NULL, 0);
    offset = atoi(release) < 11 ? 0x48 : 0;
    printf("layout before 10.7: %d\n", offset != 0);
    pthread_key_create(&key, NULL);
    pthread_setspecific(key, (void *)0x1234cafe);
    printf("main thread: %d\n", direct(key) == (void *)0x1234cafe);
    int good = 0;
    for (long k = 1; k <= 4; ++k) {
        pthread_t thread;
        void *result = NULL;
        pthread_create(&thread, NULL, worker, (void *)(k * 16));
        pthread_join(thread, &result);
        good += result != NULL;
    }
    printf("other threads: %d\n", good);
    printf("main thread unchanged: %d\n", direct(key) == (void *)0x1234cafe);
    return 0;
}
