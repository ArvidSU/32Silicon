// sdk: 10.6
#include <arpa/inet.h>
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <membership.h>
#include <net/ethernet.h>
#include <net/if_dl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/ip6.h>
#include <nl_types.h>
#include <pthread.h>
#include <pwd.h>
#include <resolv.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/acl.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <util.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void network(void)
{
    char text[128];
    struct hostent *h;
    printf("hstrerror %s; %s; %s\n", hstrerror(HOST_NOT_FOUND), hstrerror(TRY_AGAIN), hstrerror(NO_DATA));
    int found = 0;
    sethostent(1);
    while ((h = gethostent())) found += !strcmp(h->h_name, "localhost");
    endhostent();
    printf("hosts name localhost %d", found > 0);
    printf(" netgroup %d", innetgr("nothing", "host", "user", "domain"));
    char *a, *b, *c;
    setnetgrent("nothing");
    printf(" %d", getnetgrent(&a, &b, &c));
    endnetgrent();
    unsigned char net[4] = {10, 1, 2, 0};
    printf(" inet_net_ntop %s", inet_net_ntop(AF_INET, net, 24, text, sizeof(text)));
    printf(" inet_neta %s", inet_neta(0x0a0102, text, sizeof(text)));
    unsigned char nsap[] = {0x47, 0, 5, 0x80, 1};
    printf(" nsap %s", inet_nsap_ntoa(5, nsap, text));
    unsigned char back[8];
    printf(" %d %02x%02x\n", inet_nsap_addr("0x4700.05", back, sizeof(back)), back[0], back[2]);
    struct ether_addr e;
    char host[64] = "";
    printf("ether_line %d", ether_line("1:2:3:a:b:c  somewhere", &e, host));
    printf(" %s %s", ether_ntoa(&e), host);
    printf(" ntohost %d hostton %d\n", ether_ntohost(host, &e) != 0, ether_hostton("nowhere", &e) != 0);
    struct in_addr four = {inet_addr("1.2.3.4")};
    printf("addr2ascii %s", addr2ascii(AF_INET, &four, sizeof(four), text));
    printf(" ascii2addr %d", ascii2addr(AF_INET, "5.6.7.8", &four));
    printf(" %s\n", inet_ntoa(four));
    int pair[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, pair);
    uid_t uid = 99;
    gid_t gid = 99;
    int r = getpeereid(pair[0], &uid, &gid);
    printf("getpeereid %d %d %d sockatmark %d\n", r, uid == geteuid(), gid == getegid(), sockatmark(pair[0]));
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in in = {sizeof(in), AF_INET};
    r = bindresvport(s, &in);
    printf("bindresvport %d %d", r, errno);
    int port = 600;
    r = rresvport(&port);
    printf(" rresvport %d %d %d\n", r, errno, rresvport_af(&port, AF_INET6));
    printf("inet6_option_space %d rthdr_space %d %d", inet6_option_space(2), (int)inet6_rthdr_space(IPV6_RTHDR_TYPE_0, 2), (int)inet6_rthdr_space(1, 2));
    char header[256] = "";
    struct cmsghdr *m = inet6_rthdr_init(header, IPV6_RTHDR_TYPE_0);
    struct in6_addr six;
    inet_pton(AF_INET6, "fe80::1", &six);
    printf(" add %d", inet6_rthdr_add(m, &six, IPV6_RTHDR_LOOSE));
    printf(" last %d", inet6_rthdr_lasthop(m, IPV6_RTHDR_LOOSE));
    printf(" segments %d flags %d\n", inet6_rthdr_segments(m), inet6_rthdr_getflags(m, 0));
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(pair[1], &readable);
    struct timespec wait = {0, 5000000};
    r = pselect(pair[1] + 1, &readable, NULL, NULL, &wait, NULL);
    write(pair[0], "x", 1);
    FD_SET(pair[1], &readable);
    printf("pselect %d %d\n", r, pselect(pair[1] + 1, &readable, NULL, NULL, &wait, NULL));
}

