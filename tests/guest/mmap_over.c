// Mapping over a range that is already mapped never lends it to another thread.
#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

enum { SIZE = 0x40000, ROUNDS = 6000 };
static volatile int done;
static int stolen, damaged;
static char *place;

static void *other(void *unused)
{
    (void)unused;
    while (!done) {
        char *p = mmap(0, 0x10000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
        if (p == MAP_FAILED) continue;
        if (p + 0x10000 > place && p < place + SIZE) ++stolen;
        else memset(p, 1, 64);
        munmap(p, 0x10000);
    }
    return 0;
}

int main(void)
{
    vm_address_t at = 0;
    if (vm_allocate(mach_task_self(), &at, SIZE, VM_FLAGS_ANYWHERE)) return 1;
    place = (char *)at;
    pthread_t t;
    pthread_create(&t, 0, other, 0);
    for (int k = 0; k < ROUNDS; ++k) {
        int use = k & 1;
        char *p = mmap(place, SIZE, use ? PROT_READ | PROT_WRITE : PROT_NONE, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
        if (p != place) return 2;
        if (use) {
            for (int i = 0; i < SIZE; i += 0x1000) damaged += p[i] != 0;
            memset(p, 7, SIZE);
        }
    }
    done = 1;
    pthread_join(t, 0);
    printf("stolen %d, damaged %d\n", stolen, damaged);
    return 0;
}
