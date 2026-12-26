// sdk: 10.6
// A program that starts a helper with a library of its own put into it, as Firefox does for the part that shows a tab.
#include "demo.h"
#include <crt_externs.h>
#include <libgen.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int run(int way, char *program)
{
    char *again[] = {program, "second", NULL};
    pid_t pid = 0;
    int status = 0;
    fflush(stdout);
    if (way == 0) posix_spawn(&pid, program, NULL, NULL, again, *_NSGetEnviron());
    else if ((pid = fork()) == 0) {
        execve(program, again, *_NSGetEnviron());
        _exit(99);
    }
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

int main(int argc, char **argv)
{
    char full[PATH_MAX], library[PATH_MAX + 32];
    const char *inserted = getenv("DYLD_INSERT_LIBRARIES"), *folders = getenv("DYLD_LIBRARY_PATH");
    if (argc > 1) {
        int seen = 0;
        for (uint32_t k = 0; k < _dyld_image_count(); ++k) seen += strstr(_dyld_get_image_name(k), "/libdemo.dylib") != NULL;
        printf("helper: %s, inserted %d, folders %s, loaded %d times, answers %d\n", argv[1],
               inserted && strstr(inserted, "/libdemo.dylib") != NULL, folders ? folders : "none", seen, demo_apply(0, 2, 3));
        for (char **item = *_NSGetEnviron(); *item; ++item)
            if (!strncmp(*item, "S32_CHILD", 9)) printf("  a setting of the runtime is visible: %s\n", *item);
        fflush(stdout);
        return 7;
    }
    realpath(argv[0], full);
    snprintf(library, sizeof(library), "%s/libdemo.dylib", dirname(full));
    realpath(argv[0], full);
    setenv("DYLD_INSERT_LIBRARIES", library, 1);
    setenv("DYLD_LIBRARY_PATH", "/nonexistent", 1);
    printf("spawned helper ended with %d\n", run(0, full));
    printf("forked helper ended with %d\n", run(1, full));
    return 0;
}
