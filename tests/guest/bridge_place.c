// Where a thread is after a call that is made straight from translated code: a thread that calls memchr and then loops
// in its own code must be found in that code, not in the library.
#include <mach/mach.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile int running, stop;
static volatile unsigned count;
static char text[] = "somewhere in here";

__attribute__((noinline)) static void turn(unsigned rounds, int last)
{
    count += (unsigned)(memchr(text, 'h', sizeof(text)) != NULL);
    running = last;
    while (rounds-- && !stop) ++count;
}

static void *work(void *unused)
{
    (void)unused;
    for (int k = 0; k <= 20000; ++k) turn(k < 20000 ? 9 : 0xffffffff, k == 20000);
    return NULL;
}

int main(void)
{
    pthread_t t;
    pthread_create(&t, NULL, work, NULL);
    while (!running) usleep(1000);
    usleep(20000);
    int inside = 0;
    for (int k = 0; k < 20; ++k) {
        i386_thread_state_t s;
        mach_msg_type_number_t n = i386_THREAD_STATE_COUNT;
        mach_port_t port = pthread_mach_thread_np(t);
        thread_suspend(port);
        if (thread_get_state(port, i386_THREAD_STATE, (thread_state_t)&s, &n) == KERN_SUCCESS)
            inside += s.__eip >= (uintptr_t)turn && s.__eip < (uintptr_t)turn + 512;
        thread_resume(port);
        usleep(500);
    }
    stop = 1;
    pthread_join(t, NULL);
    printf("found in its own code: %d of 20\n", inside);
    return 0;
}
