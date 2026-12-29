/* A program that ends without a chance to write what it still holds leaves its last lines in 32Silicon's log file. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (getenv("S32_TEST_LOG")) {
        printf("last line of the output\n");
        fprintf(stderr, "last line of the errors\n");
        kill(getpid(), SIGKILL);
    }
    char runtime[1024] = "", command[4096], line[512];
    FILE *f = popen("ps -o comm= -p $PPID", "r");
    if (!f || !fgets(runtime, sizeof(runtime), f)) return 1;
    pclose(f);
    runtime[strcspn(runtime, "\n")] = 0;
    snprintf(command, sizeof(command),
             "mkdir -p \"$TMPDIR/Short game/32Silicon\" && cp '%s' \"$TMPDIR/Short game/32Silicon/game\" && "
             "ln -s '%s' \"$TMPDIR/Short game/game\"", argv[0], runtime);
    if (system(command)) return 2;
    system("unset S32_NO_LOG_FILE; S32_TEST_LOG=1 \"$TMPDIR/Short game/game\" >/dev/null 2>&1");
    snprintf(command, sizeof(command), "%s/Library/Logs/32Silicon/Short game.log", getenv("HOME"));
    f = fopen(command, "r");
    if (!f) return 3;
    while (fgets(line, sizeof(line), f))
        if (!strncmp(line, "last", 4)) fputs(line, stdout);
    fclose(f);
    return 0;
}
