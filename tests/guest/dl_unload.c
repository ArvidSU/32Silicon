#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char folder[1024];

static void *open_plug(const char *name)
{
    char path[1200];
    snprintf(path, sizeof(path), "%s/plug_unload/%s.dylib", folder, name);
    void *handle = dlopen(path, RTLD_NOW);
    if (!handle) printf("%s\n", dlerror());
    return handle;
}

static int call(void *handle, const char *name)
{
    int (*function)(void) = handle ? (int (*)(void))dlsym(handle, name) : NULL;
    return function ? function() : -1;
}

static int loaded(const char *name)
{
    char end[64];
    snprintf(end, sizeof(end), "/plug_unload/%s.dylib", name);
    int found = 0;
    for (uint32_t k = 0; k < _dyld_image_count(); ++k) {
        const char *path = _dyld_get_image_name(k);
        if (path && strlen(path) > strlen(end) && !strcmp(path + strlen(path) - strlen(end), end)) ++found;
    }
    return found;
}

static void state(void) { printf("top %d base %d weak %d holder %d\n", loaded("top"), loaded("base"), loaded("weak"), loaded("holder")); }

static void removed(const struct mach_header *header, intptr_t slide) { printf("  removed, magic %d\n", header->magic == MH_MAGIC); }

int main(void)
{
    if (!getcwd(folder, sizeof(folder))) return 1;
    setvbuf(stdout, NULL, _IONBF, 0);
    _dyld_register_func_for_remove_image(removed);

    void *top = open_plug("top");
    printf("%d", call(top, "top_call"));
    printf(" %d\n", call(top, "top_call"));
    printf("the same handle %d\n", open_plug("top") == top);
    printf("close %d\n", dlclose(top));
    state();
    printf("close %d\n", dlclose(top));
    state();
    printf("close %d", dlclose(top));
    const char *why = dlerror();
    printf(" %d\n", why != NULL);

    top = open_plug("top");
    printf("%d\n", call(top, "top_call"));
    void *base = open_plug("base");
    dlclose(top);
    state();
    printf("%d\n", call(base, "base_next"));

    void *weak = open_plug("weak");
    printf("%d\n", call(weak, "weak_call"));
    dlclose(base);
    state();
    printf("%d\n", call(weak, "weak_call"));
    dlclose(weak);
    state();

    void *holder = open_plug("holder");
    printf("%d\n", call(holder, "holder_open"));
    printf("close %d\n", dlclose(holder));
    state();
    printf("this program is listed: %d\n", _dyld_image_count() > 0 && _dyld_get_image_header(0)->filetype == MH_EXECUTE);

    top = open_plug("top");
    printf("%d\n", call(top, "top_call"));
    printf("the end\n");
    return 0;
}
