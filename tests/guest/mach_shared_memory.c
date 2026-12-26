// sdk: 10.6
// Two programs share memory through a memory entry sent in a Mach message, as Firefox and its helpers do.
#include <crt_externs.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <servers/bootstrap.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

struct carried {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t port;
    uint32_t size;
};
struct received {
    struct carried message;
    mach_msg_trailer_t trailer;
};
static const uint32_t sizes[] = {4096, 8192, 12288, 16384, 20480, 65536, 262144, 1052672};
enum { COUNT = sizeof(sizes) / sizeof(sizes[0]) };

static uint32_t sum(const unsigned char *p, uint32_t size)
{
    uint32_t s = 0;
    for (uint32_t k = 0; k < size; ++k) s = s * 31 + p[k];
    return s;
}

static kern_return_t give(mach_port_t to, mach_port_t what, uint32_t size)
{
    struct carried m;
    memset(&m, 0, sizeof(m));
    m.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) | MACH_MSGH_BITS_COMPLEX;
    m.header.msgh_size = sizeof(m);
    m.header.msgh_remote_port = to;
    m.body.msgh_descriptor_count = 1;
    m.port.name = what;
    m.port.disposition = MACH_MSG_TYPE_COPY_SEND;
    m.port.type = MACH_MSG_PORT_DESCRIPTOR;
    m.size = size;
    return mach_msg(&m.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(m), 0, MACH_PORT_NULL, 5000, MACH_PORT_NULL);
}

static kern_return_t take(mach_port_t at, mach_port_t *what, uint32_t *size)
{
    struct received m;
    memset(&m, 0, sizeof(m));
    kern_return_t r = mach_msg(&m.message.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(m), at, 5000, MACH_PORT_NULL);
    *what = m.message.port.name;
    *size = m.message.size;
    return r;
}

static int helper(const char *name)
{
    mach_port_t parent = MACH_PORT_NULL, mine = MACH_PORT_NULL;
    printf("look up %d\n", bootstrap_look_up(bootstrap_port, (char *)name, &parent));
    fflush(stdout);
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &mine);
    mach_port_insert_right(mach_task_self(), mine, mine, MACH_MSG_TYPE_MAKE_SEND);
    if (give(parent, mine, 0)) return 1;
    for (int k = 0; k < COUNT; ++k) {
        mach_port_t entry = MACH_PORT_NULL;
        uint32_t size = 0;
        mach_vm_address_t at = 0;
        kern_return_t r = take(mine, &entry, &size);
        kern_return_t m = mach_vm_map(mach_task_self(), &at, size, 0, VM_FLAGS_ANYWHERE, entry, 0, FALSE, VM_PROT_READ | VM_PROT_WRITE,
                                      VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE);
        printf("helper %u bytes: taken %d mapped %d", size, r, m);
        if (!m) {
            unsigned char *p = (unsigned char *)(uintptr_t)at;
            printf(" sum %08x first %d last %d", sum(p, size), p[0], p[size - 1]);
            p[0] = 200 + k;
            p[size - 1] = 100 + k;
        }
        printf("\n");
        fflush(stdout);
        give(parent, mine, 1);
        if (!m) vm_deallocate(mach_task_self(), (vm_address_t)at, size);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1) return helper(argv[1]);
    char name[64];
    mach_port_t mine = MACH_PORT_NULL, child = MACH_PORT_NULL;
    snprintf(name, sizeof(name), "s32.shared.%d", (int)getpid());
    printf("register %d\n", bootstrap_check_in(bootstrap_port, name, &mine));
    char *again[] = {argv[0], name, NULL};
    pid_t pid = 0;
    int status = 0;
    uint32_t none;
    fflush(stdout);
    printf("start %d\n", posix_spawn(&pid, argv[0], NULL, NULL, again, *_NSGetEnviron()));
    fflush(stdout);
    printf("greeted %d\n", take(mine, &child, &none));
    fflush(stdout);
    unsigned char *kept[COUNT];
    void *used[40];
    for (int k = 0; k < 40; ++k) { /* the next blocks land where others were */
        used[k] = mmap(NULL, 65536, PROT_READ | PROT_WRITE, MAP_ANON | (k % 3 ? MAP_PRIVATE : MAP_SHARED), -1, 0);
        memset(used[k], 255, k % 2 ? 65536 : 8192);
        if (k % 4 == 1) mprotect((char *)used[k] + 16384, 16384, PROT_READ);
    }
    for (int k = 0; k < 40; k += 2) munmap(used[k], 65536);
    for (int k = 1; k < 40; k += 2) munmap(used[k], 65536);
    for (int k = 0; k < COUNT; ++k) {
        mach_vm_address_t at = k ? (mach_vm_address_t)(uintptr_t)kept[k - 1] + sizes[k - 1] : 0x01237654; /* ignored */
        memory_object_size_t size = sizes[k];
        mach_port_t entry = MACH_PORT_NULL, ignored;
        kern_return_t a = mach_vm_allocate(mach_task_self(), &at, sizes[k], VM_FLAGS_ANYWHERE);
        unsigned char *p = kept[k] = (unsigned char *)(uintptr_t)at;
        kern_return_t e = mach_make_memory_entry_64(mach_task_self(), &size, at, VM_PROT_DEFAULT, &entry, MACH_PORT_NULL);
        for (uint32_t i = 0; i < sizes[k]; ++i) p[i] = (unsigned char)(i * 7 + k + i / 4096);
        printf("%u bytes: allocated %d entry %d size %u sum %08x\n", sizes[k], a, e, (unsigned)size, sum(p, sizes[k]));
        fflush(stdout);
        give(child, entry, sizes[k]);
        kern_return_t back = take(mine, &ignored, &none);
        printf("answered %d, first %d last %d\n", back, p[0], p[sizes[k] - 1]);
        fflush(stdout);
    }
    waitpid(pid, &status, 0);
    printf("helper ended with %d\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    return kept[0] == NULL;
}
