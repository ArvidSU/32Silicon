#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* a library's handle finds its own functions, not another's, also as the first lookup of a program without frameworks */

static const char *const lookups[][3] = {
    {"/usr/lib/libSystem.B.dylib", "CFRelease", "printf"},
    {"/usr/lib/libSystem.B.dylib", "NSLog", "strtoimax"},
    {"/usr/lib/libz.dylib", "glClear", "crc32"},
    {"/usr/lib/libz.dylib", "CFRelease", "deflate"},
    {"/usr/lib/libobjc.A.dylib", "CFRelease", "objc_getClass"},
};

int main(int argc, char **argv)
{
    enum { COUNT = sizeof(lookups) / sizeof(lookups[0]) };
    if (argc > 1) {
        const char *const *l = lookups[argv[1][0] - '0'];
        void *library = dlopen(l[0], RTLD_LAZY);
        printf("%s: ", strrchr(l[0], '/') + 1);
        printf("%s %s, ", l[1], dlsym(library, l[1]) ? "found" : "none");
        printf("%s %s, ", l[2], dlsym(library, l[2]) ? "found" : "none");
        printf("%s anywhere %s\n", l[2], dlsym(RTLD_DEFAULT, l[2]) ? "found" : "none");
        return 0;
    }
    for (int k = 0; k < COUNT; ++k) {
        char number[2] = {(char)('0' + k), 0}, *arguments[] = {argv[0], number, NULL};
        pid_t child = fork();
        if (!child) {
            execv(argv[0], arguments);
            _exit(1);
        }
        waitpid(child, NULL, 0);
    }
    return 0;
}
