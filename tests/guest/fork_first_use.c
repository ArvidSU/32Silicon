#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <util.h>

/* a program that uses no framework itself, with threads, whose child is the first to need one */

static void *busy(void *argument)
{
    for (;;) {
        free(malloc(100));
        usleep(100);
    }
    return argument;
}

static int entries(void)
{
    static const char *const names[] = {"\xc3\xa9t\xc3\xa9", "zebra", "Apple"};
    char folder[1024], path[1100];
    snprintf(folder, sizeof(folder), "%s/accents", getenv("TMPDIR"));
    mkdir(folder, 0755);
    for (int k = 0; k < 3; ++k) {
        snprintf(path, sizeof(path), "%s/%s", folder, names[k]);
        close(open(path, O_CREAT | O_WRONLY, 0644));
    }
    int count = 0;
    DIR *dir = opendir(folder);
    while (dir && readdir(dir)) ++count;
    if (dir) closedir(dir);
    return count;
}

static unsigned checksum(void)
{
    void *library = dlopen("/usr/lib/libz.dylib", RTLD_LAZY);
    unsigned long (*crc)(unsigned long, const char *, unsigned) = library ? dlsym(library, "crc32") : NULL;
    return crc ? (unsigned)crc(0, "hello", 5) : 0;
}

static long characters(void)
{
    void *library = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_LAZY);
    const void *(*make)(const void *, const char *, unsigned) = library ? dlsym(library, "CFStringCreateWithCString") : NULL;
    long (*length)(const void *) = library ? dlsym(library, "CFStringGetLength") : NULL;
    return make && length ? length(make(NULL, "hello", 0x600)) : -1;
}

static int looked_up;

static void look_up(void)
{
    looked_up += dlsym(RTLD_DEFAULT, "strtoimax") != NULL && dlsym(RTLD_DEFAULT, "BZ2_bzlibVersion") != NULL;
}

static void run(const char *name, int which)
{
    int master = -1, status = -1;
    fflush(stdout);
    pid_t child = which == 3 ? forkpty(&master, NULL, NULL, NULL) : fork();
    if (!child) {
        alarm(20);
        int right = which == 0 ? entries() == 5 : which == 1 ? checksum() == 0x3610a686 : which == 2 ? characters() == 5 : checksum() == 0x3610a686;
        _exit(right ? 7 : 8);
    }
    waitpid(child, &status, 0);
    if (master >= 0) close(master);
    printf("%s: %s %d\n", name, WIFSIGNALED(status) ? "signal" : "code", WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status));
}

int main(int argc, char **argv)
{
    static const char *const names[] = {"folder", "zlib", "CoreFoundation", "forkpty", "with handlers"};
    if (argc > 1) {
        int which = atoi(argv[1]);
        for (int k = 0; k < 3; ++k) {
            pthread_t thread;
            pthread_create(&thread, NULL, busy, NULL);
        }
        usleep(5000);
        if (which == 4) pthread_atfork(look_up, look_up, look_up);
        run(names[which], which);
        if (which == 4) printf("handlers found their functions %d times\n", looked_up);
        fflush(stdout);
        _exit(0);
    }
    for (int k = 0; k < 5; ++k) {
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
