// sdk: 10.6
// link: -libsystem_version 125.2.11
// A fork, thread_suspend or fault while another thread, or this one, is inside malloc and free.
#include <mach/mach.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

/* through pointers, so that the compiler makes no assumptions about them */
static void *(*volatile get)(size_t) = malloc;
static void (*volatile give)(void *) = free;
static void *(*volatile again)(void *, size_t) = realloc;

static volatile int stop;

static void *worker(void *unused)
{
    for (unsigned turn = 0; !stop; ++turn) {
        void *a = get(200000), *b = get(600000), *c = get(300), *own_mapping = turn % 8 ? NULL : get(5000000);
        give(a);
        give(b);
        give(c);
        give(own_mapping);
    }
    return unused;
}

static int children(int count, char **args)
{
    int fine = 0;
    for (int k = 0; k < count; ++k) {
        pid_t child = fork();
        if (!child) {
            alarm(20);
            if (args) execv(args[0], args);
            for (int j = 0; j < 20; ++j) {
                char *large = get(200000), *small = get(300);
                large[5] = small[5] = 1;
                give(large);
                give(small);
            }
            _exit(args != NULL);
        }
        int status = -1;
        waitpid(child, &status, 0);
        fine += !status;
    }
    return fine;
}

static int mapped(const void *p)
{
    vm_address_t at = (vm_address_t)p;
    vm_size_t size;
    vm_region_basic_info_data_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT;
    mach_port_t object;
    return !vm_region(mach_task_self(), &at, &size, VM_REGION_BASIC_INFO, (vm_region_info_t)&info, &count, &object) &&
           at <= (vm_address_t)p;
}

static int stopped(mach_port_t thread, int count, int allocate, const void *live)
{
    int fine = 0;
    for (int k = 0; k < count; ++k) {
        for (volatile int spin = 0; spin < k % 97 * 7; ++spin) {}
        if (thread_suspend(thread)) continue;
        vm_address_t at = 0;
        fine += allocate ? !vm_allocate(mach_task_self(), &at, 65536, VM_FLAGS_ANYWHERE) &&
                               !vm_deallocate(mach_task_self(), at, 65536)
                         : mapped(live);
        thread_resume(thread);
    }
    return fine;
}

static volatile int faults;

static void unprotect(int signal, siginfo_t *info, void *context)
{
    if (++faults > 50) _exit(9);
    mprotect((void *)((size_t)info->si_addr & ~(size_t)4095), 4096, PROT_READ | PROT_WRITE);
}

static int resized(size_t from, size_t to)
{
    unsigned char *p = get(from);
    memset(p, 7, from);
    mprotect((void *)((size_t)p & ~(size_t)4095), 16384, PROT_READ);
    p = again(p, to);
    size_t kept = from < to ? from : to, same = 0;
    while (same < kept && p[same] == 7) ++same;
    p[100] = 9;
    give(p);
    return same == kept;
}

int main(void)
{
    alarm(100);
    unsigned char *low = get(200000);
    char **args = NULL;
    for (int k = 0; k < 6000; ++k) args = get(1000);
    unsigned char *live = get(200000), *high = get(600000);
    give(low);
    give(high);
    args[0] = "/usr/bin/true";
    args[1] = NULL;

    pthread_t threads[2];
    for (int k = 0; k < 2; ++k) pthread_create(&threads[k], NULL, worker, NULL);
    printf("fork and exec: %d\n", children(60, args));
    fflush(stdout);
    printf("fork and malloc: %d\n", children(60, NULL));
    fflush(stdout);
    stop = 1;
    for (int k = 0; k < 2; ++k) pthread_join(threads[k], NULL);

    stop = 0;
    pthread_create(&threads[0], NULL, worker, NULL);
    mach_port_t thread = pthread_mach_thread_np(threads[0]);
    printf("vm_region beside a stopped thread: %d\n", stopped(thread, 3000, 0, live));
    fflush(stdout);
    printf("vm_allocate beside it: %d\n", stopped(thread, 3000, 1, live));
    fflush(stdout);
    stop = 1;
    pthread_join(threads[0], NULL);

    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = unprotect;
    action.sa_flags = SA_SIGINFO;
    sigaction(SIGBUS, &action, NULL);
    sigaction(SIGSEGV, &action, NULL);
    printf("realloc of a protected block: %d %d %d %d\n", resized(100000, 99000), resized(100000, 100200),
           resized(300000, 299000), resized(100000, 500000));
    return 0;
}