static void people(void)
{
    int groups[64], count = 64;
    int r = getgrouplist("root", 0, groups, &count);
    printf("getgrouplist %d %d first %d", r, count > 0, groups[0]);
    gid_t mine[64];
    int n = getgroups(64, mine), inside = 0;
    for (int k = 0; k < n; ++k) inside += mine[k] == getgid();
    printf(" getgroups %d %d\n", n > 0, inside);
    uuid_t uuid, group;
    uid_t id = 77;
    int type = -1, member = -1;
    r = mbr_uid_to_uuid(0, uuid);
    r += mbr_gid_to_uuid(0, group);
    r += mbr_uuid_to_id(uuid, &id, &type);
    printf("root %d id %d type %d", r, id, type);
    r = mbr_check_membership(uuid, group, &member);
    printf(" in wheel %d %d", r, member);
    nt_sid_t sid;
    r = mbr_uuid_to_sid(uuid, &sid);
    uuid_t again;
    printf(" sid %d revision %d back %d\n", r, sid.sid_kind, mbr_sid_to_uuid(&sid, again) == 0 && !memcmp(again, uuid, 16));
    setpassent(1);
    struct passwd *p = getpwent();
    printf("setpassent %d setgroupent %d\n", p != NULL, setgroupent(1) != 99 && getgrent() != NULL);
    printf("policy %d", getiopolicy_np(IOPOL_TYPE_DISK, IOPOL_SCOPE_PROCESS));
    printf(" set %d", setiopolicy_np(IOPOL_TYPE_DISK, IOPOL_SCOPE_PROCESS, IOPOL_THROTTLE));
    printf(" %d", getiopolicy_np(IOPOL_TYPE_DISK, IOPOL_SCOPE_PROCESS));
    errno = 0;
    printf(" nice %d %d\n", nice(0) >= 0, errno);
    char terminal[L_ctermid] = "";
    printf("ctermid_r %s ttyslot %d", ctermid_r(terminal), ttyslot() >= 0);
    printf(" setregid %d setreuid %d", setregid((gid_t)-1, (gid_t)-1), setreuid((uid_t)-1, (uid_t)-1));
    uuid_t machine;
    struct timespec wait = {1, 0};
    printf(" gethostuuid %d\n", gethostuuid(machine, &wait));
    printf("not allowed: %d", setlogin("nobody"));
    printf(" %d", errno);
    printf(" revoke %d", revoke("/dev/nothing"));
    printf(" %d\n", errno);
}

static void lists(void)
{
    char path[] = "/tmp/s32aclXXXXXX";
    int fd = mkstemp(path);
    acl_t a = acl_init(4);
    acl_entry_t e = NULL, first = NULL;
    printf("acl entry %d", acl_create_entry_np(&a, &first, ACL_FIRST_ENTRY));
    acl_permset_t set;
    acl_flagset_t flags;
    uuid_t who;
    mbr_uid_to_uuid(0, who);
    printf(" tag %d qualifier %d", acl_set_tag_type(first, ACL_EXTENDED_ALLOW), acl_set_qualifier(first, who));
    acl_get_permset(first, &set);
    printf(" clear %d", acl_clear_perms(set));
    acl_add_perm(set, ACL_READ_DATA), acl_add_perm(set, ACL_WRITE_DATA), acl_delete_perm(set, ACL_WRITE_DATA);
    printf(" read %d write %d set %d", acl_get_perm_np(set, ACL_READ_DATA), acl_get_perm_np(set, ACL_WRITE_DATA), acl_set_permset(first, set));
    acl_get_flagset_np(first, &flags);
    printf(" flags %d", acl_clear_flags_np(flags));
    acl_add_flag_np(flags, ACL_ENTRY_FILE_INHERIT);
    printf(" %d", acl_get_flag_np(flags, ACL_ENTRY_FILE_INHERIT));
    printf(" %d %d\n", acl_delete_flag_np(flags, ACL_ENTRY_FILE_INHERIT), acl_get_flag_np(flags, ACL_ENTRY_FILE_INHERIT));
    char *text = acl_to_text(a, NULL);
    printf("text %s", text ? strchr(text, '\n') + 1 : "none\n");
    int r = acl_set_fd(fd, a);
    printf("set %d", r);
    acl_t got = acl_get_fd(fd), same = acl_get_fd_np(fd, ACL_TYPE_EXTENDED), link = acl_get_link_np(path, ACL_TYPE_EXTENDED);
    printf(" got %d %d %d", got != NULL, same != NULL, link != NULL);
    printf(" valid %d %d", acl_valid(a), acl_valid_fd_np(fd, ACL_TYPE_EXTENDED, a));
    printf(" %d", acl_valid_file_np(path, ACL_TYPE_EXTENDED, a));
    printf(" again %d", acl_set_fd_np(fd, a, ACL_TYPE_EXTENDED));
    printf(" link %d", acl_set_link_np(path, ACL_TYPE_EXTENDED, a));
    if (got) {
        printf(" entry %d", acl_get_entry(got, ACL_FIRST_ENTRY, &e));
        printf(" delete %d", acl_delete_entry(got, e));
        printf(" more %d", acl_get_entry(got, ACL_FIRST_ENTRY, &e));
    }
    errno = 0;
    r = acl_calc_mask(&a);
    printf(" mask %d %d", r, errno);
    errno = 0;
    r = acl_delete_def_file("/tmp");
    printf(" default %d %d\n", r, errno);
    ssize_t size = acl_size(a);
    void *room = malloc((size_t)size);
    printf("external %d", (int)(acl_copy_ext(room, a, size) == size));
    acl_t in = acl_copy_int(room);
    printf(" back %d native %d", in != NULL, (int)(acl_copy_ext_native(room, a, size) == size));
    in = acl_copy_int_native(room);
    printf(" back %d\n", in != NULL);
    close(fd), unlink(path);
}

