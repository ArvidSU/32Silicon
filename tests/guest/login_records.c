// sdk: 10.6
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <ttyent.h>
#include <unistd.h>
#include <util.h>
#include <utmp.h>
#include <utmpx.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

void *getdiskbyname(const char *);

static void show(const char *what, const struct utmpx *u)
{
    if (!u) {
        printf("%s none\n", what);
        return;
    }
    if (u->ut_type != USER_PROCESS) {
        printf("%s type %d pid %d time %d\n", what, u->ut_type, (int)u->ut_pid, (int)u->ut_tv.tv_sec);
        return;
    }
    printf("%s user %s id %.4s line %s pid %d type %d time %d.%d host %s\n", what, u->ut_user, u->ut_id, u->ut_line, (int)u->ut_pid, u->ut_type,
           (int)u->ut_tv.tv_sec, (int)u->ut_tv.tv_usec, u->ut_host);
}

static struct utmpx entry(const char *user, const char *id, const char *line, int pid, int type, int when)
{
    struct utmpx u;
    memset(&u, 0, sizeof(u));
    strncpy(u.ut_user, user, sizeof(u.ut_user) - 1);
    memcpy(u.ut_id, id, 4);
    strncpy(u.ut_line, line, sizeof(u.ut_line) - 1);
    strncpy(u.ut_host, "far.example.com", sizeof(u.ut_host) - 1);
    u.ut_pid = pid;
    u.ut_type = (short)type;
    u.ut_tv.tv_sec = when;
    u.ut_tv.tv_usec = 250000;
    return u;
}

int main(void)
{
    char folder[1024], path[1100], history[1100];
    snprintf(folder, sizeof(folder), "%s/s32-login-XXXXXX", getenv("TMPDIR"));
    if (!mkdtemp(folder)) return 1;
    snprintf(path, sizeof(path), "%s/utmpx", folder);
    snprintf(history, sizeof(history), "%s/wtmpx", folder);
    close(open(path, O_CREAT | O_RDWR, 0644));
    int r = utmpxname("/tmp/nothing");
    printf("name %d", r);
    r = wtmpxname("/tmp/nothing");
    printf(" %d", r);
    r = utmpxname(path);
    printf(" %d", r);
    r = wtmpxname(history);
    printf(" history %d size %d\n", r, (int)sizeof(struct utmpx));

    struct utmpx u = entry("alice", "s001", "ttys001", 4711, USER_PROCESS, 1200000000);
    setutxent();
    errno = 0;
    struct utmpx *got = pututxline(&u);
    show("put", got);
    u = entry("bob", "s002", "ttys002", 4712, USER_PROCESS, 1200000100);
    pututxline(&u);
    u = entry("", "~~~~", "~", 0, BOOT_TIME, 1100000000);
    pututxline(&u);
    struct stat st;
    stat(path, &st);
    printf("file %d\n", (int)st.st_size);
    setutxent();
    for (int k = 0; (got = getutxent()) && k < 10; ++k) show("entry", got);
    setutxent();
    u = entry("", "s002", "", 0, USER_PROCESS, 0);
    got = getutxid(&u);
    show("by id", got);
    setutxent();
    u = entry("", "none", "ttys001", 0, USER_PROCESS, 0);
    got = getutxline(&u);
    show("by line", got);
    got = getutxline(&u);
    show("by line again", got);
    setutxent();
    u = entry("alice", "s001", "ttys001", 4711, DEAD_PROCESS, 1200000200);
    got = pututxline(&u);
    show("dead", got);
    u = entry("carol", "s009", "ttys009", 4719, DEAD_PROCESS, 1);
    errno = 0;
    got = pututxline(&u);
    printf("dead at once %d %d\n", got != 0, errno);
    setutxent();
    for (int k = 0; (got = getutxent()) && k < 10; ++k) show("entry", got);

    struct utmp old;
    memset(&old, 0, sizeof(old));
    u = entry("somebody-with-a-long-name", "s003", "ttys0034567", 1, USER_PROCESS, 1200000300);
    getutmp(&u, &old);
    printf("old size %d user %.16s line %.8s host %.16s time %d\n", (int)sizeof(old), old.ut_name, old.ut_line, old.ut_host, (int)old.ut_time);
    memset(&u, 0xff, sizeof(u));
    getutmpx(&old, &u);
    printf("back user %s line %s host %s time %d.%d type %d own pid %d id %.4s\n", u.ut_user, u.ut_line, u.ut_host, (int)u.ut_tv.tv_sec,
           (int)u.ut_tv.tv_usec, u.ut_type, u.ut_pid == getpid(), u.ut_id);

    memset(&old, 0, sizeof(old));
    strcpy(old.ut_name, "dave"), strcpy(old.ut_line, "ttys044"), old.ut_time = 1200000400;
    login(&old);
    setutxent();
    int found = 0;
    while ((got = getutxent())) found += !strcmp(got->ut_user, "dave") && got->ut_type == USER_PROCESS;
    printf("login %d", found);
    r = logout("ttys044");
    printf(" logout %d", r);
    r = logout("ttys099");
    printf(" %d", r);
    setutxent();
    found = 0;
    while ((got = getutxent())) found += !memcmp(got->ut_id, "s044", 4) && got->ut_type == DEAD_PROCESS;
    printf(" dead %d\n", found);
    endutxent();

    r = wtmpxname(path);
    printf("history name %d\n", r);
    setutxent_wtmp(0);
    int count = 0;
    while (count < 5 && (got = getutxent_wtmp())) {
        got->ut_tv.tv_sec = got->ut_tv.tv_sec > 1200000000;
        got->ut_tv.tv_usec = 0;
        got->ut_pid = got->ut_pid == getpid();
        show("history", got);
        ++count;
    }
    endutxent_wtmp();
    printf("history %d file %d\n", count, stat(history, &st));

    struct lastlogx last;
    printf("disk %d\n", getdiskbyname("floppy") != 0);
    printf("last %d %d\n", getlastlogx(987654, &last) != 0, getlastlogxbyname("nobody-of-that-name", &last) != 0);

    struct ttyent *t = getttynam("console");
    printf("console %d", t != 0);
    if (t) printf(" name %s type %s on %d secure %d window %d comment %d", t->ty_name, t->ty_type, (t->ty_status & TTY_ON) != 0, (t->ty_status & TTY_SECURE) != 0, t->ty_window != 0, t->ty_comment != 0);
    printf("\n");
    t = getttynam("ttyp3");
    if (t) printf("%s %s %s %d\n", t->ty_name, t->ty_getty, t->ty_type, t->ty_status);
    printf("no terminal %d\n", getttynam("nothing") != 0);
    r = setttyent();
    count = 0;
    while (count < 500 && (t = getttyent())) ++count;
    printf("terminals %d %d", r, count > 5);
    r = endttyent();
    printf(" %d\n", r);

    char *real = "unset";
    int fd = opendev("null", O_RDONLY, 0, &real);
    printf("open null %d %s\n", fd > 2, real);
    fd = opendev("null", O_RDONLY, OPENDEV_BLCK, &real);
    printf("open block null %d %s\n", fd > 2, real);
    fd = opendev("/dev/zero", O_RDONLY, 0, &real);
    printf("open path %d %s\n", fd > 2, real);
    errno = 0;
    fd = opendev("nothing-here", O_RDONLY, 0, &real);
    printf("open nothing %d %d %s\n", fd, errno, real);
    fd = opendev("nothing-here", O_RDONLY, OPENDEV_PART, 0);
    printf("open part %d %d\n", fd, errno);
    return 0;
}
