// sdk: 10.6
// C library calls that games import and no other test makes.
#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fstab.h>
#include <libproc.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static const int placed __attribute__((section("__DATA,__odd"), used)) = 77;

static int back = -1;

static void to_file(const char *path)
{
    fflush(stderr);
    back = dup(2);
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
    dup2(fd, 2);
    close(fd);
}

static void show(const char *label, const char *path)
{
    fflush(stderr);
    dup2(back, 2);
    close(back);
    char text[2048];
    int fd = open(path, O_RDONLY);
    ssize_t n = read(fd, text, sizeof(text) - 1);
    close(fd);
    text[n > 0 ? n : 0] = 0;
    char *out = text;
    for (char *in = text; *in;) {
        int skip = 0;
        sscanf(in, " %*[0-9a-fx] [%*[0-9a-fx]]%n", &skip);
        if (skip > 12 && in[1] == '0' && in[2] == 'x') in += skip;
        else *out++ = *in++;
    }
    *out = 0;
    printf("%s: %s", label, text);
}

static void locks(const char *path)
{
    int fd = open(path, O_RDWR | O_CREAT, 0644);
    write(fd, "0123456789", 10);
    lseek(fd, 2, SEEK_SET);
    printf("lockf %d", lockf(fd, F_TLOCK, 3));
    int pipes[2];
    pipe(pipes);
    pid_t child = fork();
    if (!child) {
        int r[4], e[4], other = open(path, O_RDWR);
        lseek(other, 0, SEEK_SET);
        errno = 0;
        r[0] = lockf(other, F_TEST, 2), e[0] = errno;
        errno = 0;
        r[1] = lockf(other, F_TEST, 4), e[1] = errno;
        errno = 0;
        r[2] = lockf(other, F_TLOCK, 0), e[2] = errno;
        errno = 0;
        r[3] = lockf(other, 9, 0), e[3] = errno;
        write(pipes[1], r, sizeof(r));
        write(pipes[1], e, sizeof(e));
        _exit(0);
    }
    int r[4] = {9, 9, 9, 9}, e[4] = {9, 9, 9, 9};
    read(pipes[0], r, sizeof(r));
    read(pipes[0], e, sizeof(e));
    waitpid(child, NULL, 0);
    for (int k = 0; k < 4; ++k) printf(", other %d %d", r[k], e[k]);
    printf(", unlock %d\n", lockf(fd, F_ULOCK, 3));
    close(fd);
}

static void removed(const struct mach_header *header, intptr_t slide)
{
    (void)header;
    (void)slide;
}

