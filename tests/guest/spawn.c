// sdk: 10.6
#include <crt_externs.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int result(pid_t pid)
{
    int status;
    if (pid <= 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) return -1;
    return WEXITSTATUS(status);
}

static int matches(const char *key, const char *value)
{
    const char *actual = getenv(key);
    return actual && !strcmp(actual, value);
}

static int child(int argc, char **argv)
{
    int mac = argc == 4;
    if (argc < 3 || strcmp(argv[0], "--helper name") || strcmp(argv[2], "two words")) return 40;
    if (mac && !strcmp(argv[1], "empty")) return getenv("PARENT_ONLY") ? 42 : 23;
    if (mac && matches("HELPER", "ok")) goto inherited;
    if (!matches("S32_HEADLESS", "1") || !matches("S32_MUTE", "1") || !matches("S32_NO_NETWORK", "1")) return 41;
    if (getenv("PARENT_ONLY") || getenv("S32_PARENT_ONLY")) return 42;
    if (!strcmp(argv[1], "empty")) return matches("S32_OS_VERSION", "10.7") ? 23 : 43;
    if (!matches("S32_OS_VERSION", "10.9") || !matches("HELPER", "ok")) return 44;
    sigset_t mask;
inherited:
    if (sigprocmask(SIG_BLOCK, NULL, &mask) || !sigismember(&mask, SIGUSR1)) return 45;
    char ch;
    if (read(0, &ch, 1) != 0 || write(1, "hello", 5) != 5) return 46;
    return 17;
}

int main(int argc, char **argv)
{
    if (argc > 1) return child(argc, argv);
    char self[1024];
    uint32_t len = sizeof(self);
    if (_NSGetExecutablePath(self, &len)) return 1;
    setenv("S32_OS_VERSION", "10.7", 1);
    setenv("PARENT_ONLY", "private", 1);
    setenv("S32_PARENT_ONLY", "private", 1);
    /* on a real Mac no S32_ settings reach the child */
    char *args[] = {"--helper name", "pipe", "two words", getenv("S32_HEADLESS") ? NULL : "mac", NULL};
    char *env[] = {"HELPER=ok", "S32_OS_VERSION=10.9", NULL};
    char *empty[] = {NULL};

    posix_spawnattr_t attr;
    sigset_t mask, def, got_mask = 0, got_def = 0;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigemptyset(&def);
    sigaddset(&def, SIGPIPE);
    short flags = POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP;
    short got_flags = 0;
    pid_t group = -1;
    cpu_type_t arch = CPU_TYPE_I386, got_arch = 0;
    size_t n = 0;
    int err = posix_spawnattr_init(&attr);
    err |= posix_spawnattr_setflags(&attr, flags);
    err |= posix_spawnattr_setpgroup(&attr, 0);
    err |= posix_spawnattr_setsigmask(&attr, &mask);
    err |= posix_spawnattr_setsigdefault(&attr, &def);
    err |= posix_spawnattr_setbinpref_np(&attr, 1, &arch, &n);
    err |= posix_spawnattr_getflags(&attr, &got_flags);
    err |= posix_spawnattr_getpgroup(&attr, &group);
    err |= posix_spawnattr_getsigmask(&attr, &got_mask);
    err |= posix_spawnattr_getsigdefault(&attr, &got_def);
    err |= posix_spawnattr_getbinpref_np(&attr, 1, &got_arch, &n);
    printf("attributes %d flags %d group %d signals %d arch %d\n", err, flags == got_flags, group == 0,
           mask == got_mask && def == got_def, n == 1 && got_arch == arch);

    int fds[2];
    if (pipe(fds)) return 2;
    posix_spawn_file_actions_t actions;
    err = posix_spawn_file_actions_init(&actions);
    err |= posix_spawn_file_actions_addclose(&actions, fds[0]);
    err |= posix_spawn_file_actions_adddup2(&actions, fds[1], 1);
    err |= posix_spawn_file_actions_addclose(&actions, fds[1]);
    err |= posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    pid_t pid = -1;
    int rc = posix_spawn(&pid, self, &actions, &attr, args, env);
    err |= posix_spawn_file_actions_destroy(&actions);
    err |= posix_spawnattr_destroy(&attr);
    close(fds[1]);
    char output[16] = {0};
    int bytes = (int)read(fds[0], output, sizeof(output) - 1);
    close(fds[0]);
    printf("actions %d spawn %d child %d output %d %s\n", err, rc, rc ? -1 : result(pid), bytes, output);

    args[1] = "empty";
    char *name = strrchr(self, '/');
    if (!name) return 3;
    *name = 0;
    if (chdir(self)) return 4;
    *name++ = '/';
    setenv("PATH", "/no-such-dir::/bin", 1);
    rc = posix_spawnp(&pid, name, NULL, NULL, args, empty);
    printf("search child %d\n", rc ? -1 : result(pid));
    char *sh[] = {"sh", "-c", "test \"$HELPER\" = ok && test -z \"$S32_MUTE$PARENT_ONLY\" && exit 13", NULL};
    rc = posix_spawnp(&pid, "sh", NULL, NULL, sh, env);
    printf("native child %d\n", rc ? -1 : result(pid));
    setenv("HELPER", "first", 1);
    setenv("HELPER", "second", 1);
    setenv("HELPER", "ignored", 0);
    putenv("PUT_HELPER=third");
    unsetenv("PARENT_ONLY");
    sh[2] = "test \"$HELPER:$PUT_HELPER:$PARENT_ONLY\" = second:third: && exit 15";
    rc = posix_spawn(&pid, "/bin/sh", NULL, NULL, sh, *_NSGetEnviron());
    printf("current environment %d shared %d\n", rc ? -1 : result(pid), environ == *_NSGetEnviron());
    errno = ERANGE;
    rc = posix_spawnp(&pid, "no-such-helper-s32", NULL, NULL, args, empty);
    printf("missing %d errno unchanged %d\n", rc == ENOENT, errno == ERANGE);

    char path[1024];
    snprintf(path, sizeof(path), "%s/no-exec-XXXXXX", getenv("TMPDIR"));
    int fd = mkstemp(path);
    if (fd < 0) return 5;
    int src = open(self, O_RDONLY);
    char block[4096];
    ssize_t size;
    while ((size = read(src, block, sizeof(block))) > 0)
        if (write(fd, block, size) != size) return 6;
    close(src);
    close(fd);
    rc = posix_spawn(&pid, path, NULL, NULL, args, empty);
    if (!rc) result(pid);
    printf("permission denied %d\n", rc == EACCES);
    unlink(path);
    fflush(stdout);
    pid = fork();
    if (pid == 0) {
        execve(self, args, empty);
        _exit(99);
    }
    printf("exec child %d\n", result(pid));
    return 0;
}
