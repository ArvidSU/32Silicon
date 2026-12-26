// sdk: 10.6
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <wchar.h>

static char dir[PATH_MAX];

static const char *in(const char *name) {
    static char path[4][PATH_MAX];
    static int n;
    n = (n + 1) & 3;
    snprintf(path[n], sizeof path[n], "%s/%s", dir, name);
    return path[n];
}

#define E(x) (errno = 0, (int)(x)), errno

static int by_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

int main(void) {
    char b[256];
    snprintf(dir, sizeof dir, "%s/libc_files.%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", getpid());
    int r = mkdir(dir, 0755);
    printf("mkdir %d again %d errno %d\n", r, mkdir(dir, 0755), errno);

    FILE *f = fopen(in("a.txt"), "w+");
    printf("fprintf %d fputs %d putc %c", fprintf(f, "line %d\n", 1), fputs("second\n", f) >= 0, putc('t', f));
    printf(" fwrite %d ftell %ld ferror %d feof %d fileno %d\n", (int)fwrite("hird\nlast", 1, 9, f), ftell(f), ferror(f), feof(f), fileno(f) > 2);
    fpos_t mark;
    rewind(f);
    printf("fgets '%.6s'", fgets(b, sizeof b, f));
    fgetpos(f, &mark);
    printf(" getc %c ungetc %c getc %c", getc(f), ungetc('Q', f), getc(f));
    printf(" fgetc %c", fgetc(f));
    fsetpos(f, &mark);
    printf(" fgets '%.6s'", fgets(b, sizeof b, f));
    size_t n = 0;
    char *line = fgetln(f, &n);
    printf(" fgetln %d '%.*s'\n", (int)n, (int)n - 1, line);
    r = fseek(f, 0, SEEK_END);
    printf("fseek %d getc %d feof %d", r, getc(f), feof(f) != 0);
    clearerr(f);
    printf(" cleared %d ftello %lld fseeko %d fread %d\n", feof(f), ftello(f), fseeko(f, -4, SEEK_CUR), (int)fread(b, 1, 10, f));
    printf("read after short fread '%.4s' feof %d\n", b, feof(f) != 0);
    fclose(f);

    f = fopen(in("a.txt"), "r");
    int number = 0;
    char word[32];
    r = fscanf(f, "%31s %d", word, &number);
    printf("fscanf %d %s %d writing to a read stream %d ferror %d\n", r, word, number, fputc('x', f), ferror(f) != 0);
    f = freopen(in("b.txt"), "w", f);
    printf("freopen %d", f != NULL);
    fputws(L"wide\n", f);
    fclose(f);
    printf(" access %d %d errno %d\n", access(in("b.txt"), R_OK), E(access(in("none"), F_OK)));
    printf("fopen missing %d errno %d bad mode %d errno %d\n", E(fopen(in("none"), "r") != NULL), E(fopen(in("a.txt"), "z") != NULL));
    f = fopen(in("a.txt"), "a+");
    fputs("+end", f);
    fflush(f);
    printf("append size %ld\n", ftell(f));
    fclose(f);
    int fd = open(in("a.txt"), O_RDWR);
    f = fdopen(fd, "r");
    printf("fdopen %d same fd %d\n", f != NULL, fileno(f) == fd);
    setvbuf(f, NULL, _IONBF, 0);
    printf("first %c lseek %d\n", getc(f), (int)lseek(fd, 0, SEEK_CUR));
    fclose(f);
    printf("closed fd: close %d errno %d read %d errno %d\n", E(close(fd)), E(read(fd, b, 1)));

    fd = open(in("c.bin"), O_CREAT | O_EXCL | O_RDWR, 0640);
    struct stat st;
    printf("open excl again %d errno %d\n", E(open(in("c.bin"), O_CREAT | O_EXCL | O_RDWR, 0640)));
    struct iovec v[2] = {{"abc", 3}, {"defgh", 5}};
    printf("writev %d pwrite %d lseek %d pread %d", (int)writev(fd, v, 2), (int)pwrite(fd, "XY", 2, 1), (int)lseek(fd, 0, SEEK_CUR), (int)pread(fd, b, 8, 0));
    printf(" '%.8s'\n", b);
    printf("lseek end %d past %d write %d", (int)lseek(fd, 0, SEEK_END), (int)lseek(fd, 100, SEEK_SET), (int)write(fd, "z", 1));
    fstat(fd, &st);
    printf(" size %lld mode %o nlink %d regular %d\n", st.st_size, st.st_mode, st.st_nlink, S_ISREG(st.st_mode));
    printf("ftruncate %d", ftruncate(fd, 4));
    fstat(fd, &st);
    printf(" size %lld fsync %d lseek negative %d errno %d\n", st.st_size, fsync(fd), E(lseek(fd, -1, SEEK_SET)));
    printf("fcntl getfl %d getfd %d setfd %d now %d", fcntl(fd, F_GETFL) & O_ACCMODE, fcntl(fd, F_GETFD), fcntl(fd, F_SETFD, FD_CLOEXEC), fcntl(fd, F_GETFD));
    char where[PATH_MAX] = "";
    r = fcntl(fd, F_GETPATH, where);
    printf(" getpath %d %s\n", r, strrchr(where, '/') ? strrchr(where, '/') : where);
    int copy = dup(fd), third = dup2(fd, fd + 20);
    printf("dup %d dup2 %d shares offset %d flock %d %d unlock %d\n", copy > fd, third == fd + 20, lseek(copy, 2, SEEK_SET) == 2 && lseek(third, 0, SEEK_CUR) == 2, flock(fd, LOCK_EX), flock(copy, LOCK_EX | LOCK_NB), flock(fd, LOCK_UN));
    close(copy);
    close(third);
    struct timeval times[2] = {{1000000000, 0}, {1000000001, 0}};
    printf("futimes %d", futimes(fd, times));
    fstat(fd, &st);
    printf(" atime %ld mtime %ld\n", st.st_atime, st.st_mtime);
    char *map = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    printf("mmap %d '%.4s' beyond %d", map != MAP_FAILED, map, map[100]);
    map[0] = 'M';
    printf(" msync %d munmap %d", msync(map, 4096, MS_SYNC), munmap(map, 4096));
    pread(fd, b, 4, 0);
    printf(" file '%.4s'\n", b);
    close(fd);

    struct stat64 s64;
    printf("chmod %d stat %d", chmod(in("c.bin"), 0400), stat64(in("c.bin"), &s64));
    printf(" size %lld mode %o write access %d errno %d\n", s64.st_size, s64.st_mode, E(open(in("c.bin"), O_WRONLY)));
    printf("link %d symlink %d", link(in("c.bin"), in("hard")), symlink("c.bin", in("soft")));
    memset(b, '?', 16);
    r = (int)readlink(in("soft"), b, sizeof b);
    printf(" readlink %d '%.6s' of a file %d errno %d\n", r, b, E(readlink(in("a.txt"), b, sizeof b)));
    stat(in("soft"), &st);
    printf("through link regular %d nlink %d", S_ISREG(st.st_mode), st.st_nlink);
    lstat(in("soft"), &st);
    printf(" lstat link %d size %lld\n", S_ISLNK(st.st_mode), st.st_size);
    printf("rename %d onto dir %d errno %d truncate %d\n", rename(in("hard"), in("moved")), E(rename(in("moved"), dir)), truncate(in("a.txt"), 5));
    printf("mkdir sub %d rmdir full %d errno %d\n", mkdir(in("sub"), 0700), E(rmdir(dir)));

    DIR *d = opendir(dir);
    char names[32][64];
    int types[32], count = 0;
    struct dirent *e;
    long start = telldir(d);
    while ((e = readdir(d)) && count < 32) {
        snprintf(names[count], 64, "%s type %d len %d", e->d_name, e->d_type, e->d_namlen);
        types[count++] = e->d_type;
    }
    qsort(names, count, 64, by_name);
    for (int i = 0; i < count; i++)
        printf("  %s\n", names[i]);
    seekdir(d, start);
    e = readdir(d);
    printf("seekdir %s dirfd %d closedir %d opendir missing %d errno %d\n", e ? e->d_name : "null", dirfd(d) > 2, closedir(d), E(opendir(in("none")) != NULL));

    printf("setxattr %d", setxattr(in("a.txt"), "test.key", "value", 5, 0, 0));
    r = (int)getxattr(in("a.txt"), "test.key", b, sizeof b, 0, 0);
    printf(" getxattr %d '%.5s' size %d", r, b, (int)getxattr(in("a.txt"), "test.key", NULL, 0, 0, 0));
    printf(" small %d errno %d create %d errno %d", E(getxattr(in("a.txt"), "test.key", b, 2, 0, 0)), E(setxattr(in("a.txt"), "test.key", "v", 1, 0, XATTR_CREATE)));
    r = (int)listxattr(in("a.txt"), b, sizeof b, 0);
    int seen = 0;
    for (char *p = b; r > 0 && p < b + r; p += strlen(p) + 1)
        seen |= !strcmp(p, "test.key");
    printf(" listed %d remove %d gone %d errno %d\n", seen, removexattr(in("a.txt"), "test.key", 0), E(getxattr(in("a.txt"), "test.key", b, 5, 0, 0)));

    printf("pathconf name %ld path %ld _PC_LINK_MAX %ld sysconf pagesize %ld open %d clk %ld\n", pathconf(dir, _PC_NAME_MAX), pathconf(dir, _PC_PATH_MAX), pathconf(dir, _PC_LINK_MAX), sysconf(_SC_PAGESIZE), sysconf(_SC_OPEN_MAX) >= 256, sysconf(_SC_CLK_TCK));
    struct statfs sf;
    struct statvfs sv;
    r = statfs(dir, &sf);
    printf("statfs %d bsize %d free %d", r, sf.f_bsize, sf.f_bavail <= sf.f_blocks && sf.f_blocks > 0);
    r = statvfs(dir, &sv);
    printf(" statvfs %d frsize %lu namemax %lu\n", r, sv.f_frsize, sv.f_namemax);
    int pipes[2];
    pipe(pipes);
    fd_set set;
    struct timeval none = {0, 10000};
    FD_ZERO(&set);
    FD_SET(pipes[0], &set);
    r = select(pipes[0] + 1, &set, NULL, NULL, &none);
    printf("select empty %d set %d", r, FD_ISSET(pipes[0], &set) != 0);
    write(pipes[1], "hello", 5);
    int waiting = 0;
    ioctl(pipes[0], FIONREAD, &waiting);
    FD_SET(pipes[0], &set);
    none.tv_sec = 1;
    r = select(pipes[0] + 1, &set, NULL, NULL, &none);
    printf(" ready %d set %d FIONREAD %d isatty %d errno %d\n", r, FD_ISSET(pipes[0], &set) != 0, waiting, E(isatty(pipes[0])));
    close(pipes[1]);
    printf("pipe read %d then %d\n", (int)read(pipes[0], b, 50), (int)read(pipes[0], b, 50));
    close(pipes[0]);

    char cwd[PATH_MAX], old[PATH_MAX], real[PATH_MAX];
    getcwd(old, sizeof old);
    printf("chdir %d", chdir(in("sub")));
    getcwd(cwd, sizeof cwd);
    printf(" getcwd %s getwd %d small %d errno %d", strrchr(cwd, '/'), strcmp(getwd(b), cwd), E(getcwd(b, 3) != NULL));
    printf(" realpath %s missing %d errno %d\n", realpath("../sub/./", real) ? strrchr(real, '/') : "null", E(realpath("nowhere", real) != NULL));
    chdir(old);
    char template[PATH_MAX];
    snprintf(template, sizeof template, "%s/tmp.XXXXXX", dir);
    fd = mkstemp(template);
    fstat(fd, &st);
    printf("mkstemp %d changed %d mode %o\n", fd > 2, strcmp(template + strlen(template) - 6, "XXXXXX") != 0, st.st_mode & 0777);
    close(fd);
    unlink(template);
    f = tmpfile();
    printf("tmpfile %d write %d\n", f != NULL, fputs("x", f) >= 0);
    fclose(f);
    f = popen("printf 'one\\ntwo\\n'; exit 3", "r");
    fgets(b, sizeof b, f);
    printf("popen %.3s", b);
    fgets(b, sizeof b, f);
    r = pclose(f);
    printf(" %.3s status %x\n", b, r);
    mode_t mask = umask(077);
    fd = open(in("masked"), O_CREAT | O_WRONLY, 0666);
    fstat(fd, &st);
    printf("umask %o then mode %o was %o\n", mask, st.st_mode & 0777, umask(mask));
    close(fd);
    fd = open(in("x"), O_CREAT | O_WRONLY | O_TRUNC, 0644);
    printf("unlink open file %d write %d stat %d errno %d\n", unlink(in("x")), (int)write(fd, "x", 1), E(stat(in("x"), &st)));
    close(fd);
    chmod(in("c.bin"), 0600);
    const char *all[] = {"a.txt", "b.txt", "c.bin", "moved", "soft", "masked"};
    for (int i = 0; i < 6; i++)
        printf("%d", unlink(in(all[i])));
    printf(" remove dir %d rmdir %d gone %d\n", remove(in("sub")), rmdir(dir), access(dir, F_OK));
    return 0;
}
