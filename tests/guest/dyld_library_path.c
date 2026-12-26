#include <dlfcn.h>
#include <stdio.h>

int main(void)
{
    void *from_path = dlopen("@loader_path/nowhere/libdemo.dylib", RTLD_NOW);
    printf("@loader_path leaf: %s\n", from_path ? "found" : "missing");
    const char *(*name)(void) = from_path ? (const char *(*)(void))dlsym(from_path, "demo_name") : NULL;
    printf("name: %s\n", name ? name() : "?");
    void *leaf = dlopen("libdemo.dylib", RTLD_NOW);
    printf("bare leaf: %s, same image %d\n", leaf ? "found" : "missing", leaf == from_path);
    return 0;
}
