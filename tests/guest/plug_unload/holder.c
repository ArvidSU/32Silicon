/* closes another library while it is unloaded itself */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
static void *held;
int holder_open(void)
{
    Dl_info info;
    char path[1200];
    if (!dladdr((const void *)holder_open, &info)) return 0;
    snprintf(path, sizeof(path), "%s", info.dli_fname);
    strcpy(strrchr(path, '/') + 1, "base.dylib");
    held = dlopen(path, RTLD_NOW);
    return held != NULL;
}
__attribute__((destructor)) static void end(void)
{
    printf("  holder ends\n");
    printf("  holder closes base: %d\n", held ? dlclose(held) : -1);
}