static void *worker(void *arg) { return arg; }

static void threads(void)
{
    pthread_attr_t a;
    pthread_attr_init(&a);
    static char stack[65536 * 2] __attribute__((aligned(4096)));
    printf("stack address %d", pthread_attr_setstackaddr(&a, stack + sizeof(stack)));
    void *address = NULL;
    pthread_attr_getstackaddr(&a, &address);
    printf(" %d", address == stack + sizeof(stack));
    pthread_mutexattr_t ma;
    pthread_mutex_t m;
    pthread_mutexattr_init(&ma);
    pthread_mutex_init(&m, &ma);
    int ceiling = -1, old = -1;
    int r = pthread_mutex_getprioceiling(&m, &ceiling);
    printf(" ceiling %d %d", r, pthread_mutex_setprioceiling(&m, 20, &old));
    pthread_condattr_t ca;
    pthread_condattr_init(&ca);
    int shared = -1;
    r = pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_PRIVATE);
    pthread_condattr_getpshared(&ca, &shared);
    printf(" shared %d %d", r, shared == PTHREAD_PROCESS_PRIVATE);
    pthread_rwlock_t l;
    printf(" rwlock %d", pthread_rwlock_init(&l, NULL));
    printf(" %d %d %d\n", pthread_rwlock_rdlock(&l), pthread_rwlock_tryrdlock(&l), pthread_rwlock_trywrlock(&l));
    pthread_cond_t c = PTHREAD_COND_INITIALIZER;
    pthread_t t;
    pthread_create(&t, NULL, worker, NULL);
    pthread_join(t, NULL);
    printf("signal one thread %d", pthread_cond_signal_thread_np(&c, NULL));
    uid_t uid = 0;
    gid_t gid = 0;
    errno = 0;
    r = pthread_getugid_np(&uid, &gid);
    printf(" ugid %d %d", r, errno);
    sem_t s;
    errno = 0;
    r = sem_destroy(&s);
    printf(" sem_destroy %d %d\n", r, errno);
}

static volatile int alarms;
static void on_alarm(int s) { ++alarms; }

