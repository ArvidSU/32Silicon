// sdk: 10.6
#include <aio.h>
#include <dispatch/dispatch.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <fts.h>
#include <glob.h>
#include <i386/user_ldt.h>
#include <mach/mach.h>
#include <notify.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vproc.h>

int fdatasync(int);
int fileport_makeport(int, mach_port_t *);
int fileport_makefd(mach_port_t);
void *standby_begin(void *) __asm__("_vproc_standby_begin");
void standby_end(void *, void *) __asm__("_vproc_standby_end");

static volatile int signals;
static char folder[1024];
static int token;
static void signalled(int sig) { ++signals; }

static int refused(const char *path, int error)
{
    printf("  cannot read %s %d\n", path + strlen(folder), error);
    return 0;
}

int main(void)
{
    snprintf(folder, sizeof(folder), "%s/s32-calls-XXXXXX", getenv("TMPDIR"));
    if (!mkdtemp(folder)) return 1;
    chdir(folder);
    mkdir("b", 0755), mkdir("a", 0755), mkdir("closed", 0);
    close(open("a/one", O_CREAT | O_RDWR, 0644));
    close(open("a/two", O_CREAT | O_RDWR, 0644));
    close(open("b/three", O_CREAT | O_RDWR, 0644));

    int fd = open("a/data", O_CREAT | O_RDWR, 0644);
    char texts[3][8] = {"first..", "second.", "third.."}, back[3][8];
    struct aiocb blocks[4], *list[4];
    memset(blocks, 0, sizeof(blocks));
    memset(back, 0, sizeof(back));
    for (int k = 0; k < 3; ++k) {
        blocks[k].aio_fildes = fd;
        blocks[k].aio_offset = 8 * k;
        blocks[k].aio_buf = texts[k];
        blocks[k].aio_nbytes = 8;
        blocks[k].aio_lio_opcode = LIO_WRITE;
        list[k] = &blocks[k];
    }
    blocks[3].aio_lio_opcode = LIO_NOP;
    list[3] = &blocks[3];
    int r = lio_listio(LIO_WAIT, list, 4, 0);
    printf("list write %d", r);
    for (int k = 0; k < 3; ++k) printf(" %d %d", aio_error(&blocks[k]), (int)aio_return(&blocks[k]));
    printf("\n");
    for (int k = 0; k < 3; ++k) blocks[k].aio_buf = back[k], blocks[k].aio_lio_opcode = LIO_READ;
    signal(SIGUSR1, signalled);
    struct sigevent event;
    memset(&event, 0, sizeof(event));
    event.sigev_notify = SIGEV_SIGNAL;
    event.sigev_signo = SIGUSR1;
    r = lio_listio(LIO_WAIT, list, 1, 0);
    printf("list read %d %d", r, (int)aio_return(&blocks[0]));
    memset(back[0], 0, 8);
    r = lio_listio(LIO_WAIT, list + 3, 1, 0);
    printf(" nothing to do %d", r);
    list[1] = 0;
    errno = 0;
    r = lio_listio(LIO_WAIT, list, 3, 0);
    printf(" with a gap %d %d %d %d\n", r, errno, (int)aio_return(&blocks[0]), (int)aio_return(&blocks[2]));
    memset(back[0], 0, 8);
    errno = 0;
    r = lio_listio(LIO_NOWAIT, list, 3, &event);
    printf("no waiting %d\n", r);
    for (int k = 0; k < 200 && (aio_error(&blocks[0]) == EINPROGRESS || aio_error(&blocks[2]) == EINPROGRESS); ++k) usleep(5000);
    printf("list read %d %d", (int)aio_return(&blocks[0]), (int)aio_return(&blocks[2]));
    for (int k = 0; k < 40 && !signals; ++k) usleep(5000);
    printf(" signals %d", signals);
    printf(" %s [%s] %s\n", back[0], back[1], back[2]);
    r = lio_listio(77, list, 1, 0);
    printf("wrong mode %d %d\n", r, errno == EINVAL);
    signals = 0;
    blocks[0].aio_sigevent = event;
    r = aio_read(&blocks[0]);
    for (int k = 0; k < 200 && !signals; ++k) usleep(5000);
    printf("signalled %d %d %d\n", r, signals, (int)aio_return(&blocks[0]));
    blocks[0].aio_sigevent.sigev_notify = SIGEV_NONE;
    r = aio_fsync(O_SYNC, &blocks[0]);
    for (int k = 0; k < 200 && aio_error(&blocks[0]) == EINPROGRESS; ++k) usleep(5000);
    printf("sync %d %d %d\n", r, aio_error(&blocks[0]), (int)aio_return(&blocks[0]));
    errno = 0;
    r = aio_fsync(12345, &blocks[0]);
    printf("wrong sync %d %d\n", r, errno);
    printf("data sync %d", fdatasync(fd));
    r = fdatasync(-1);
    printf(" %d %d\n", r, errno == EBADF);

    mach_port_t port = 0;
    r = fileport_makeport(fd, &port);
    int copy = fileport_makefd(port);
    char start[8] = "";
    pread(copy, start, 5, 0);
    printf("file port %d %d other number %d reads %s\n", r, port != 0, copy > 2 && copy != fd, start);
    mach_port_deallocate(mach_task_self(), port);
    r = fileport_makefd(MACH_PORT_NULL);
    printf("no port %d\n", r);

    char *roots[] = {folder, 0};
    FTS *tree = fts_open_b(roots, FTS_PHYSICAL | FTS_NOCHDIR, ^int(const FTSENT **x, const FTSENT **y) { return strcmp((*y)->fts_name, (*x)->fts_name); });
    printf("backwards:");
    for (FTSENT *e; (e = fts_read(tree)); )
        if (e->fts_level > 0 && e->fts_info != FTS_DP) printf(" %s%s", e->fts_name, e->fts_info == FTS_DNR ? "(closed)" : "");
    printf("\n");
    fts_close(tree);

    glob_t found;
    __block int complaints = 0;
    char pattern[1100];
    snprintf(pattern, sizeof(pattern), "%s/*/t*", folder);
    memset(&found, 0, sizeof(found));
    r = glob_b(pattern, 0, ^int(const char *path, int error) {
        ++complaints;
        return refused(path, error);
    }, &found);
    printf("glob %d found %d complaints %d\n", r, (int)found.gl_pathc, complaints);
    for (int k = 0; k < (int)found.gl_pathc; ++k) printf("  %s\n", found.gl_pathv[k] + strlen(folder));
    globfree(&found);
    memset(&found, 0, sizeof(found));
    r = glob_b(pattern, 0, ^int(const char *path, int error) { return 1; }, &found);
    printf("glob stopped %d\n", r);
    globfree(&found);
    r = glob(pattern, GLOB_ERR, 0, &found);
    printf("glob error %d\n", r);
    globfree(&found);
    r = glob(pattern, 0, refused, &found);
    printf("glob function %d found %d\n", r, (int)found.gl_pathc);

    __block int heard = 0;
    dispatch_semaphore_t ring = dispatch_semaphore_create(0);
    char name[64];
    snprintf(name, sizeof(name), "com.example.s32.%d", getpid());
    uint32_t status = notify_register_dispatch(name, &token, dispatch_get_global_queue(0, 0), ^(int t) {
        heard = t == token;
        dispatch_semaphore_signal(ring);
    });
    printf("notify %d", (int)status);
    status = notify_post(name);
    long late = dispatch_semaphore_wait(ring, dispatch_time(DISPATCH_TIME_NOW, 3000000000ll));
    printf(" post %d late %d heard %d", (int)status, (int)late, heard);
    printf(" cancel %d\n", (int)notify_cancel(token));

    vproc_transaction_t busy = vproc_transaction_begin(0);
    vproc_transaction_end(0, busy);
    void *idle = standby_begin(0);
    standby_end(0, idle);
    printf("transactions done\n");

    static int cell[4] = {0x1234, 0x5678, 0, 0};
    uint32_t base = (uint32_t)(uintptr_t)cell, entry[2], read[2] = {0, 0};
    entry[0] = (base & 0xffff) << 16 | 15;
    entry[1] = (base & 0xff000000) | 0x0040f200 | (base >> 16 & 0xff);
    int slot = i386_set_ldt(LDT_AUTO_ALLOC, (const union ldt_entry *)entry, 1);
    printf("segment %d\n", slot);
    if (slot > 0) {
        r = i386_get_ldt(slot, (union ldt_entry *)read, 1);
        printf("read back %d %d\n", r, read[0] == entry[0] && (read[1] | 0x100) == (entry[1] | 0x100));
        int value;
        __asm__ volatile("movw %%fs, %%dx\n movw %1, %%fs\n movl %%fs:4, %0\n movw %%dx, %%fs" : "=r"(value) : "r"((uint16_t)(slot << 3 | 7)) : "edx");
        printf("through the segment %x\n", value);
        printf("free %d\n", i386_set_ldt(slot, 0, 1));
    }

    r = i386_get_ldt(8000, (union ldt_entry *)read, 1);
    printf("far %d", r);
    r = i386_get_ldt(9000, (union ldt_entry *)read, 1);
    printf(" %d %d", r, errno);
    entry[1] = 0x00009a00;
    r = i386_set_ldt(LDT_AUTO_ALLOC, (const union ldt_entry *)entry, 1);
    printf(" system segment %d %d\n", r, errno);

    chmod("closed", 0755);
    err_set_exit_b(^(int code) { printf("leaving with %d\n", code); });
    fflush(stdout);
    errno = ENOENT;
    err(0, "%s", "the end");
}
