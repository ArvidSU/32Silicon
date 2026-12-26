#include "bridge.h"
#include "../loader/loader.h"
#include "../log.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

BRIDGE(b_new)
{
    uint32_t p = s32_program_malloc(A(c, 0) ? A(c, 0) : 1);
    if (!p) s32_fatal("operator new(%u) failed: out of guest memory", A(c, 0));
    R32(c, p);
}
BRIDGE(b_new_nothrow) { R32(c, s32_program_malloc(A(c, 0) ? A(c, 0) : 1)); }
BRIDGE(b_delete) { gfree(A(c, 0)); }

static pthread_mutex_t guard_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

BRIDGE(b_guard_acquire)
{
    uint8_t *guard = g2h(A(c, 0));
    if (__atomic_load_n(guard, __ATOMIC_ACQUIRE)) {
        R32(c, 0);
        return;
    }
    pthread_mutex_lock(&guard_lock);
    if (*guard) {
        pthread_mutex_unlock(&guard_lock);
        R32(c, 0);
        return;
    }
    R32(c, 1);
}
BRIDGE(b_guard_release)
{
    __atomic_store_n((uint8_t *)g2h(A(c, 0)), 1, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&guard_lock);
}
BRIDGE(b_guard_abort) { (void)c; pthread_mutex_unlock(&guard_lock); }

static void fatal_from(struct gcall *c, const char *what)
{
    uint32_t offset = 0;
    const char *caller = loader_symbol_for(c->ret, &offset);
    fflush(stdout);
    s32_error("%s (from 0x%08x %s+0x%x)", what, c->ret, caller ? caller : "?", offset);
    fflush(stderr);
    _exit(134);
}

BRIDGE(b_pure_virtual) { fatal_from(c, "pure virtual function called"); }
BRIDGE(b_terminate) { fatal_from(c, "std::terminate called"); }
BRIDGE(b_throw) { fatal_from(c, "the guest threw a C++ exception; guest C++ exception unwinding is not implemented yet"); }
BRIDGE(b_unwind_resume) { fatal_from(c, "_Unwind_Resume called; guest C++ exception unwinding is not implemented yet"); }
BRIDGE(b_allocate_exception) { R32(c, gcalloc(1, A(c, 0) + 64) + 64); }
BRIDGE(b_free_exception) { gfree(A(c, 0) - 64); }
BRIDGE(b_personality) { R32(c, 8); }

static const struct bridge_def defs[] = {
    BFN("__Znwm", b_new),
    BFN("__Znam", b_new),
    BFN("__Znwj", b_new),
    BFN("__Znaj", b_new),
    BFN("__ZnwmRKSt9nothrow_t", b_new_nothrow),
    BFN("__ZnamRKSt9nothrow_t", b_new_nothrow),
    BFN("__ZdlPv", b_delete),
    BFN("__ZdaPv", b_delete),
    BFN("__ZdlPvRKSt9nothrow_t", b_delete),
    BFN("__ZdaPvRKSt9nothrow_t", b_delete),
    BFN("___cxa_guard_acquire", b_guard_acquire),
    BFN("___cxa_guard_release", b_guard_release),
    BFN("___cxa_guard_abort", b_guard_abort),
    BFN("___cxa_pure_virtual", b_pure_virtual),
    BFN("___cxa_deleted_virtual", b_pure_virtual),
    BFN("__ZSt9terminatev", b_terminate),
    BFN("___cxa_throw", b_throw),
    BFN("___cxa_rethrow", b_throw),
    BFN("__Unwind_Resume", b_unwind_resume),
    BFN("___cxa_allocate_exception", b_allocate_exception),
    BFN("___cxa_free_exception", b_free_exception),
    BFN("___gxx_personality_v0", b_personality),
};

void bridge_cxx_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