static void signals_and_time(void)
{
    sigset_t set;
    sigfillset(&set);
    printf("sigfillset %x", (unsigned)set);
    sigdelset(&set, SIGINT);
    printf(" sigdelset %x %d", (unsigned)set, sigismember(&set, SIGINT));
    printf(" bsd_signal %d", bsd_signal(SIGALRM, on_alarm) == SIG_DFL);
    unsigned left = ualarm(5000, 0);
    for (int k = 0; k < 400 && !alarms; ++k) usleep(1000);
    printf(" ualarm %u %d", left, alarms);
    ualarm(5000, 0);
    int r = sigpause(0);
    printf(" sigpause %d %d %d\n", r, errno, alarms);
    printf("time2posix %ld posix2time %ld", (long)time2posix(1000), (long)posix2time(1000));
    setenv("TZ", "America/New_York", 1);
    tzset();
    time_t t = 0;
    int hour = localtime(&t)->tm_hour;
    tzsetwall();
    unsetenv("TZ");
    printf(" new york %d\n", hour);
    pid_t child = fork();
    if (!child) { setpgrp(); _exit(getpgrp() == getpid() ? 4 : 5); }
    int status = 0;
    waitpid(child, &status, 0);
    printf("setpgrp %d", WEXITSTATUS(status));
    child = fork();
    if (!child) { char *const args[] = {"sh", "-c", "exit 6", NULL}; execvP("sh", "/nowhere:/bin", args); _exit(1); }
    waitpid(child, &status, 0);
    printf(" execvP %d", WEXITSTATUS(status));
    child = fork();
    if (!child) { execlp("sh", "sh", "-c", "exit 7", (char *)NULL); _exit(1); }
    waitpid(child, &status, 0);
    printf(" execlp %d", WEXITSTATUS(status));
    child = fork();
    if (!child) { setpgid(0, 0); pause(); _exit(1); }
    setpgid(child, child);
    printf(" killpg %d", killpg(child, SIGTERM));
    waitpid(child, &status, 0);
    printf(" ended by %d\n", WTERMSIG(status));
}

static void terminals(void)
{
    int m = posix_openpt(O_RDWR | O_NOCTTY);
    printf("posix_openpt %d grantpt %d unlockpt %d", m >= 0, grantpt(m), unlockpt(m));
    char *name = ptsname(m);
    int s = open(name, O_RDWR | O_NOCTTY);
    printf(" slave %d", s >= 0);
    struct termios t;
    tcgetattr(s, &t);
    printf(" speed %d", cfsetspeed(&t, B9600));
    printf(" %d %d", (int)cfgetispeed(&t), (int)cfgetospeed(&t));
    t.c_oflag = 0, t.c_lflag = 0;
    printf(" set %d flow %d", tcsetattr(s, TCSANOW, &t), tcflow(s, TCOON));
    write(s, "hello", 5);
    char text[16] = "";
    read(m, text, 15);
    printf(" read %s drain %d", text, tcdrain(s));
    errno = 0;
    printf(" tcgetpgrp %d", (int)tcgetpgrp(s) > 0);
    int fds[2];
    pipe(fds);
    int r = tcgetsid(fds[0]);
    printf(" %d %d", r, errno);
    r = tcsetpgrp(fds[0], getpgrp());
    printf(" %d %d\n", r, errno);
    int master = -1;
    pid_t child = forkpty(&master, NULL, NULL, NULL);
    if (!child) { printf("tty %d", isatty(0)); fflush(stdout); usleep(50000); _exit(0); }
    memset(text, 0, sizeof(text));
    read(master, text, 15);
    int status;
    waitpid(child, &status, 0);
    printf("forkpty %s %d\n", text, WEXITSTATUS(status));
}

static void leftovers(void)
{
    nl_catd c = catopen("nothing", 0);
    printf("catopen %d catgets %s catclose %d\n", c == (nl_catd)-1, catgets(c, 1, 1, "default"), catclose(c));
    char path[] = "/tmp/s32errXXXXXX";
    int fd = mkstemp(path);
    FILE *f = fdopen(fd, "r+");
    err_set_file(f);
    errno = ENOENT;
    warn("one %d", 1);
    warnx("two");
    warnc(EACCES, "three");
    rewind(f);
    char line[128];
    while (fgets(line, sizeof(line), f)) printf("%s", strchr(line, ':') ? strchr(line, ':') + 2 : line);
    err_set_file(NULL);
    unlink(path);
    DIR *d = __opendir2("/usr", DTF_NODUP | DTF_HIDEW);
    int bin = 0;
    for (struct dirent *e; d && (e = readdir(d));) bin += !strcmp(e->d_name, "bin");
    printf("__opendir2 %d\n", bin);
    char options[] = "size=5,fast,unknown", *rest = options, *value = NULL;
    char *const known[] = {"fast", "size", NULL};
    int r = getsubopt(&rest, known, &value);
    printf("getsubopt %d %s", r, value);
    r = getsubopt(&rest, known, &value);
    printf(" %d %s", r, value ? value : "none");
    r = getsubopt(&rest, known, &value);
    printf(" %d %s\n", r, suboptarg);
    printf("sys_nerr %d\n", sys_nerr);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    network();
    people();
    lists();
    threads();
    signals_and_time();
    terminals();
    leftovers();
    return 0;
}
