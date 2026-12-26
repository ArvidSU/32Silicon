// Patching a system function's first instructions with a jump, as mach_override does:
// the relocatable prologue is copied to a branch island that jumps back after it, the
// function's page is made writable with vm_protect and the jump is written over the
// prologue. Calls through any route then reach the hook, and the island reaches the
// original. The runtime's bridge stubs start with nops, which such patchers relocate;
// strlen is also a bridge the translator calls directly. Expected output is written by hand.
#include <dlfcn.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef pid_t (*pid_fn)(void);
typedef size_t (*len_fn)(const char *);

static pid_fn getpid_island;
static len_fn strlen_island;
static int getpid_hooks, strlen_hooks;

static pid_t hooked_getpid(void)
{
    ++getpid_hooks;
    return getpid_island();
}

static size_t hooked_strlen(const char *s)
{
    ++strlen_hooks;
    return strlen_island(s) + 100;
}

static int relocatable(const uint8_t *code)
{
    for (int k = 0; k < 5; ++k)
        if (code[k] != 0x90) return 0;
    return 1;
}

static void write_jump(uint8_t *out, const uint8_t *at, const void *to)
{
    int32_t rel = (int32_t)((uintptr_t)to - ((uintptr_t)at + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}

static void *patch(void *function, void *hook)
{
    uint8_t *target = function;
    vm_address_t island = 0;
    if (vm_allocate(mach_task_self(), &island, 4096, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) return NULL;
    uint8_t *code = (uint8_t *)island;
    memcpy(code, target, 5);
    write_jump(code + 5, code + 5, target + 5);
    vm_protect(mach_task_self(), island, 4096, 0, VM_PROT_ALL);
    if (vm_protect(mach_task_self(), (vm_address_t)target, 8, 0, VM_PROT_ALL | VM_PROT_COPY) != KERN_SUCCESS) return NULL;
    uint8_t jump[8];
    memcpy(jump, target, 8);
    write_jump(jump, target, hook);
    uint64_t old, new;
    memcpy(&old, target, 8);
    memcpy(&new, jump, 8);
    __sync_bool_compare_and_swap((volatile uint64_t *)target, old, new);
    vm_protect(mach_task_self(), (vm_address_t)target, 8, 0, VM_PROT_READ | VM_PROT_EXECUTE);
    return code;
}

int main(void)
{
    pid_fn real_getpid = (pid_fn)dlsym(RTLD_DEFAULT, "getpid");
    len_fn real_strlen = (len_fn)dlsym(RTLD_DEFAULT, "strlen");
    printf("prologues %d %d\n", relocatable((const uint8_t *)real_getpid), relocatable((const uint8_t *)real_strlen));
    pid_t before = getpid();
    getpid_island = (pid_fn)patch((void *)real_getpid, (void *)hooked_getpid);
    strlen_island = (len_fn)patch((void *)real_strlen, (void *)hooked_strlen);
    printf("patched %d %d\n", getpid_island != NULL, strlen_island != NULL);
    printf("through pointer %d hooks %d\n", real_getpid() == before, getpid_hooks);
    printf("through import %d hooks %d\n", getpid() == before, getpid_hooks);
    volatile pid_t sum = 0;
    for (int k = 0; k < 1000; ++k) sum += real_getpid() == before;
    printf("loop %d hooks %d\n", (int)sum, getpid_hooks);
    printf("island %d hooks %d\n", getpid_island() == before, getpid_hooks);
    const char *text = "seven..";
    printf("strlen %d hooks %d\n", (int)real_strlen(text), strlen_hooks);
    size_t total = 0;
    for (int k = 0; k < 1000; ++k) total += real_strlen(text);
    printf("strlen loop %d hooks %d\n", (int)total, strlen_hooks);
    return 0;
}
