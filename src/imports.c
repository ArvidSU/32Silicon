#include "host.h"
#include "log.h"

#include <dlfcn.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>

/* tools/lazy_imports.py writes one of these for the runtime and one for its host library */
struct s32_imports {
    void **slots;
    const uint32_t *names;
    const uint8_t *libraries;
    const char *text;
    const char *const *paths;       /* empty for the runtime itself */
    void **handles;
};

void *s32_import(const struct s32_imports *t, uint32_t k);
void s32_bind_imports(const struct s32_imports *t, uint32_t count);

void *s32_import(const struct s32_imports *t, uint32_t k)
{
    int saved = errno;
    const char *name = t->text + t->names[k], *path = t->paths[t->libraries[k]];
    void **handle = &t->handles[t->libraries[k]];
    void *library = __atomic_load_n(handle, __ATOMIC_ACQUIRE);
    if (!library) __atomic_store_n(handle, library = *path ? dlopen(path, RTLD_LAZY) : RTLD_MAIN_ONLY, __ATOMIC_RELEASE);
    void *function = library ? dlsym(library, name) : NULL;
    if (!function) s32_fatal("this macOS has no %s in %s", name, path);
    __atomic_store_n(&t->slots[k], function, __ATOMIC_RELEASE);
    errno = saved;
    return function;
}

/* system data few programs use, for the same reason */
void *s32_symbol(const char *name)
{
    void *found = dlsym(dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY), name);
    if (!found) s32_fatal("this macOS has no %s", name);
    return found;
}

void s32_bind_imports(const struct s32_imports *t, uint32_t count)
{
    for (uint32_t k = 0; k < count; ++k) s32_import(t, k);
}

/* the arm64 build has its own from tools/lazy_imports.py */
__attribute__((weak)) void s32_early_imports(void) {}
