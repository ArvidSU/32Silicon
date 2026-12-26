// sdk: 10.6
#include <errno.h>
#include <fcntl.h>
#include <get_compat.h>
#include <libproc.h>
#include <mach/mach.h>
#include <membership.h>
#include <pwd.h>
#include <servers/netname.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ev.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

int csops(pid_t, unsigned int, void *, size_t);
mach_port_t host_self(void);
int mach_init(void);
int nfsclnt(int, void *);
int pid_resume(int);
int pid_suspend(int);
int setprivexec(int);
int vm_pressure_monitor(int, int, unsigned *);
int ATsocket(int);
int ATgetmsg(int, void *, void *, int *);
int ATputmsg(int, void *, void *, int);
int ATPsndreq(int, unsigned char *, int, int);
int ATPsndrsp(int, unsigned char *, int, int);
int ATPgetreq(int, unsigned char *, int);
int ATPgetrsp(int, unsigned char *);


int main(int argc, char **argv)
{
    int r = mach_init();
    printf("init %d", r);
    r = host_self() == mach_host_self();
    printf(" host %d\n", r);
    static const char *const modes[] = {"unix2003", "UNIX2003", "legacy", "Legacy", "other"};
    for (int k = 0; k < 5; ++k) printf("%s %d ", modes[k], compat_mode("open", modes[k]));
    setenv("COMMAND_MODE", "legacy", 1);
    for (int k = 0; k < 5; ++k) printf("%s %d ", modes[k], compat_mode("open", modes[k]));
    printf("\n");

    uuid_t a, b;
    uid_t uid = getuid();
    struct passwd *me = getpwuid(uid);
    int first = mbr_uid_to_uuid(uid, a);
    r = mbr_identifier_to_uuid(ID_TYPE_UID, &uid, sizeof(uid), b);
    printf("by uid %d %d same %d", first, r, !memcmp(a, b, 16));
    memset(b, 0, 16);
    r = mbr_identifier_to_uuid(ID_TYPE_USERNAME, me->pw_name, strlen(me->pw_name), b);
    printf(" by name %d same %d", r, !memcmp(a, b, 16));
    gid_t gid = 0;
    mbr_gid_to_uuid(gid, a);
    r = mbr_identifier_to_uuid(ID_TYPE_GROUPNAME, "wheel", 5, b);
    printf(" by group %d same %d", r, !memcmp(a, b, 16));
    r = mbr_identifier_to_uuid(ID_TYPE_USERNAME, "nobody like this", 16, b);
    printf(" unknown %d\n", r);

    int pids[4096];
    char path[] = "/private/tmp/s32pathXXXXXX";
    int fd = mkstemp(path);
    r = proc_listpidspath(PROC_ALL_PIDS, 0, path, 0, pids, sizeof(pids));
    printf("open in %d: %d", r, r > 0 && pids[0] == getpid());
    close(fd);
    r = proc_listpidspath(PROC_ALL_PIDS, 0, path, 0, pids, sizeof(pids));
    printf(" closed %d", r);
    unlink(path);
    errno = 0;
    r = proc_listpidspath(PROC_ALL_PIDS, 0, path, 0, pids, sizeof(pids));
    printf(" gone %d %d\n", r, errno);

    int one = 1;
    r = shmsys(3, IPC_PRIVATE, 4096, IPC_CREAT | 0600);
    char *shared = shmat(r, 0, 0);
    printf("shared %d %d", r >= 0, shared != (char *)-1);
    if (shared != (char *)-1) strcpy(shared, "yes"), one = !strcmp(shared, "yes");
    int gone = shmsys(2, shared), removed = shmsys(4, r, IPC_RMID, 0);
    printf(" %d %d %d\n", one, gone, removed);
    r = semsys(1, IPC_PRIVATE, 2, IPC_CREAT | 0600);
    struct sembuf up = {1, 5, 0};
    int done = semsys(2, r, &up, 1), value = semctl(r, 1, GETVAL), away = semsys(0, r, 0, IPC_RMID, 0);
    printf("semaphores %d %d %d %d\n", r >= 0, done, value, away);
    r = msgsys(1, IPC_PRIVATE, IPC_CREAT | 0600);
    struct { long type; char text[8]; } m = {7, "message"}, got = {0};
    int sent = msgsys(2, r, &m, 8, 0), back = msgsys(3, r, &got, 8, 0, 0), end = msgsys(0, r, IPC_RMID, 0);
    printf("messages %d %d %d %ld %s %d\n", r >= 0, sent, back, got.type, got.text, end);
    errno = 0;
    r = msgsys(9, 0, 0, 0);
    printf("wrong %d %d", r, errno);
    errno = 0;
    r = semsys(9, 0, 0, 0);
    printf(" %d %d", r, errno);
    errno = 0;
    r = shmsys(9, 0, 0, 0);
    printf(" %d %d\n", r, errno);

    unsigned flags = 0;
    r = csops(getpid(), 0, &flags, sizeof(flags));
    printf("signing %d %x\n", r, flags);
    errno = 0;
    r = csops(getpid(), 9999, &flags, sizeof(flags));
    printf("signing wrong %d %d\n", r, errno);
    errno = 0;
    r = nfsclnt(0, 0);
    printf("nfs %d %d\n", r, errno);
    r = setprivexec(1);
    printf("privexec %d", r);
    r = setprivexec(0);
    printf(" %d", r);
    r = setprivexec(0);
    printf(" %d\n", r);

    pid_t child = fork();
    if (!child) {
        for (;;) pause();
    }
    errno = 0;
    r = pid_suspend(child);
    printf("suspend %d %d", r, errno);
    errno = 0;
    r = pid_resume(child);
    printf(" resume %d %d", r, errno);
    errno = 0;
    r = pid_resume(child);
    printf(" again %d %d", r, errno);
    kill(child, SIGKILL);
    waitpid(child, 0, 0);
    errno = 0;
    r = pid_suspend(99999999);
    printf(" none %d %d\n", r, errno);

    unsigned reclaimed = 1234;
    r = vm_pressure_monitor(0, 0, &reclaimed);
    printf("pressure %d %d\n", r >= 0, reclaimed != 1234);

    mach_port_t port = 77;
    r = netname_look_up(MACH_PORT_NULL, "", "nothing", &port);
    printf("look up %x port %d", r, port);
    r = netname_check_in(MACH_PORT_NULL, "nothing", mach_task_self(), 0);
    printf(" in %x", r);
    r = netname_check_out(MACH_PORT_NULL, "nothing", mach_task_self());
    printf(" out %x", r);
    netname_name_t version;
    r = netname_version(MACH_PORT_NULL, version);
    printf(" version %x\n", r);
    return 0;
}