int main(void)
{
    char dir[] = "/tmp/leftXXXXXX", path[128], text[256];
    mkdtemp(dir);
    snprintf(path, sizeof(path), "%s/err", dir);

    to_file(path);
    errno = ENOENT;
    perror("name");
    errno = EACCES;
    perror("");
    errno = 0;
    perror(NULL);
    errno = 4000;
    perror("odd");
    show("perror", path);
    to_file(path);
    psignal(SIGSEGV, "sig");
    psignal(SIGHUP, "");
    psignal(99, "far");
    psignal(0, NULL);
    show("psignal", path);
    to_file(path);
    CFShow(CFSTR("plain"));
    CFShow(kCFBooleanTrue);
    int seven = 7;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &seven);
    CFShow(n);
    CFArrayRef list = CFArrayCreate(NULL, (const void **)&n, 1, &kCFTypeArrayCallBacks);
    CFShow(list);
    CFDictionaryRef map = CFDictionaryCreate(NULL, (const void *[]){CFSTR("key")}, (const void **)&n, 1, &kCFTypeDictionaryKeyCallBacks,
                                             &kCFTypeDictionaryValueCallBacks);
    CFShow(map);
    show("CFShow", path);

    unsigned char pat[40];
    memset(pat, 0xee, sizeof(pat));
    memset_pattern16(pat, "0123456789abcdef", 37);
    printf("pattern %.37s %02x\n", pat, pat[37]);

    snprintf(path, sizeof(path), "%s/lock", dir);
    locks(path);

    DIR *d = opendir(dir);
    int first = 0, again = 0;
    while (readdir(d)) ++first;
    rewinddir(d);
    while (readdir(d)) ++again;
    closedir(d);
    printf("entries %d, after rewinding %d\n", first, again);

    int fd = open("/dev/null", O_RDONLY);
    printf("ttyname_r of a file %d", ttyname_r(fd, text, sizeof(text)));
    printf(", of nothing %d\n", ttyname_r(77, text, sizeof(text)));
    close(fd);

    struct fstab *fs = getfsfile("/");
    printf("root %d %s %s\n", fs != NULL, fs ? fs->fs_file : "-", fs ? fs->fs_type : "-");
    printf("by device %d, unknown %d %d\n", fs && getfsspec(fs->fs_spec) != NULL, getfsfile("/no such") == NULL, getfsspec("nodev") == NULL);
    if (fs) {
        struct statfs st;
        statfs("/", &st);
        printf("spec is the device %d, kind is the volume's %d, options %s, dump %d pass %d\n", !strcmp(fs->fs_spec, st.f_mntfromname),
               !strcmp(fs->fs_vfstype, st.f_fstypename), fs->fs_mntops, fs->fs_freq, fs->fs_passno);
    }
    int count = 0;
    printf("setfsent %d:", setfsent());
    while ((fs = getfsent()) && ++count < 9) printf(" %s", fs->fs_file);
    printf(", then %d", getfsent() == NULL);
    printf(", again %d", setfsent());
    fs = getfsent();
    printf(" %s\n", fs ? fs->fs_file : "-");
    endfsent();

    errno = 0;
    size_t size = confstr(_CS_PATH, NULL, 0);
    memset(text, 'x', sizeof(text));
    size_t cut = confstr(_CS_PATH, text, 5);
    printf("confstr %lu %lu %.6s", size, cut, text);
    confstr(_CS_PATH, text, sizeof(text));
    printf(" %s", text);
    errno = 0;
    size = confstr(9999, text, sizeof(text));
    printf(", unknown %lu %d\n", size, errno);
    size = confstr(_CS_DARWIN_USER_TEMP_DIR, text, sizeof(text));
    printf("temp dir %d %d\n", size == strlen(text) + 1, text[0] == '/' && text[size - 2] == '/');

    memset(text, 0, sizeof(text));
    int length = proc_name(getpid(), text, sizeof(text));
    printf("proc_name %d starts as this program %d", length == (int)strlen(text), !strncmp(text, "libc_leftovers", 14));
    errno = 0;
    length = proc_name(-5, text, sizeof(text));
    printf(", unknown %d %d\n", length, errno);

    const struct mach_header *me = _dyld_get_image_header(0);
    const struct section *s = getsectbynamefromheader(me, "__DATA", "__odd");
    printf("section %d size %d value %d, missing %d\n", s != NULL, s ? (int)s->size : 0,
           s ? *(int *)(s->addr + _dyld_get_image_vmaddr_slide(0)) : 0, getsectbynamefromheader(me, "__DATA", "__none") == NULL);
    _dyld_register_func_for_remove_image(removed);
    printf("bind fully %d\n", _dyld_bind_fully_image_containing_address((void *)main));
    printf("symbols %d %d\n", NSIsSymbolNameDefined("_printf"), NSIsSymbolNameDefined("_no_such_thing"));

    pthread_condattr_t ca;
    printf("condattr %d", pthread_condattr_init(&ca));
    printf(" %d", pthread_condattr_destroy(&ca));
    printf(" %d\n", pthread_condattr_destroy(&ca));

    unsigned char packed[64], plain[64];
    uLongf packed_size = sizeof(packed);
    compress(packed, &packed_size, (const Bytef *)"hello hello hello", 18);
    z_stream z;
    memset(&z, 0, sizeof(z));
    printf("inflateInit %d", inflateInit_(&z, ZLIB_VERSION, sizeof(z)));
    z.next_in = packed, z.avail_in = (uInt)packed_size, z.next_out = plain, z.avail_out = sizeof(plain);
    printf(" %d %s", inflate(&z, Z_FINISH), plain);
    printf(" %d", inflateEnd(&z));
    printf(", other version %d", inflateInit_(&z, "0.9", sizeof(z)));
    printf(", other size %d\n", inflateInit_(&z, ZLIB_VERSION, 11));

    char command[160];
    snprintf(command, sizeof(command), "rm -r %s", dir);
    printf("removed %d\n", system(command));
    return 0;
}
