// sdk: 10.6
// Legacy libSystem entry points. Expected results come from Apple's open-source
// releases and man pages: zopen (file_cmds compress/zopen.c and zopen(3): "r" or "w"
// only, bits 0 means 16, the header 1F 9D followed by 0x80 | maxbits, EINVAL otherwise),
// statx64_np and friends (Libc sys/statx_np.c: with a NULL filesec they are stat64,
// lstat64 and fstat64), getmntinfo64 (Libc gen/getmntinfo64-fbsd.c and getmntinfo(3):
// the getfsstat64 count in an internal buffer), profil and add_profil (xnu profil(2):
// "This function is now deprecated. It will always return EINVAL."), map_fd (xnu
// kern_mman.c for the Mac OS X 10.6 kernel: KERN_INVALID_ARGUMENT for an unaligned
// offset, the BSD errno for a bad descriptor, KERN_SUCCESS and nothing mapped for size
// 0), the lock set and ledger calls (obsolete in xnu: "OBSOLETE: lock set routines are
// obsolete" returning KERN_FAILURE; ledger.defs has no routines), acl_valid_link_np
// (Libc posix1e/acl.c: errno = ENOTSUP, return -1), longjmperror (Libc
// i386/gen/setjmperr.c: writes "longjmp botch" to standard error and returns),
// pfctlinput (a kernel routine; nothing for user space to do) and safe_gets (no
// documented user-space behaviour). Files are made only under $TMPDIR.
// See docs/specs/carbon-core.md, Phase 5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <sys/types.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/ledger.h>
#include <mach/lock_set.h>
#include <mach/mach.h>
#include <mach/mach_traps.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/acl.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    const char *tmp = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char path[1024], link_path[1024];
    snprintf(path, sizeof(path), "%s/cc-libsystem.Z", tmp);
    snprintf(link_path, sizeof(link_path), "%s/cc-libsystem.link", tmp);
    unlink(path);
    unlink(link_path);

    static const char message[] = "hello hello hello hello, compressed world";
    FILE *z = zopen(path, "w", 0);
    printf("zopen for writing %s\n", z ? "ok" : "NULL");
    if (z) {
        fwrite(message, 1, sizeof(message) - 1, z);
        printf("zclose %d\n", fclose(z));
    }
    unsigned char header[3] = {0, 0, 0};
    FILE *raw = fopen(path, "rb");
    if (raw) {
        fread(header, 1, 3, raw);
        fclose(raw);
    }
    printf("header %02x %02x %02x\n", header[0], header[1], header[2]);
    char back[128];
    memset(back, 0, sizeof(back));
    z = zopen(path, "r", 0);
    size_t got = z ? fread(back, 1, sizeof(back) - 1, z) : 0;
    if (z) fclose(z);
    printf("read back %d same %d\n", (int)got, got == sizeof(message) - 1 && !memcmp(back, message, got));
    errno = 0;
    FILE *bad = zopen(path, "a", 0);
    printf("mode a %s errno %d\n", bad ? "opened" : "NULL", errno);
    errno = 0;
    bad = zopen(path, "w", 17);
    printf("17 bits %s errno %d\n", bad ? "opened" : "NULL", errno);
    z = zopen(path, "w", 12);
    if (z) {
        fputs("twelve bits", z);
        fclose(z);
    }
    raw = fopen(path, "rb");
    if (raw) {
        fread(header, 1, 3, raw);
        fclose(raw);
    }
    printf("12-bit header byte %02x\n", header[2]);

    snprintf(path, sizeof(path), "%s/cc-libsystem.txt", tmp);
    FILE *plain = fopen(path, "wb");
    if (plain) {
        fputs("abcdef", plain);
        fclose(plain);
    }
    struct stat64 st64;
    struct stat st;
    memset(&st, 0, sizeof(st));
    stat(path, &st);
    memset(&st64, 0, sizeof(st64));
    int r = statx64_np(path, &st64, NULL);
    printf("statx64_np %d size %d\n", r, (int)st64.st_size);
    symlink(path, link_path);
    memset(&st64, 0, sizeof(st64));
    r = lstatx64_np(link_path, &st64, NULL);
    printf("lstatx64_np %d link %d\n", r, S_ISLNK(st64.st_mode));
    int fd = open(path, O_RDONLY);
    memset(&st64, 0, sizeof(st64));
    r = fstatx64_np(fd, &st64, NULL);
    printf("fstatx64_np %d same inode %d\n", r, st.st_ino != 0 && st64.st_ino == st.st_ino);
    close(fd);
    errno = 0;
    r = statx64_np("/no/such/file/s32", &st64, NULL);
    printf("statx64_np missing %d errno %d\n", r, errno);

    struct statfs64 *mounts = NULL;
    int count = getmntinfo64(&mounts, MNT_NOWAIT);
    int expected = getfsstat(NULL, 0, MNT_NOWAIT);
    int root = 0;
    for (int k = 0; mounts && k < count; ++k) root |= !strcmp(mounts[k].f_mntonname, "/");
    printf("getmntinfo64 count matches getfsstat %d, root listed %d\n", count > 0 && count == expected, root);
    struct statfs64 *again = NULL;
    getmntinfo64(&again, MNT_NOWAIT);
    printf("same buffer %d\n", again == mounts);

    char buffer[64];
    errno = 0;
    r = profil(buffer, sizeof(buffer), 0, 0x10000);
    printf("profil %d errno %d\n", r, errno);
    errno = 0;
    r = add_profil(buffer, sizeof(buffer), 0, 0x10000);
    printf("add_profil %d errno %d\n", r, errno);

    snprintf(path, sizeof(path), "%s/cc-libsystem.map", tmp);
    FILE *m = fopen(path, "wb");
    if (m) {
        fputs("mapped contents", m);
        fclose(m);
    }
    fd = open(path, O_RDONLY);
    vm_offset_t va = 0;
    kern_return_t kr = map_fd(fd, 0, &va, TRUE, 15);
    printf("map_fd %d mapped %d same %d\n", kr, va != 0, va && !memcmp((void *)va, "mapped contents", 15));
    va = 0;
    printf("map_fd unaligned offset %d\n", map_fd(fd, 3, &va, TRUE, 4));
    va = 0;
    kr = map_fd(fd, 0, &va, TRUE, 0);
    printf("map_fd size 0 %d mapped %d\n", kr, va != 0);
    close(fd);
    printf("map_fd bad descriptor %d\n", map_fd(9999, 0, &va, TRUE, 4));

    printf("lock sets %d %d %d %d %d %d\n", lock_acquire(MACH_PORT_NULL, 0), lock_release(MACH_PORT_NULL, 0),
           lock_try(MACH_PORT_NULL, 0), lock_make_stable(MACH_PORT_NULL, 0), lock_handoff(MACH_PORT_NULL, 0),
           lock_handoff_accept(MACH_PORT_NULL, 0));
    ledger_t made = 1;
    ledger_item_t balance = 7, limit = 7;
    kr = ledger_create(MACH_PORT_NULL, MACH_PORT_NULL, &made, 0);
    printf("ledgers %d %d %d %d, new ledger %d\n", kr, ledger_read(MACH_PORT_NULL, &balance, &limit),
           ledger_terminate(MACH_PORT_NULL), ledger_transfer(MACH_PORT_NULL, MACH_PORT_NULL, 0), (int)made);

    errno = 0;
    r = acl_valid_link_np(path, ACL_TYPE_EXTENDED, NULL);
    printf("acl_valid_link_np %d errno %d\n", r, errno);
    pfctlinput(0, NULL);
    printf("pfctlinput returns\n");
    char line[16] = "xx";
    safe_gets(line, "prompt", sizeof(line));
    printf("safe_gets leaves an empty string %d\n", line[0] == 0);
    longjmperror();
    printf("longjmperror returns\n");
    return 0;
}
