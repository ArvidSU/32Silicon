// sdk: 10.6
#include <errno.h>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t hits, info_ok, context_ok, last_sig, alarms, flag;
static volatile pthread_t handler_thread;
static sigjmp_buf jump;

static void counter(int sig)
{
    ++hits;
    last_sig = sig;
    handler_thread = pthread_self();
}

static void with_info(int sig, siginfo_t *info, void *context)
{
    ++hits;
    info_ok = info && info->si_signo == sig && info->si_pid == getpid();
    context_ok = context != NULL;
}

static void jumper(int sig)
{
    siglongjmp(jump, sig);
}

static void on_alarm(int sig)
{
    ++alarms;
    flag = 1;
}

static void arm(long usec)
{
    struct itimerval t = {{0, 0}, {0, usec}};
    setitimer(ITIMER_REAL, &t, NULL);
}

static void *sender(void *unused)
{
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    usleep(20000);
    kill(getpid(), SIGUSR1);
    return NULL;
}

static void *receiver(void *unused)
{
    for (int k = 0; k < 400 && !hits; ++k) usleep(5000);
    return (void *)(long)hits;
}

static int prepared, in_parent, in_child;
static void prepare(void) { ++prepared; }
static void parent(void) { ++in_parent; }
static void child(void) { ++in_child; }

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "child")) {
        printf("child: running as %s\n", argc > 2 ? argv[2] : "?");
        fflush(stdout);
        return 7;
    }
    setvbuf(stdout, NULL, _IONBF, 0);

    struct sigaction act, old;
    memset(&act, 0, sizeof(act));
    act.sa_sigaction = with_info;
    act.sa_flags = SA_SIGINFO;
    printf("sigaction: %d\n", sigaction(SIGUSR1, &act, NULL));
    raise(SIGUSR1);
    printf("siginfo handler: hits %d info %d context %d\n", hits, info_ok, context_ok);
    sigaction(SIGUSR1, NULL, &old);
    printf("old action: siginfo %d same %d\n", (old.sa_flags & SA_SIGINFO) != 0, old.sa_sigaction == with_info);

    hits = 0;
    printf("signal old is default: %d\n", signal(SIGXCPU, counter) == SIG_DFL);
    signal(SIGUSR2, counter);
    printf("signal returns previous: %d\n", signal(SIGUSR2, counter) == counter);
    kill(getpid(), SIGUSR2);
    printf("kill self: hits %d sig %d\n", hits, last_sig == SIGUSR2);
    printf("bad signal: %d %d\n", signal(0, counter) == SIG_ERR, errno == EINVAL);

    signal(SIGUSR2, jumper);
    int jumped = sigsetjmp(jump, 1);
    if (!jumped) {
        raise(SIGUSR2);
        printf("not reached\n");
    }
    printf("siglongjmp from handler: %d\n", jumped == SIGUSR2);
    sigset_t now;
    sigprocmask(SIG_BLOCK, NULL, &now);
    printf("mask restored by siglongjmp: %d\n", !sigismember(&now, SIGUSR2));

    signal(SIGUSR2, counter);
    hits = 0;
    sigset_t block, pending;
    sigemptyset(&block);
    sigaddset(&block, SIGUSR2);
    sigprocmask(SIG_BLOCK, &block, NULL);
    raise(SIGUSR2);
    sigpending(&pending);
    printf("blocked: hits %d pending %d\n", hits, sigismember(&pending, SIGUSR2));
    sigprocmask(SIG_UNBLOCK, &block, NULL);
    printf("unblocked: hits %d\n", hits);

    memset(&act, 0, sizeof(act));
    act.sa_handler = on_alarm;
    sigaction(SIGALRM, &act, NULL);
    arm(20000);
    int r = pause();
    printf("pause: %d %d alarms %d\n", r, errno == EINTR, alarms);

    flag = 0;
    arm(20000);
    while (!flag) {
    }
    printf("busy loop interrupted: alarms %d\n", alarms);

    sigprocmask(SIG_BLOCK, NULL, &now);
    sigset_t with_alarm = now;
    sigaddset(&with_alarm, SIGALRM);
    sigprocmask(SIG_SETMASK, &with_alarm, NULL);
    arm(20000);
    usleep(60000);
    printf("alarm held: %d\n", alarms);
    r = sigsuspend(&now);
    printf("sigsuspend: %d %d alarms %d\n", r, errno == EINTR, alarms);
    sigprocmask(SIG_SETMASK, &now, NULL);

    struct itimerval t = {{0, 0}, {5, 0}}, got;
    setitimer(ITIMER_REAL, &t, NULL);
    getitimer(ITIMER_REAL, &got);
    printf("getitimer: %d\n", got.it_value.tv_sec >= 4 && got.it_value.tv_sec <= 5);
    printf("alarm remaining: %u\n", alarm(0));

    sigset_t wait_set;
    sigemptyset(&wait_set);
    sigaddset(&wait_set, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &wait_set, NULL);
    pthread_t thread;
    pthread_create(&thread, NULL, sender, NULL);
    int received = 0;
    printf("sigwait: %d %d\n", sigwait(&wait_set, &received), received == SIGUSR1);
    pthread_join(thread, NULL);
    pthread_sigmask(SIG_UNBLOCK, &wait_set, NULL);

    signal(SIGUSR1, counter);
    hits = 0;
    pthread_kill(pthread_self(), SIGUSR1);
    printf("pthread_kill self: %d on self %d\n", hits, pthread_equal(handler_thread, pthread_self()));
    hits = 0;
    pthread_create(&thread, NULL, receiver, NULL);
    usleep(10000);
    pthread_kill(thread, SIGUSR1);
    void *seen = NULL;
    pthread_join(thread, &seen);
    printf("pthread_kill other: %ld on that thread %d\n", (long)seen, pthread_equal(handler_thread, thread));

    memset(&act, 0, sizeof(act));
    act.sa_handler = counter;
    act.sa_flags = SA_RESETHAND;
    sigaction(SIGUSR1, &act, NULL);
    hits = 0;
    raise(SIGUSR1);
    sigaction(SIGUSR1, NULL, &old);
    printf("resethand: hits %d now default %d\n", hits, old.sa_handler == SIG_DFL);

    signal(SIGUSR1, counter);
    hits = 0;
    printf("sighold: %d\n", sighold(SIGUSR1));
    raise(SIGUSR1);
    printf("held hits: %d\n", hits);
    printf("sigrelse: %d hits %d\n", sigrelse(SIGUSR1), hits);
    printf("sigset hold: %d\n", sigset(SIGUSR1, SIG_HOLD) == counter);
    printf("sigset again: %d\n", sigset(SIGUSR1, counter) == SIG_HOLD);
    printf("sigignore: %d\n", sigignore(SIGUSR1));
    sigaction(SIGUSR1, NULL, &old);
    printf("ignored: %d\n", old.sa_handler == SIG_IGN);
    int before = sigblock(sigmask(SIGUSR2));
    int during = sigsetmask(before);
    printf("sigblock: %d\n", (during & sigmask(SIGUSR2)) != 0 && !(before & sigmask(SIGUSR2)));

    struct sigvec vec = {counter, 0, SV_INTERRUPT}, ovec;
    printf("sigvec: %d\n", sigvec(SIGUSR2, &vec, &ovec));
    sigaction(SIGUSR2, NULL, &old);
    printf("sigvec interrupt clears restart: %d\n", !(old.sa_flags & SA_RESTART));
    siginterrupt(SIGUSR2, 0);
    sigaction(SIGUSR2, NULL, &old);
    printf("siginterrupt 0 sets restart: %d\n", (old.sa_flags & SA_RESTART) != 0);
    sigvec(SIGUSR2, NULL, &ovec);
    printf("sigvec reads back: %d flags %d\n", ovec.sv_handler == counter, ovec.sv_flags & SV_INTERRUPT);

    stack_t ss = {malloc(65536), 65536, 0}, oss, off = {NULL, 65536, SS_DISABLE};
    sigaltstack(&off, NULL);
    printf("sigaltstack: %d\n", sigaltstack(&ss, &oss));
    printf("old altstack disabled: %d\n", (oss.ss_flags & SS_DISABLE) != 0);
    sigaltstack(NULL, &oss);
    printf("altstack reads back: %d %d\n", oss.ss_sp == ss.ss_sp, (int)oss.ss_size);
    ss.ss_size = 100;
    printf("small altstack: %d %d\n", sigaltstack(&ss, NULL), errno == ENOMEM);
    printf("strsignal: %s\n", strsignal(SIGINT));

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    size_t guard = 0, size = 0;
    void *base = NULL;
    int value = -1;
    struct sched_param param;
    pthread_attr_getguardsize(&attr, &guard);
    pthread_attr_setguardsize(&attr, 8192);
    size_t guard2 = 0;
    pthread_attr_getguardsize(&attr, &guard2);
    printf("guardsize: %lu %lu\n", (unsigned long)guard, (unsigned long)guard2);
    pthread_attr_getinheritsched(&attr, &value);
    printf("inheritsched: %d\n", value == PTHREAD_INHERIT_SCHED);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_getinheritsched(&attr, &value);
    printf("explicit: %d\n", value == PTHREAD_EXPLICIT_SCHED);
    pthread_attr_getschedpolicy(&attr, &value);
    printf("policy other: %d\n", value == SCHED_OTHER);
    pthread_attr_setschedpolicy(&attr, SCHED_RR);
    pthread_attr_getschedpolicy(&attr, &value);
    printf("policy rr: %d\n", value == SCHED_RR);
    int fifo = pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    pthread_attr_getschedpolicy(&attr, &value);
    printf("policy fifo: %d %d\n", fifo, value == SCHED_FIFO);
    pthread_attr_getschedparam(&attr, &param);
    printf("priority: %d\n", param.sched_priority);
    pthread_attr_getscope(&attr, &value);
    printf("scope system: %d, process unsupported: %d\n", value == PTHREAD_SCOPE_SYSTEM,
           pthread_attr_setscope(&attr, PTHREAD_SCOPE_PROCESS) == ENOTSUP);
    void *stack = malloc(1 << 20);
    void *aligned = (void *)(((unsigned long)stack + 4095) & ~4095ul);
    printf("setstack: %d\n", pthread_attr_setstack(&attr, aligned, 256 * 1024));
    pthread_attr_getstack(&attr, &base, &size);
    printf("getstack: %d %lu\n", base == aligned, (unsigned long)size);
    void *top = NULL;
    pthread_attr_getstackaddr(&attr, &top);
    printf("stackaddr is top: %d\n", (char *)top == (char *)aligned + 256 * 1024);
    pthread_attr_destroy(&attr);

    pthread_mutexattr_t mattr;
    pthread_mutexattr_init(&mattr);
    pthread_mutexattr_getpshared(&mattr, &value);
    printf("mutexattr pshared private: %d\n", value == PTHREAD_PROCESS_PRIVATE);
    pthread_mutexattr_setprotocol(&mattr, PTHREAD_PRIO_INHERIT);
    pthread_mutexattr_getprotocol(&mattr, &value);
    printf("protocol inherit: %d\n", value == PTHREAD_PRIO_INHERIT);
    pthread_mutexattr_setprioceiling(&mattr, 20);
    pthread_mutexattr_getprioceiling(&mattr, &value);
    printf("prioceiling: %d\n", value);
    pthread_mutexattr_destroy(&mattr);
    pthread_condattr_t cattr;
    pthread_condattr_init(&cattr);
    pthread_condattr_getpshared(&cattr, &value);
    printf("condattr private: %d\n", value == PTHREAD_PROCESS_PRIVATE);
    pthread_rwlockattr_t rattr;
    printf("rwlockattr init: %d\n", pthread_rwlockattr_init(&rattr));
    pthread_rwlockattr_setpshared(&rattr, PTHREAD_PROCESS_SHARED);
    pthread_rwlockattr_getpshared(&rattr, &value);
    printf("rwlockattr shared: %d\n", value == PTHREAD_PROCESS_SHARED);
    printf("rwlockattr destroy: %d\n", pthread_rwlockattr_destroy(&rattr));
    printf("concurrency: %d %d %d\n", pthread_getconcurrency(), pthread_setconcurrency(4), pthread_getconcurrency());
    pthread_yield_np();
    printf("threaded: %d\n", pthread_is_threaded_np());
    pthread_setname_np("signals-main");
    char name[64] = "";
    pthread_getname_np(pthread_self(), name, sizeof(name));
    printf("name: %s\n", name);
    printf("from mach thread: %d\n", pthread_equal(pthread_from_mach_thread_np(pthread_mach_thread_np(pthread_self())),
                                                   pthread_self()));

    pthread_atfork(prepare, parent, child);
    pid_t pid = fork();
    if (pid == 0) _exit(in_child == 1 && prepared == 1 ? 3 : 4);
    int status = 0;
    struct rusage usage;
    printf("wait4: %d status %d\n", wait4(pid, &status, 0, &usage) == pid, WEXITSTATUS(status));
    printf("atfork: prepare %d parent %d\n", prepared, in_parent);

    char self[1024];
    uint32_t length = sizeof(self);
    _NSGetExecutablePath(self, &length);
    pid = vfork();
    if (pid == 0) {
        char *child_argv[] = {"signals_process", "child", "execv", NULL};
        execv(self, child_argv);
        _exit(99);
    }
    waitpid(pid, &status, 0);
    printf("execv child exit: %d\n", WEXITSTATUS(status));
    pid = fork();
    if (pid == 0) {
        execl("/bin/sh", "sh", "-c", "exit 5", (char *)NULL);
        _exit(99);
    }
    siginfo_t info;
    memset(&info, 0, sizeof(info));
    printf("waitid: %d", waitid(P_PID, (id_t)pid, &info, WEXITED));
    printf(" pid %d code %d status %d\n", info.si_pid == pid, info.si_code == CLD_EXITED, info.si_status);
    pid = fork();
    if (pid == 0) {
        char *child_argv[] = {"sh", "-c", "exit 6", NULL};
        execvp("sh", child_argv);
        _exit(99);
    }
    printf("wait3: %d", wait3(&status, 0, NULL) == pid);
    printf(" status %d\n", WEXITSTATUS(status));
    errno = 0;
    printf("execve missing: %d %d\n", execve("/nonexistent/program", argv, NULL), errno == ENOENT);
    printf("execvp missing: %d %d\n", execvp("no-such-program-anywhere", argv), errno == ENOENT);
    printf("vfork child exec done\n");
    return 0;
}
