/* A write that fails late: the flush and the close say why. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

int main(void)
{
    char path[1024], block[4096];
    struct rlimit limit;
    snprintf(path, sizeof(path), "%s/s32.XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    int fd = mkstemp(path);
    FILE *file = fdopen(fd, "wb");
    memset(block, 'x', sizeof(block));
    signal(SIGXFSZ, SIG_IGN);
    getrlimit(RLIMIT_FSIZE, &limit);
    limit.rlim_cur = 1024;
    setrlimit(RLIMIT_FSIZE, &limit);
    size_t count = fwrite(block, 1, 1500, file);
    errno = 0;
    int result = fflush(file);
    int why = errno;
    fclose(file);
    limit.rlim_cur = limit.rlim_max;
    setrlimit(RLIMIT_FSIZE, &limit);
    unlink(path);
    printf("write %zu flush %d %s\n", count, result, strerror(why));
    return 0;
}
