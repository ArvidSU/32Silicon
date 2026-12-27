// sdk: 10.6
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* The wait in Sexy::CoreAudioSoundInstance::Release as Peggle was compiled, and a signal that comes before the state
   it announces. */

struct sound {
    char before[0x40];
    volatile int state;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
};

int release_wait(struct sound *sound);
__asm__(".text\n"
        ".globl _release_wait\n"
        "_release_wait:\n"
        "pushl %ebp\n"
        "movl %esp, %ebp\n"
        "subl $0x28, %esp\n"
        "movl 0x8(%ebp), %eax\n"
        "addl $0x44, %eax\n"
        "movl 0x8(%ebp), %edx\n"
        "addl $0x70, %edx\n"
        "movl %eax, 0x4(%esp)\n"
        "movl %edx, (%esp)\n"
        "call _pthread_cond_wait\n"
        "movl %eax, -0xc(%ebp)\n"
        "leave\n"
        "ret\n");

static volatile int waiting;

static void *audio(void *arg)
{
    struct sound *sound = arg;
    while (!waiting) usleep(1000);
    pthread_mutex_lock(&sound->mutex);
    pthread_cond_signal(&sound->cond);
    pthread_mutex_unlock(&sound->mutex);
    usleep(100000);
    sound->state = 4;
    return NULL;
}

int main(void)
{
    static struct sound sound;
    printf("offsets %x %x\n", (int)__builtin_offsetof(struct sound, mutex), (int)__builtin_offsetof(struct sound, cond));
    pthread_mutex_init(&sound.mutex, NULL);
    pthread_cond_init(&sound.cond, NULL);
    pthread_t thread;
    pthread_create(&thread, NULL, audio, &sound);
    alarm(5);
    pthread_mutex_lock(&sound.mutex);
    waiting = 1;
    int errors = 0;
    while (sound.state != 4) errors += release_wait(&sound) != 0;
    pthread_mutex_unlock(&sound.mutex);
    pthread_join(thread, NULL);
    printf("released, state %d, errors %d\n", sound.state, errors);
    return 0;
}
