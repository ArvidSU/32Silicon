// sdk: 10.6
#include <CommonCrypto/CommonDigest.h>
#include <arpa/inet.h>
#include <crt_externs.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <malloc/malloc.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pwd.h>
#include <spawn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/times.h>
#include <sys/un.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <uuid/uuid.h>

#define E(x) (errno = 0, (int)(x)), errno

static void show(const char *label, struct tm *t) {
    printf("%s %d-%d-%d %d:%d:%d wday %d yday %d dst %d %s %ld\n", label, t->tm_year, t->tm_mon, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec, t->tm_wday, t->tm_yday, t->tm_isdst, t->tm_zone, t->tm_gmtoff);
}

static void hex(const unsigned char *p, int n) {
    while (n--)
        printf("%02x", *p++);
}

static int images;
static void count(const struct mach_header *h, intptr_t slide) { images++; }

int main(int argc, char **argv) {
    char b[512];
    static const time_t moments[] = {0, 86399, 951782400, 1234567890, 1277942400, 2147483647, -1, -86400 * 365};
    setenv("TZ", "America/New_York", 1);
    tzset();
    printf("tzname %s %s timezone %ld daylight %d\n", tzname[0], tzname[1], timezone, daylight);
    for (int i = 0; i < 8; i++) {
        struct tm t = *gmtime(&moments[i]);
        show("gm", &t);
        printf("  timegm %ld asctime %s", timegm(&t), asctime(&t));
        t = *localtime(&moments[i]);
        show("local", &t);
        printf("  mktime %ld ctime %s", mktime(&t), ctime(&moments[i]));
    }
    struct tm odd = {.tm_year = 109, .tm_mon = 13, .tm_mday = 35, .tm_hour = 25, .tm_min = 61, .tm_sec = 61, .tm_isdst = -1};
    printf("mktime normalises %ld", mktime(&odd));
    show("", &odd);
    odd = *localtime(&moments[3]);
    static const char *formats[] = {"%Y-%m-%d %H:%M:%S", "%a %A %b %B", "%c", "%x %X %p", "%y %j %U %W %w %u", "%Z %z", "%D %T %R %r", "%e|%k|%l|%I", "%C %G %g %V", "%s %n%t%%", "%h %E %Q", "%+", "%F %v"};
    for (int i = 0; i < 13; i++) {
        memset(b, 0, sizeof b);
        int n = (int)strftime(b, sizeof b, formats[i], &odd);
        printf("strftime %d '%s'\n", n, b);
    }
    printf("strftime too small %d\n", (int)strftime(b, 4, "%Y-%m", &odd));
    memset(&odd, 0, sizeof odd);
    char *rest = strptime("2009-02-13 23:31:30 rest", "%Y-%m-%d %H:%M:%S", &odd);
    printf("strptime '%s' %d %d %d difftime %g clock %d\n", rest, odd.tm_year, odd.tm_mon, odd.tm_sec, difftime(10, 5), clock() != (clock_t)-1);

    unsigned char digest[32];
    CC_SHA1_CTX sha;
    CC_SHA1("abc", 3, digest);
    hex(digest, 20);
    CC_SHA1_Init(&sha);
    CC_SHA1_Update(&sha, "a", 1);
    CC_SHA1_Update(&sha, "bc", 2);
    CC_SHA1_Final(digest, &sha);
    printf(" ");
    hex(digest, 20);
    CC_MD5("abc", 3, digest);
    printf(" ");
    hex(digest, 16);
    printf("\n");

    struct in_addr in;
    in_addr_t bad = inet_addr("1.2.3.400");
    printf("inet_addr %08x bad %08x inet_aton %d", inet_addr("192.168.1.2"), bad, inet_aton("10.1", &in));
    printf(" %s", inet_ntoa(in));
    unsigned char net[4] = {0};
    printf(" inet_net_pton %d", inet_net_pton(AF_INET, "10.20.0.0/16", net, 4));
    printf(" %d.%d ntop %s pton %d htons %x ntohl %x\n", net[0], net[1], inet_ntop(AF_INET, &in, b, 64), inet_pton(AF_INET, "nope", &in), htons(0x1234), ntohl(0x12345678));
    struct hostent *h = gethostbyname("localhost");
    printf("localhost %s type %d len %d %d.%d.%d.%d", h ? h->h_name : "null", h ? h->h_addrtype : 0, h ? h->h_length : 0, h ? (unsigned char)h->h_addr[0] : 0, h ? h->h_addr[1] : 0, h ? h->h_addr[2] : 0, h ? h->h_addr[3] : 0);
    in.s_addr = htonl(INADDR_LOOPBACK);
    h = gethostbyaddr(&in, 4, AF_INET);
    printf(" by address %s numeric %s\n", h ? h->h_name : "null", (h = gethostbyname("10.0.0.7")) ? inet_ntoa(*(struct in_addr *)h->h_addr) : "null");

    int server = socket(AF_INET, SOCK_STREAM, 0), one = 1, value = 0;
    socklen_t len = sizeof value;
    struct sockaddr_in at = {.sin_len = sizeof at, .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}, peer;
    printf("setsockopt %d", setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one));
    printf(" getsockopt %d", getsockopt(server, SOL_SOCKET, SO_REUSEADDR, &value, &len));
    printf(" on %d len %d type %d", value != 0, len, (getsockopt(server, SOL_SOCKET, SO_TYPE, &value, &len), value));
    printf(" bind %d listen %d", bind(server, (void *)&at, sizeof at), listen(server, 5));
    len = sizeof at;
    getsockname(server, (void *)&at, &len);
    printf(" name %d len %d port %d family %d\n", at.sin_addr.s_addr == htonl(INADDR_LOOPBACK), len, at.sin_port != 0, at.sin_family);
    int client = socket(AF_INET, SOCK_STREAM, 0);
    printf("connect %d", connect(client, (void *)&at, sizeof at));
    len = sizeof peer;
    int conn = accept(server, (void *)&peer, &len);
    printf(" accept %d len %d family %d", conn > 2, len, peer.sin_family);
    len = sizeof peer;
    printf(" peername %d same port %d", getpeername(client, (void *)&peer, &len), peer.sin_port == at.sin_port);
    printf(" send %d recv %d", (int)send(client, "ping", 4, 0), (int)recv(conn, b, sizeof b, 0));
    struct pollfd p = {client, POLLIN | POLLOUT, 0};
    printf(" poll %d %x", poll(&p, 1, 0), p.revents);
    fcntl(client, F_SETFL, O_NONBLOCK);
    printf(" nonblock recv %d errno %d", E(recv(client, b, 1, 0)));
    printf(" shutdown %d eof %d", shutdown(client, SHUT_WR), (int)recv(conn, b, 1, 0));
    close(conn), close(client), close(server);
    client = socket(AF_INET, SOCK_STREAM, 0);
    printf(" refused %d errno %d\n", E(connect(client, (void *)&at, sizeof at)));
    close(client);
    int a = socket(AF_INET, SOCK_DGRAM, 0), c = socket(AF_INET, SOCK_DGRAM, 0);
    at.sin_port = 0;
    bind(a, (void *)&at, sizeof at);
    len = sizeof at;
    getsockname(a, (void *)&at, &len);
    printf("sendto %d", (int)sendto(c, "udp!", 4, 0, (void *)&at, sizeof at));
    len = sizeof peer;
    printf(" recvfrom %d", (int)recvfrom(a, b, sizeof b, 0, (void *)&peer, &len));
    printf(" '%.4s' len %d from loopback %d\n", b, len, peer.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
    close(a), close(c);

    struct utsname u;
    uname(&u);
    printf("uname %s\n", u.sysname);
    printf("hostname %d", gethostname(b, sizeof b));
    printf(" same %d pid %d ppid %d pgrp %d sid %d\n", !strcmp(b, u.nodename), getpid() > 1, getppid() > 0, getpgrp() == getpgid(0), getsid(0) > 0);
    struct passwd *pw = getpwuid(getuid());
    printf("getpwuid %d same %d dir %d shell %d", pw != NULL, pw && pw->pw_uid == getuid(), pw && pw->pw_dir[0] == '/', pw && pw->pw_shell[0] == '/');
    pw = getpwnam("root");
    printf(" root %d %d %s missing %d\n", pw ? (int)pw->pw_uid : -1, pw ? (int)pw->pw_gid : -1, pw ? pw->pw_dir : "", getpwnam("no such user") == NULL);
    struct group *g = getgrgid(0);
    printf("getgrgid %s ids %d %d setuid self %d setuid root %d errno %d setgid %d seteuid %d\n", g ? g->gr_name : "null", geteuid() == getuid(), getegid() == getgid(), setuid(getuid()), E(setuid(0)), setgid(getgid()), seteuid(getuid()));
    struct rlimit rl;
    struct rusage ru;
    printf("getrlimit %d nofile %d", getrlimit(RLIMIT_NOFILE, &rl), rl.rlim_cur >= 256);
    rl.rlim_cur = 512;
    printf(" set %d dtable %d stack %d", setrlimit(RLIMIT_NOFILE, &rl), getdtablesize(), (getrlimit(RLIMIT_STACK, &rl), (int)(rl.rlim_cur >> 20)));
    printf(" rusage %d", getrusage(RUSAGE_SELF, &ru));
    int start = getpriority(PRIO_PROCESS, 0);
    printf(" %d priority %d set %d now %d\n", ru.ru_utime.tv_sec < 60 && ru.ru_maxrss > 0, start - start, setpriority(PRIO_PROCESS, 0, start + 3), getpriority(PRIO_PROCESS, 0) - start);
    double load[3];
    printf("loadavg %d\n", getloadavg(load, 3));

    int shm = shmget(IPC_PRIVATE, 4096, IPC_CREAT | 0600);
    char *mem = shmat(shm, NULL, 0);
    struct shmid_ds ds;
    strcpy(mem, "shared");
    char *again = shmat(shm, NULL, 0);
    printf("shm %d %s stat %d", shm >= 0, again, shmctl(shm, IPC_STAT, &ds));
    printf(" size %d attached %d", (int)ds.shm_segsz, (int)ds.shm_nattch);
    printf(" detach %d", shmdt(mem));
    printf(" %d", shmdt(again));
    printf(" remove %d", shmctl(shm, IPC_RMID, NULL));
    printf(" bad %d errno %d\n", E(shmat(shm, NULL, 0) == (void *)-1));

    void *self = dlopen(NULL, RTLD_LAZY), *lib = dlopen("/usr/lib/libz.dylib", RTLD_NOW);
    printf("dlopen self %d lib %d dlsym %d missing %d", self != NULL, lib != NULL, dlsym(lib, "zlibVersion") != NULL, dlsym(lib, "nope") == NULL);
    const char *error = dlerror();
    printf(" dlerror %d then %d", error && strstr(error, "nope") != NULL, dlerror() != NULL);
    Dl_info info;
    printf(" dladdr %d", dladdr((void *)main, &info));
    printf(" %d base %d dlclose %d dlopen missing %d\n", strstr(info.dli_fname, "libc_system") != NULL, info.dli_fbase == (void *)_dyld_get_image_header(0), dlclose(lib), dlopen("/no/such.dylib", 1) == NULL);
    printf("images %d first %d slide %ld header %x name null %d", _dyld_image_count() > 1, strstr(_dyld_get_image_name(0), "libc_system") != NULL, (long)_dyld_get_image_vmaddr_slide(0), _dyld_get_image_header(0)->magic, _dyld_get_image_name(100000) == NULL);
    _dyld_register_func_for_add_image(count);
    printf(" add callback %d\n", images == (int)_dyld_image_count());
    uint32_t size = sizeof b;
    int r = _NSGetExecutablePath(b, &size);
    size = 3;
    printf("executable %d %d", r, strstr(b, "libc_system") != NULL);
    printf(" small %d %d argc %d argv %d environ %d\n", _NSGetExecutablePath(b, &size), size > 3, *_NSGetArgc() == argc, *_NSGetArgv() == argv, *_NSGetEnviron() != NULL);
    unsigned long bytes = 0;
    printf("getsectdata %d %d\n", getsectdata("__TEXT", "__cstring", &bytes) != NULL, bytes > 0);

    vm_size_t page = 0;
    printf("host_page_size %d %lu vm_page_size %lu", host_page_size(mach_host_self(), &page), (unsigned long)page, (unsigned long)vm_page_size);
    struct task_basic_info tb;
    mach_msg_type_number_t n = TASK_BASIC_INFO_COUNT;
    printf(" task_info %d", task_info(mach_task_self(), TASK_BASIC_INFO, (task_info_t)&tb, &n));
    printf(" %d %d suspend %d", n, tb.resident_size > 0 && tb.virtual_size > tb.resident_size, tb.suspend_count);
    struct thread_basic_info th;
    n = THREAD_BASIC_INFO_COUNT;
    printf(" thread_info %d", thread_info(mach_thread_self(), THREAD_BASIC_INFO, (thread_info_t)&th, &n));
    printf(" %d state %d\n", n, th.run_state);
    vm_statistics_data_t vs;
    n = HOST_VM_INFO_COUNT;
    printf("host_statistics %d", host_statistics(mach_host_self(), HOST_VM_INFO, (host_info_t)&vs, &n));
    printf(" %d %d", n, vs.active_count > 0);
    struct thread_precedence_policy pol = {5};
    printf(" policy %d", thread_policy_set(mach_thread_self(), THREAD_PRECEDENCE_POLICY, (thread_policy_t)&pol, THREAD_PRECEDENCE_POLICY_COUNT));
    mach_port_t port;
    mach_port_type_t type = 0;
    printf(" allocate %d type %d", mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port), mach_port_type(mach_task_self(), port, &type));
    printf(" %x refs %d dealloc %d\n", type, mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_RECEIVE, -1), mach_port_deallocate(mach_task_self(), port));
    mach_timebase_info_data_t tbi;
    mach_timebase_info(&tbi);
    printf("timebase %u/%u\n", tbi.numer, tbi.denom);

    void *v = valloc(100), *q = NULL;
    printf("valloc aligned %d size %lu good %lu", ((unsigned)v & 4095) == 0, (unsigned long)malloc_size(v), (unsigned long)malloc_good_size(100));
    printf(" memalign %d %d bad %d", posix_memalign(&q, 64, 10), ((unsigned)q & 63) == 0, posix_memalign(&q, 3, 10));
    struct mstats ms = mstats();
    printf(" mstats %d madvise %d posix %d\n", ms.bytes_used > 0, madvise(v, 4096, MADV_WILLNEED), posix_madvise(v, 4096, POSIX_MADV_NORMAL));
    void *big = malloc(1 << 20);
    printf("sizes %lu %lu %lu %lu realloc keeps %d calloc zero %d malloc0 %d", (unsigned long)malloc_size(malloc(1)), (unsigned long)malloc_size(malloc(17)), (unsigned long)malloc_size(malloc(600)), (unsigned long)malloc_size(big), !strcmp(realloc(strdup("keep"), 5000), "keep"), *(int *)calloc(3, 4) == 0, malloc(0) != NULL);
    printf(" aligned %d huge %d errno %d\n", ((unsigned)malloc(24) & 15) == 0, E((void *volatile){malloc(0xfffffff0u)} != NULL));

    uuid_t id, parsed;
    uuid_string_t text;
    uuid_generate(id);
    uuid_unparse(id, text);
    printf("uuid %d parse %d same %d version %c null %d\n", (int)strlen(text), uuid_parse(text, parsed), uuid_compare(id, parsed) == 0, text[14], uuid_is_null(id));

    int status;
    pid_t child = fork();
    if (!child)
        _exit(5);
    printf("waitpid %d", waitpid(child, &status, 0) == child);
    printf(" exited %d status %d again %d errno %d\n", WIFEXITED(status), WEXITSTATUS(status), E(waitpid(child, &status, 0)));
    child = fork();
    if (!child) {
        signal(SIGABRT, SIG_DFL);
        raise(SIGABRT);
    }
    waitpid(child, &status, 0);
    printf("abort signalled %d %d system %x none %d\n", WIFSIGNALED(status), WTERMSIG(status), system("exit 7"), system(NULL) != 0);
    char *args[] = {"/bin/echo", "spawned", NULL};
    fflush(stdout);
    r = posix_spawn(&child, "/bin/echo", NULL, NULL, args, *_NSGetEnviron());
    waitpid(child, &status, 0);
    printf("posix_spawn %d status %x", r, status);
    printf(" missing %d\n", posix_spawn(&child, "/no/such", NULL, NULL, args, *_NSGetEnviron()));
    child = fork();
    if (!child) {
        execle("/bin/sh", "sh", "-c", "exit $CODE", NULL, (char *[]){"CODE=9", NULL});
        _exit(1);
    }
    waitpid(child, &status, 0);
    printf("execle %d missing %d errno %d\n", WEXITSTATUS(status), E(execl("/no/such", "x", NULL)));
    printf("arc4random %d random seeded %d\n", arc4random() != arc4random(), (srandomdev(), random() >= 0));
    return 0;
}
