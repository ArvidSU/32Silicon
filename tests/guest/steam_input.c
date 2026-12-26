#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

typedef struct {
    _Bool state, active;
} digital_t;

typedef struct {
    int mode;
    float x, y;
    _Bool active;
} analog_t;

typedef struct {
    float values[10];
} motion_t;

typedef void *(*create_fn)(const char *, int *);
typedef int (*connected_fn)(void *, uint64_t *);
typedef digital_t (*digital_fn)(void *, uint64_t, uint64_t);
typedef analog_t (*analog_fn)(void *, uint64_t, uint64_t);
typedef motion_t (*motion_fn)(void *, uint64_t);

int main(void)
{
    char dir[1024], path[1200];
    if (!getcwd(dir, sizeof(dir))) return 1;
    snprintf(path, sizeof(path), "%s/steamclient/steamclient.dylib", dir);
    void *library = dlopen(path, RTLD_NOW);
    create_fn create = library ? (create_fn)dlsym(library, "CreateInterface") : NULL;
    if (!create) {
        printf("no steamclient\n");
        return 1;
    }
    int status = -1;
    void *input = create("SteamInput006", &status);
    printf("interface %s, status %d\n", input ? "created" : "missing", status);
    if (!input) return 1;
    void **vtable = *(void ***)input;

    uint64_t controllers[16] = {0};
    int count = ((connected_fn)vtable[6])(input, controllers);
    printf("controllers %d: %llx\n", count, (unsigned long long)controllers[0]);

    for (uint64_t action = 7; action <= 8; ++action) {
        digital_t d = ((digital_fn)vtable[17])(input, controllers[0], action);
        printf("digital %llu: state %d active %d\n", (unsigned long long)action, d.state, d.active);
    }

    uint32_t before, after;
    __asm__ volatile("movl %%esp, %0" : "=r"(before));
    analog_t a = ((analog_fn)vtable[21])(input, controllers[0], 5);
    __asm__ volatile("movl %%esp, %0" : "=r"(after));
    printf("analog: mode %d x %.2f y %.2f active %d, stack %s\n", a.mode, a.x, a.y, a.active,
           before == after ? "balanced" : "unbalanced");

    motion_t m = ((motion_fn)vtable[29])(input, controllers[0]);
    printf("motion:");
    for (int k = 0; k < 10; ++k) printf(" %.0f", m.values[k]);
    printf("\n");
    return 0;
}
