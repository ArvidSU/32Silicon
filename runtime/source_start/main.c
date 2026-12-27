/* Valve's Mac files of Team Fortress 2 have every library of the game but no start program, so Steam's Play button has
   nothing to start. The app puts this one in its place, as hl2_osx. Like Valve's hl2.sh, it sets the library folder. */
#include <dlfcn.h>
#include <libgen.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/resource.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char path[MAXPATHLEN], program[MAXPATHLEN], libraries[MAXPATHLEN + 8];
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) || !realpath(path, program)) return 1;
    strcpy(path, program);
    chdir(dirname(path));
    getcwd(path, sizeof(path));
    snprintf(libraries, sizeof(libraries), "%s/bin", path);

    const char *now = getenv("DYLD_LIBRARY_PATH");
    if (!now || strncmp(now, libraries, strlen(libraries))) {
        char *all = malloc(strlen(libraries) + (now ? strlen(now) : 0) + 2);
        sprintf(all, now && *now ? "%s:%s" : "%s", libraries, now);
        setenv("DYLD_LIBRARY_PATH", all, 1);
        execv(program, argv);
    }

    struct rlimit files;
    if (getrlimit(RLIMIT_NOFILE, &files) == 0 && files.rlim_cur < 2048) {
        files.rlim_cur = files.rlim_max < 2048 ? files.rlim_max : 2048;
        setrlimit(RLIMIT_NOFILE, &files);
    }
    void *launcher = dlopen("bin/launcher.dylib", RTLD_NOW);
    int (*start)(int, char **) = launcher ? (int (*)(int, char **))dlsym(launcher, "LauncherMain") : 0;
    if (!start) {
        fprintf(stderr, "The game's launcher doesn't load: %s\n", dlerror());
        return 1;
    }
    return start(argc, argv);
}
