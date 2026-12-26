#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <execinfo.h>
#include <fcntl.h>
#include <grp.h>
#include <mach/mach.h>
#include <mach/clock.h>
#include <mach/mach_vm.h>
#include <mach-o/getsect.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <termios.h>
#include <ulimit.h>
#include <unistd.h>
#include <util.h>

int inet_aton(const char *, struct in_addr *);

static void group(const char *what, struct group *g)
{
    printf("%s", what);
    if (g) printf(" %s '%s' %d members %d first %s", g->gr_name, g->gr_passwd, (int)g->gr_gid, g->gr_mem[0] != NULL, g->gr_mem[0] ? g->gr_mem[0] : "-");
    else printf(" none");
    printf("\n");
}

__attribute__((noinline)) static int depth(int n, void **list) { return n ? depth(n - 1, list) + (n < 0) : backtrace(list, 20); }

static void last_words(int status) { printf("exit handler %d\n", status); fflush(stdout); }

static int child(int kind)
{
    fflush(stdout);
    pid_t pid = fork();
    if (!pid) {
        dup2(1, 2);
        errno = ENOENT;
        if (kind == 0) err(3, "file %d", 7);
        if (kind == 1) errx(4, "plain %s", "text");
        if (kind == 2) errc(5, EACCES, "code");
        if (kind == 3) { err_set_exit(last_words); errx(6, NULL); }
        if (kind == 4) { warn("warning %s", "one"); warnx("warning two"); warnc(EPERM, "warning three"); warn(NULL); }
        _exit(9);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WEXITSTATUS(status);
}

int main(void)
{
    setprogname("libc_ipc");
    group("getgrgid", getgrgid(0));
    group("getgrnam", getgrnam("staff"));
    group("getgrnam missing", getgrnam("no-such-group"));
    struct group g, *gp;
    char space[2000];
    int r = getgrgid_r(20, &g, space, sizeof(space), &gp);
    group("getgrgid_r", r ? NULL : gp);
    r = getgrnam_r("wheel", &g, space, 4, &gp);
    printf("small %d %d\n", r, gp == NULL);
    r = getgrnam_r("wheel", &g, space, sizeof(space), &gp);
    group("getgrnam_r", gp);
    struct passwd p, *pp;
    r = getpwuid_r(0, &p, space, sizeof(space), &pp);
    printf("getpwuid_r %d %s %d %s %s '%s'\n", r, p.pw_name, (int)p.pw_uid, p.pw_dir, p.pw_shell, p.pw_class);
    r = getpwnam_r("daemon", &p, space, sizeof(space), &pp);
    printf("getpwnam_r %d %s %d %s\n", r, p.pw_name, (int)p.pw_uid, p.pw_dir);
    r = getpwnam_r("no-such-user", &p, space, sizeof(space), &pp);
    printf("getpwnam_r missing %d %d\n", r, pp == NULL);
    printf("user_from_uid %s %s %s\n", user_from_uid(0, 0), user_from_uid(54321, 0), user_from_uid(54321, 1) ? "text" : "null");
    printf("group_from_gid %s %s\n", group_from_gid(0, 0), group_from_gid(54321, 0));

    for (int k = 0; k < 5; ++k) printf("status %d\n", child(k));

    struct in_addr in;
    const char *hosts[] = {"127.0.0.1", "10.1", "0x7f000001", "1.2.3.4.5", "abc", "255.255.255.255"};
    for (int k = 0; k < 6; ++k) {
        in.s_addr = 0;
        r = inet_aton(hosts[k], &in);
        printf("inet_aton %s %d %08x network %08x\n", hosts[k], r, ntohl(in.s_addr), inet_network(hosts[k]));
    }
    in.s_addr = inet_addr("10.1.2.3");
    printf("parts %x %x %s\n", inet_lnaof(in), inet_netof(in), inet_ntoa(inet_makeaddr(10, 0x010203)));
    char name[IFNAMSIZ] = "";
    unsigned index = if_nametoindex("lo0");
    printf("if %u %s %u errno %d\n", index, if_indextoname(index, name), if_nametoindex("nope9"), errno);
    struct if_nameindex *names = if_nameindex();
    printf("if_nameindex %u %s\n", names[0].if_index, names[0].if_name);
    if_freenameindex(names);
    struct ether_addr *ea = ether_aton("0:1b:63:a:B:ff");
    printf("ether %s %d\n", ether_ntoa(ea), ether_aton("nonsense") == NULL);
    struct sockaddr_dl dl;
    memset(&dl, 0, sizeof(dl));
    dl.sdl_len = sizeof(dl);
    link_addr("en0:0.1b.63.a.b.c", &dl);
    printf("link %s %d %d\n", link_ntoa(&dl), dl.sdl_nlen, dl.sdl_alen);

    int id = semget(IPC_PRIVATE, 3, IPC_CREAT | 0600);
    unsigned short values[3] = {1, 2, 3}, got[3] = {0};
    union semun u;
    u.array = values;
    r = semctl(id, 0, SETALL, u);
    printf("semget %d setall %d", id >= 0, r);
    struct sembuf ops[2] = {{0, 4, 0}, {2, -3, 0}};
    r = semop(id, ops, 2);
    u.array = got;
    printf(" semop %d getall %d", r, semctl(id, 0, GETALL, u));
    printf(" %d %d %d", got[0], got[1], got[2]);
    struct sembuf wait = {2, -1, IPC_NOWAIT};
    r = semop(id, &wait, 1);
    printf(" nowait %d %d\n", r, errno);
    struct semid_ds sd;
    u.buf = &sd;
    r = semctl(id, 0, IPC_STAT, u);
    printf("sem stat %d count %d mode %o owner %d times %d %d", r, sd.sem_nsems, sd.sem_perm.mode & 0777, sd.sem_perm.uid == getuid(), sd.sem_otime != 0, sd.sem_ctime != 0);
    u.val = 8;
    r = semctl(id, 1, SETVAL, u);
    printf(" setval %d %d", r, semctl(id, 1, GETVAL, u));
    r = semctl(id, 0, IPC_RMID, u);
    printf(" remove %d\n", r);

    int q = msgget(IPC_PRIVATE, IPC_CREAT | 0600);
    if (q < 0) printf("msgget errno %d\n", errno);
    else {
        struct { long type; char text[20]; } m = {5, "hello"}, back = {0, ""};
        r = msgsnd(q, &m, 6, 0);
        m.type = 9;
        strcpy(m.text, "nine");
        msgsnd(q, &m, 5, 0);
        struct msqid_ds md;
        printf("msgsnd %d", r);
        r = msgctl(q, IPC_STAT, &md);
        printf(" stat %d count %d mode %o sender %d", r, (int)md.msg_qnum, md.msg_perm.mode & 0777, md.msg_lspid == getpid());
        r = (int)msgrcv(q, &back, 20, 9, 0);
        printf(" msgrcv %d %ld %s", r, back.type, back.text);
        r = (int)msgrcv(q, &back, 20, 0, 0);
        printf(" %d %ld %s", r, back.type, back.text);
        r = (int)msgrcv(q, &back, 20, 0, IPC_NOWAIT);
        printf(" empty %d %d", r, errno);
        r = msgctl(q, IPC_RMID, NULL);
        printf(" remove %d\n", r);
    }
    r = (int)ftok("/", 3);
    printf("ftok %x missing %d\n", (unsigned)r >> 24, (int)ftok("/no/such", 3));

    int master, slave;
    struct winsize size = {25, 80, 0, 0};
    r = openpty(&master, &slave, NULL, NULL, &size);
    struct termios t;
    int s = tcgetattr(slave, &t);
    printf("openpty %d tcgetattr %d %x %x %x %x cc %d %d speed %d %d\n", r, s, (unsigned)t.c_iflag, (unsigned)t.c_oflag,
           (unsigned)t.c_cflag, (unsigned)t.c_lflag, t.c_cc[VINTR], t.c_cc[VEOF], (int)cfgetispeed(&t), (int)cfgetospeed(&t));
    cfsetispeed(&t, B38400);
    cfsetospeed(&t, B19200);
    t.c_lflag &= ~(tcflag_t)ECHO;
    t.c_cc[VMIN] = 3;
    s = tcsetattr(slave, TCSANOW, &t);
    struct termios after;
    tcgetattr(slave, &after);
    printf("tcsetattr %d echo %d min %d speed %d %d\n", s, (after.c_lflag & ECHO) != 0, after.c_cc[VMIN], (int)after.c_ispeed, (int)after.c_ospeed);
    cfmakeraw(&t);
    printf("raw %x %x %x %x\n", (unsigned)t.c_iflag, (unsigned)t.c_oflag, (unsigned)t.c_cflag, (unsigned)t.c_lflag);
    s = tcgetattr(open("/dev/null", 0), &t);
    printf("not a terminal %d %d\n", s, errno);

    void *list[20];
    int n = depth(3, list), small = backtrace(list, 2);
    printf("backtrace %d %d\n", n >= 5, small);
    char **symbols = backtrace_symbols(list, small);
    printf("symbols %d %d\n", strncmp(symbols[0], "0   ", 4), strstr(symbols[0], "main + ") != NULL);
    free(symbols);

    mach_port_t clock;
    host_get_clock_service(mach_host_self(), SYSTEM_CLOCK, &clock);
    mach_timespec_t one, two;
    r = clock_get_time(clock, &one);
    usleep(2000);
    clock_get_time(clock, &two);
    printf("clock %d later %d\n", r, two.tv_sec > one.tv_sec || two.tv_nsec > one.tv_nsec);
    mach_vm_address_t where = 0;
    r = mach_vm_allocate(mach_task_self(), &where, 8192, VM_FLAGS_ANYWHERE);
    printf("mach_vm_allocate %d %d", r, where != 0);
    strcpy((char *)(uintptr_t)where, "data");
    mach_vm_size_t copied = 0;
    char back[8] = "";
    r = mach_vm_read_overwrite(mach_task_self(), where, 5, (mach_vm_address_t)(uintptr_t)back, &copied);
    printf(" read %d %d %s", r, (int)copied, back);
    r = mach_vm_deallocate(mach_task_self(), where, 8192);
    printf(" deallocate %d\n", r);
    printf("segments %d %d\n", get_etext() < get_edata(), get_edata() <= get_end());
    printf("ulimit %d\n", ulimit(UL_GETFSIZE) != 0);
    return 0;
}
