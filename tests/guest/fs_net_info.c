// sdk: 10.6
// The pre-10.6 statfs family (the 32-bit struct statfs, without $INODE64), statvfs,
// copyfile, getifaddrs, times, sandbox_init (which succeeds; the runtime does not apply the
// profile) and kevent's error events. Expected output is the same program run natively
// (clang -arch arm64) without _DARWIN_NO_64_BIT_INODE, which arm64 does not allow, except
// that an error event's flags are exactly EV_ERROR, as Mac OS X 10.6 returned them and old
// libevent checks; current macOS keeps EV_ADD set as well.
#define _DARWIN_NO_64_BIT_INODE 1
#include <copyfile.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/event.h>
#include <sys/statvfs.h>
#include <sys/times.h>
#include <unistd.h>

int sandbox_init(const char *profile, uint64_t flags, char **errorbuf);
void sandbox_free_error(char *errorbuf);

int main(void)
{
    struct statfs fs;
    memset(&fs, 0, sizeof(fs));
    int r = statfs("/", &fs);
    printf("statfs %d bsize %d blocks %d type %d on %s\n", r, fs.f_bsize > 0, fs.f_blocks > 0, fs.f_fstypename[0] != 0,
           fs.f_mntonname);
    int fd = open("/", O_RDONLY);
    struct statfs fs2;
    memset(&fs2, 0, sizeof(fs2));
    r = fstatfs(fd, &fs2);
    printf("fstatfs %d same %d\n", r, fs2.f_bsize == fs.f_bsize && !strcmp(fs2.f_mntonname, fs.f_mntonname));
    close(fd);
    errno = 0;
    r = statfs("/no/such/path", &fs2);
    printf("statfs missing %d errno %d\n", r, errno == ENOENT);
    int mounts = getfsstat(NULL, 0, MNT_NOWAIT);
    struct statfs *list = calloc((size_t)mounts + 4, sizeof(*list));
    int got = getfsstat(list, (int)(((size_t)mounts + 4) * sizeof(*list)), MNT_NOWAIT);
    int root = 0;
    for (int k = 0; k < got; ++k) root |= !strcmp(list[k].f_mntonname, "/");
    printf("getfsstat %d root %d\n", got > 0 && got <= mounts + 4, root);
    free(list);

    struct statvfs v;
    r = statvfs("/", &v);
    printf("statvfs %d frsize %d blocks %d namemax %lu\n", r, v.f_frsize > 0, v.f_blocks > 0, (unsigned long)v.f_namemax);

    const char *tmp = getenv("TMPDIR");
    char from[1024], to[1024];
    snprintf(from, sizeof(from), "%s/fs_net_info.from", tmp ? tmp : "/tmp");
    snprintf(to, sizeof(to), "%s/fs_net_info.to", tmp ? tmp : "/tmp");
    FILE *f = fopen(from, "w");
    fputs("copied text\n", f);
    fclose(f);
    unlink(to);
    r = copyfile(from, to, NULL, COPYFILE_DATA);
    char line[64] = "";
    f = fopen(to, "r");
    if (f) {
        fgets(line, sizeof(line), f);
        fclose(f);
    }
    printf("copyfile %d %s", r, line);
    unlink(from);
    unlink(to);

    struct ifaddrs *addresses = NULL;
    r = getifaddrs(&addresses);
    int loopback = 0, link = 0;
    for (struct ifaddrs *i = addresses; i; i = i->ifa_next) {
        if (!i->ifa_addr || strcmp(i->ifa_name, "lo0")) continue;
        if (i->ifa_addr->sa_family == AF_INET) {
            const struct sockaddr_in *in = (const struct sockaddr_in *)i->ifa_addr;
            loopback |= ntohl(in->sin_addr.s_addr) == INADDR_LOOPBACK && (i->ifa_flags & IFF_LOOPBACK);
        }
        if (i->ifa_addr->sa_family == AF_LINK) link |= i->ifa_data != NULL;
    }
    printf("getifaddrs %d lo0 inet %d link data %d\n", r, loopback, link);
    freeifaddrs(addresses);

    struct tms t;
    clock_t now = times(&t);
    printf("times %d\n", now != (clock_t)-1);

    int kq = kqueue();
    struct kevent change, events[2];
    memset(&change, 0, sizeof(change));
    memset(events, 0, sizeof(events));
    change.ident = (uintptr_t)-1;
    change.filter = EVFILT_READ;
    change.flags = EV_ADD;
    r = kevent(kq, &change, 1, events, 2, NULL);
    printf("kevent error %d ident %d flags 0x%x data %d\n", r, (int)events[0].ident, events[0].flags,
           (int)events[0].data);
    close(kq);

    char *error = (char *)1;
    r = sandbox_init("(version 1)(allow default)", 0, &error);
    printf("sandbox_init %d error %d\n", r, error == NULL);
    if (error) sandbox_free_error(error);
    return 0;
}
