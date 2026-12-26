#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

typedef const void *ref;

static void *framework(const char *name)
{
    char path[256];
    snprintf(path, sizeof(path), "/System/Library/Frameworks/%s.framework/%s", name, name);
    return dlopen(path, RTLD_LAZY);
}

static void *on_thread(void *argument)
{
    void *library = framework("CoreFoundation");
    ref (*make)(ref, const char *, unsigned) = dlsym(library, "CFStringCreateWithCString");
    long (*length)(ref) = dlsym(library, "CFStringGetLength");
    ref (*loop_main)(void) = dlsym(library, "CFRunLoopGetMain"), (*loop_current)(void) = dlsym(library, "CFRunLoopGetCurrent");
    void (*release)(ref) = dlsym(library, "CFRelease");
    ref text = make(NULL, "first used here", 0x600);
    printf("%s: %ld characters, main loop here %d\n", (const char *)argument, length(text), loop_main() == loop_current());
    release(text);
    return library;
}

int main(void)
{
    pthread_t thread;
    void *library = NULL;
    pthread_create(&thread, NULL, on_thread, "thread");
    pthread_join(thread, &library);
    ref (*loop_main)(void) = dlsym(library, "CFRunLoopGetMain"), (*loop_current)(void) = dlsym(library, "CFRunLoopGetCurrent");
    printf("main: library %d, main loop here %d\n", library != NULL, loop_main() == loop_current());
    on_thread("main");
    int (*is_main)(void) = dlsym(framework("AppKit"), "NSApplicationLoad");
    printf("AppKit %d\n", is_main != NULL);
    return 0;
}
