#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* a program with one descriptor left lists a folder whose names have accents */

static char folder[1024];

static int entries(void)
{
    int count = 0;
    DIR *dir = opendir(folder);
    if (!dir) return -errno;
    while (readdir(dir)) ++count;
    closedir(dir);
    return count;
}

static void use_up(void)
{
    int fd, last = -1;
    while ((fd = open("/dev/null", O_RDONLY)) >= 0) last = fd;
    close(last);
}

static void start(char *program, char *how)
{
    char *arguments[] = {program, how, NULL};
    fflush(stdout);
    pid_t child = fork();
    if (!child) {
        execv(program, arguments);
        _exit(1);
    }
    waitpid(child, NULL, 0);
}

static void limit(rlim_t soft, rlim_t hard)
{
    struct rlimit files;
    getrlimit(RLIMIT_NOFILE, &files);
    files.rlim_cur = soft;
    if (hard) files.rlim_max = hard;
    if (setrlimit(RLIMIT_NOFILE, &files) != 0) printf("setrlimit: %s\n", strerror(errno));
}

int main(int argc, char **argv)
{
    static const char *const names[] = {"\xc3\xa9t\xc3\xa9", "zebra", "Apple"};
    char path[1100];
    snprintf(folder, sizeof(folder), "%s/accents", getenv("TMPDIR"));
    mkdir(folder, 0755);
    for (int k = 0; k < 3; ++k) {
        snprintf(path, sizeof(path), "%s/%s", folder, names[k]);
        close(open(path, O_CREAT | O_WRONLY, 0644));
    }
    if (argc < 2) {
        start(argv[0], "soft");
        start(argv[0], "both");
        start(argv[0], "more");
        limit(64, 64);
        start(argv[0], "given");
        return 0;
    }
    if (!strcmp(argv[1], "soft")) limit(64, 0);
    if (!strcmp(argv[1], "both")) limit(64, 64);
    if (!strcmp(argv[1], "more")) limit(300, 300);
    use_up();
    int count = entries(), again = entries(), kept = open("/dev/null", O_RDONLY), over = open("/dev/null", O_RDONLY);
    struct rlimit files;
    getrlimit(RLIMIT_NOFILE, &files);
    printf("%s: %d and %d entries, limit %d, one more %s, two more %s\n", argv[1], count, again, (int)files.rlim_cur, kept >= 0 ? "opens" : "fails",
           over >= 0 ? "open" : "fail");
    return 0;
}
