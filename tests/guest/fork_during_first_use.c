#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

/* one thread looks up its first framework functions while another forks */

static void *first_use(void *argument)
{
    static const char *const names[] = {"CFStringCreateWithCString", "crc32", "glGetError", "NSLog", "BZ2_bzlibVersion"};
    long found = 0;
    for (int k = 0; k < 5; ++k) found += dlsym(RTLD_DEFAULT, names[k]) != NULL;
    return (void *)found;
}

int main(void)
{
    enum { CHILDREN = 40 };
    pthread_t thread;
    pid_t children[CHILDREN];
    void *found;
    int bad = 0;
    pthread_create(&thread, NULL, first_use, NULL);
    for (int k = 0; k < CHILDREN; ++k) {
        children[k] = fork();
        if (!children[k]) {
            alarm(8);
            if (!dlsym(RTLD_DEFAULT, "strtoimax") || !dlopen("/usr/lib/libz.dylib", RTLD_LAZY)) _exit(3);
            execl("/usr/bin/true", "true", (char *)0);
            _exit(4);
        }
        usleep(1000);
    }
    for (int k = 0; k < CHILDREN; ++k) {
        int status = -1;
        waitpid(children[k], &status, 0);
        bad += status != 0;
    }
    pthread_join(thread, &found);
    printf("children that failed: %d\n", bad);
    printf("found: %s\n", found ? "yes" : "no");
    return 0;
}
