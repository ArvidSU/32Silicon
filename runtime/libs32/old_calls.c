#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>

/* the three calls that each stood for a family */

static int unknown_call(void)
{
    errno = EINVAL;
    return -1;
}

int msgsys(int which, ...)
{
    va_list args;
    va_start(args, which);
    const int a = va_arg(args, int), b = va_arg(args, int), c = va_arg(args, int), d = va_arg(args, int), e = va_arg(args, int);
    va_end(args);
    switch (which) {
    case 0: return msgctl(a, b, (struct msqid_ds *)c);
    case 1: return msgget(a, b);
    case 2: return msgsnd(a, (const void *)b, (size_t)c, d);
    case 3: return (int)msgrcv(a, (void *)b, (size_t)c, d, e);
    }
    return unknown_call();
}

int semsys(int which, ...)
{
    va_list args;
    va_start(args, which);
    const int a = va_arg(args, int), b = va_arg(args, int), c = va_arg(args, int);
    union semun d;
    d.val = va_arg(args, int);
    va_end(args);
    switch (which) {
    case 0: return semctl(a, b, c, d);
    case 1: return semget(a, b, c);
    case 2: return semop(a, (struct sembuf *)b, (size_t)c);
    }
    return unknown_call();
}

int shmsys(int which, ...)
{
    va_list args;
    va_start(args, which);
    const int a = va_arg(args, int), b = va_arg(args, int), c = va_arg(args, int);
    va_end(args);
    switch (which) {
    case 0: return (int)shmat(a, (const void *)b, c);
    case 2: return shmdt((const void *)a);
    case 3: return shmget(a, (size_t)b, c);
    case 4: return shmctl(a, b, (struct shmid_ds *)c);
    }
    return unknown_call();
}

bool compat_mode(const char *function, const char *mode)
{
    static int current = -1;
    if (current < 0) {
        const char *wanted = getenv("COMMAND_MODE");
        current = !wanted || strcasecmp(wanted, "legacy") != 0;
    }
    if (!strcasecmp(mode, "unix2003")) return current;
    if (!strcasecmp(mode, "legacy")) return !current;
    fprintf(stderr, "invalid mode %s (while checking for %s)\n", mode, function);
    return false;
}
