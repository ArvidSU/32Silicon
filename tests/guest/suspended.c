#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

static volatile int ran;

static void *body(void *argument)
{
    ran = 1;
    return (void *)42;
}

int main(void)
{
    pthread_t t;
    printf("create suspended: %d\n", pthread_create_suspended_np(&t, NULL, body, NULL));
    usleep(30000);
    printf("ran before resume: %d\n", ran);
    printf("resume: %d\n", thread_resume(pthread_mach_thread_np(t)));
    void *value = NULL;
    printf("join: %d, value %ld, ran %d\n", pthread_join(t, &value), (long)value, ran);
    return 0;
}
