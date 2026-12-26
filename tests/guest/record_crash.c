// The launch record's crash field says why a program ended itself: abort() or a failed assertion, also when the
// program's own handler for SIGABRT then leaves, as the one here does to keep macOS from writing a crash report.
// A program that exits has none.
#include <assert.h>
#include <crt_externs.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void leave(int sig)
{
    (void)sig;
    _exit(3);
}

static int child(const char *how)
{
    volatile int zero = 0;
    signal(SIGABRT, leave);
    if (!strcmp(how, "abort")) abort();
    if (!strcmp(how, "assert")) assert(zero == 1);
    return 0;
}

static void run(const char *program, const char *how, const char *record)
{
    char setting[1100], *environment[256];
    int count = 0;
    for (char **e = *_NSGetEnviron(); *e && count < 254; ++e)
        if (strncmp(*e, "S32_RECORD", 10)) environment[count++] = *e;
    snprintf(setting, sizeof(setting), "S32_RECORD=%s", record);
    environment[count++] = setting;
    environment[count] = NULL;
    char *arguments[] = {(char *)program, (char *)how, NULL};
    pid_t pid = 0;
    int status = 0;
    unlink(record);
    if (posix_spawn(&pid, program, NULL, NULL, arguments, environment) != 0) return;
    waitpid(pid, &status, 0);
    char text[65536] = "", crash[600] = "missing";
    FILE *f = fopen(record, "r");
    if (f) {
        text[fread(text, 1, sizeof(text) - 1, f)] = 0;
        fclose(f);
    }
    const char *field = strstr(text, "\"crash\": \"");
    if (field) {
        snprintf(crash, sizeof(crash), "%s", field + 10);
        char *end = strstr(crash, " at ");
        if (!end) end = strchr(crash, '"');
        if (end) *end = 0;
    }
    printf("%s: [%s]\n", how, crash);
}

int main(int argc, char **argv)
{
    if (argc > 1) return child(argv[1]);
    char record[1024];
    snprintf(record, sizeof(record), "%s/record_crash.%d.json", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)getpid());
    run(argv[0], "abort", record);
    run(argv[0], "assert", record);
    run(argv[0], "exit", record);
    unlink(record);
    return 0;
}
