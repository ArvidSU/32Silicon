// A handler that cleans up, puts the default action back and raises its signal again, as Allegro's does, ends the
// program by that signal, whatever the main thread waits for meanwhile.
#include <crt_externs.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static pthread_mutex_t held = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t never = PTHREAD_COND_INITIALIZER;

static volatile int stop;

static void leave(int sig)
{
    write(1, "handler\n", 8);
    signal(sig, SIG_DFL);
    raise(sig);
}

static void *holder(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&held);
    write(1, "ready\n", 6);
    for (;;) usleep(20000);
    return NULL;
}

static int child(const char *how)
{
    pthread_t thread;
    signal(SIGTERM, leave);
    pthread_create(&thread, NULL, holder, NULL);
    usleep(100000);
    if (!strcmp(how, "lock")) pthread_mutex_lock(&held);
    if (!strcmp(how, "condition")) {
        pthread_mutex_t mine = PTHREAD_MUTEX_INITIALIZER;
        pthread_mutex_lock(&mine);
        for (;;) pthread_cond_wait(&never, &mine);
    }
    if (!strcmp(how, "work")) while (!stop) {}
    for (;;) usleep(20000);
}

int main(int argc, char **argv)
{
    if (argc > 1) return child(argv[1]);
    const char *how[] = {"lock", "condition", "work", "sleep"};
    for (int k = 0; k < 4; ++k) {
        char *arguments[] = {argv[0], (char *)how[k], NULL};
        pid_t pid = 0;
        int status = 0, waited = 0;
        printf("%s\n", how[k]);
        fflush(stdout);
        if (posix_spawn(&pid, argv[0], NULL, NULL, arguments, *_NSGetEnviron())) return 1;
        usleep(700000);
        kill(pid, SIGTERM);
        while (waited < 60 && waitpid(pid, &status, WNOHANG) == 0) {
            usleep(50000);
            ++waited;
        }
        if (waited == 60) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
        }
        printf("%s signal %d\n", waited < 60 ? "ended" : "still there", WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    }
    return 0;
}
