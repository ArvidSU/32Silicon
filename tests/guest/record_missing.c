// link: $SDK/usr/lib/libz.1.dylib
// The launch record names each function that is not there with the library the program expects it from, so that a
// report tells which library is missing.
#include <crt_externs.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern const char *zlibVersion(void);
extern unsigned long crc32(unsigned long, const unsigned char *, unsigned);

static void field(const char *text, const char *name)
{
    char start[64];
    snprintf(start, sizeof(start), "\"%s\": {", name);
    const char *from = strstr(text, start), *to = from ? strchr(from, '}') : NULL;
    printf("%.*s\n", from && to ? (int)(to - from + 1) : 7, from && to ? from : "nothing");
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        for (int k = 0; k < 3; ++k) zlibVersion();
        return crc32(0, (const unsigned char *)"a", 1) != 0xe8b7be43;
    }
    char record[1024], setting[1100], *environment[256];
    int count = 0, status = 0;
    pid_t pid = 0;
    snprintf(record, sizeof(record), "%s/record_missing.%d.json", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)getpid());
    snprintf(setting, sizeof(setting), "S32_RECORD=%s", record);
    for (char **e = *_NSGetEnviron(); *e && count < 254; ++e)
        if (strncmp(*e, "S32_RECORD", 10)) environment[count++] = *e;
    environment[count++] = setting;
    environment[count] = NULL;
    char *arguments[] = {argv[0], "child", NULL};
    if (posix_spawn(&pid, argv[0], NULL, NULL, arguments, environment)) return 1;
    waitpid(pid, &status, 0);
    printf("child %d\n", WEXITSTATUS(status));
    char text[65536] = "";
    FILE *f = fopen(record, "r");
    if (f) {
        text[fread(text, 1, sizeof(text) - 1, f)] = 0;
        fclose(f);
    }
    unlink(record);
    field(text, "missing");
    field(text, "missing_from");
    return 0;
}
