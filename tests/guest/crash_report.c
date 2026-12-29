/* What 32Silicon says about a crash names the code, where its thread came from and what the other threads do. */
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void *reads_nothing(void *argument)
{
    usleep(200000);
    return *(void **)argument;
}

void __attribute__((noinline)) starts_a_thread(void)
{
    pthread_t thread;
    pthread_create(&thread, NULL, reads_nothing, (void *)0x00700044);
    pthread_join(thread, NULL);
}

static int code_bytes(const char *line) { return strlen(line) > 40 && !strncmp(line, "    0", 5); }

int main(int argc, char **argv)
{
    if (getenv("S32_TEST_CRASH")) {
        starts_a_thread();
        return 0;
    }
    char runtime[1024] = "", command[4096], line[1024];
    FILE *f = popen("ps -o comm= -p $PPID", "r");
    if (!f || !fgets(runtime, sizeof(runtime), f)) return 1;
    pclose(f);
    runtime[strcspn(runtime, "\n")] = 0;
    snprintf(command, sizeof(command), "S32_TEST_CRASH=1 '%s' '%s' 2>&1", runtime, argv[0]);
    f = popen(command, "r");
    int code = 0;
    static const char *const wanted[] = {"guest crash:", "fault address=00700044", "this thread runs", "it was started from", "main thread:", "    #0"};
    while (f && fgets(line, sizeof(line), f)) {
        for (int k = 0; k < 6; ++k) {
            const char *name = strstr(line, wanted[k]) ? strchr(line, '_') : NULL;
            if (strstr(line, wanted[k])) printf("%s%s%.*s\n", wanted[k], name ? " " : "", name ? (int)strspn(name, "_abcdefghijklmnopqrstuvwxyz") : 0, name ? name : "");
        }
        code += code_bytes(line);
    }
    printf("some code %d\n", code >= 3);
    int status = f ? pclose(f) >> 8 : 0;
    printf("ended by a signal %d\n", status == 128 + SIGSEGV || status == 128 + SIGBUS);
    return 0;
}
