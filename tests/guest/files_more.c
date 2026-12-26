// sdk: 10.6
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/acl.h>
#include <sys/attr.h>
#include <sys/event.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <unistd.h>

#if defined(__i386__)
struct dirent_old {
    unsigned int d_ino;
    unsigned short d_reclen;
    unsigned char d_type;
    unsigned char d_namlen;
    char d_name[256];
};

extern int scandir_old(const char *, struct dirent_old ***, int (*)(struct dirent_old *), int (*)(const void *, const void *)) __asm("_scandir");
extern int alphasort_old(const void *, const void *) __asm("_alphasort");
extern int readdir_r_old(DIR *, struct dirent_old *, struct dirent_old **) __asm("_readdir_r");
extern DIR *opendir_old(const char *) __asm("_opendir");
extern int closedir_old(DIR *) __asm("_closedir");
extern int getdirentries_old(int, char *, int, long *) __asm("_getdirentries");
#endif
extern char *fflagstostr(unsigned long);
extern int strtofflags(char **, unsigned long *, unsigned long *);

#if defined(__i386__)
#define SCAN_CONST
#define SCAN_ARG const void *
#define BULK_INT unsigned long
#else
#define BULK_INT u_int32_t
#define SCAN_CONST const
#define SCAN_ARG const struct dirent **
#endif

static char base[1024];

static const char *in_base(const char *name)
{
    static char path[2][1200];
    static int which;
    which ^= 1;
    snprintf(path[which], sizeof(path[which]), "%s/%s", base, name);
    return path[which];
}

static void make_file(const char *name, const char *text)
{
    int fd = open(in_base(name), O_CREAT | O_TRUNC | O_WRONLY, 0644);
    write(fd, text, strlen(text));
    close(fd);
}

static int not_dot(SCAN_CONST struct dirent *e) { return e->d_name[0] != '.'; }
#if defined(__i386__)
static int not_dot_old(struct dirent_old *e) { return e->d_name[0] != '.'; }
#endif

int main(void)
{
    snprintf(base, sizeof(base), "%s/files_more.%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", getpid());
    mkdir(base, 0755);
    make_file("b.txt", "bravo");
    make_file("a.txt", "alpha!");
    make_file("c.txt", "charlie..");

    struct attrlist list;
    memset(&list, 0, sizeof(list));
    list.bitmapcount = ATTR_BIT_MAP_COUNT;
    list.commonattr = ATTR_CMN_NAME | ATTR_CMN_OBJTYPE | ATTR_CMN_MODTIME | ATTR_CMN_OWNERID;
    list.fileattr = ATTR_FILE_TOTALSIZE | ATTR_FILE_LINKCOUNT;
    struct {
        u_int32_t length;
        attrreference_t name;
        fsobj_type_t type;
        struct timespec modified;
        uid_t owner;
        u_int32_t links;
        off_t size;
        char names[64];
    } __attribute__((packed)) attrs;
    memset(&attrs, 0, sizeof(attrs));
    struct stat st;
    stat(in_base("a.txt"), &st);
    int r = getattrlist(in_base("a.txt"), &list, &attrs, sizeof(attrs), 0);
    printf("getattrlist: %d length %u name %s type %u size %lld links %u owner %d mtime %d\n", r, attrs.length,
           (char *)&attrs.name + attrs.name.attr_dataoffset, attrs.type, (long long)attrs.size, attrs.links,
           attrs.owner == getuid(), attrs.modified.tv_sec == st.st_mtimespec.tv_sec);

    struct attrlist set;
    memset(&set, 0, sizeof(set));
    set.bitmapcount = ATTR_BIT_MAP_COUNT;
    set.commonattr = ATTR_CMN_MODTIME;
    struct timespec when = {1000000000, 0};
    printf("setattrlist: %d\n", setattrlist(in_base("a.txt"), &set, &when, sizeof(when), 0));
    stat(in_base("a.txt"), &st);
    printf("modified now: %ld\n", (long)st.st_mtimespec.tv_sec);
    int fd = open(in_base("a.txt"), O_RDONLY);
    memset(&attrs, 0, sizeof(attrs));
    r = fgetattrlist(fd, &list, &attrs, sizeof(attrs), 0);
    printf("fgetattrlist: %d mtime %ld size %lld\n", r, (long)attrs.modified.tv_sec, (long long)attrs.size);
    struct timespec later = {1100000000, 0};
    printf("fsetattrlist: %d\n", fsetattrlist(fd, &set, &later, sizeof(later), 0));
    fstat(fd, &st);
    printf("modified again: %ld\n", (long)st.st_mtimespec.tv_sec);
    close(fd);

    struct attrlist returned = list;
    returned.commonattr |= ATTR_CMN_RETURNED_ATTRS;
    struct {
        u_int32_t length;
        attribute_set_t set;
        attrreference_t name;
    } __attribute__((packed)) small;
    returned.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
    returned.fileattr = 0;
    r = getattrlist(in_base("c.txt"), &returned, &small, sizeof(small), FSOPT_REPORT_FULLSIZE);
    printf("returned attrs: %d full length %u common %x\n", r, small.length, small.set.commonattr);

    struct attrlist bulk;
    memset(&bulk, 0, sizeof(bulk));
    bulk.bitmapcount = ATTR_BIT_MAP_COUNT;
    bulk.commonattr = ATTR_CMN_NAME | ATTR_CMN_OBJTYPE | ATTR_CMN_MODTIME;
    fd = open(base, O_RDONLY);
    char bulk_buffer[4096];
    BULK_INT bulk_count = 16, bulk_base = 0, bulk_state = 0;
    r = getdirentriesattr(fd, &bulk, bulk_buffer, sizeof(bulk_buffer), &bulk_count, &bulk_base, &bulk_state, 0);
    int bulk_names = 0;
    unsigned at = 0;
    for (unsigned k = 0; r >= 0 && k < bulk_count; ++k) {
        u_int32_t entry_length = *(u_int32_t *)(bulk_buffer + at);
        attrreference_t *name = (attrreference_t *)(bulk_buffer + at + 4);
        const char *entry_name = (const char *)name + name->attr_dataoffset;
        bulk_names += !strcmp(entry_name, "a.txt") || !strcmp(entry_name, "b.txt") || !strcmp(entry_name, "c.txt");
        u_int32_t type = *(u_int32_t *)(bulk_buffer + at + 12);
        bulk_names += type == 1 ? 0 : 100;
        at += entry_length;
    }
    printf("getdirentriesattr: %d count %u names %d\n", r >= 0, (unsigned)bulk_count, bulk_names);
    close(fd);

    struct timeval times[2] = {{1200000000, 0}, {1200000001, 0}};
    printf("utimes: %d\n", utimes(in_base("b.txt"), times));
    stat(in_base("b.txt"), &st);
    printf("b times: %ld %ld %ld\n", (long)st.st_atimespec.tv_sec, (long)st.st_mtimespec.tv_sec,
           (long)st.st_mtimespec.tv_nsec);
    symlink("b.txt", in_base("link"));
    times[1].tv_sec = 1300000000;
    printf("lutimes: %d\n", lutimes(in_base("link"), times));
    lstat(in_base("link"), &st);
    printf("link mtime: %ld\n", (long)st.st_mtimespec.tv_sec);
    fd = open(in_base("c.txt"), O_RDONLY);
    times[1].tv_sec = 1400000000;
    printf("futimes: %d\n", futimes(fd, times));
    fstat(fd, &st);
    printf("c mtime: %ld\n", (long)st.st_mtimespec.tv_sec);
    close(fd);
    unlink(in_base("link"));

    struct statfs fs;
    printf("statfs64: %d %d %d\n", statfs(base, &fs), fs.f_bsize > 0, fs.f_fstypename[0] != 0);
    fd = open(base, O_RDONLY);
    printf("fstatfs64: %d %d\n", fstatfs(fd, &fs), fs.f_blocks > 0);
    close(fd);
    printf("getfsstat64: %d\n", getfsstat(NULL, 0, MNT_NOWAIT) > 0);
    struct statfs *mounts = NULL;
    int count = getmntinfo(&mounts, MNT_NOWAIT);
    int root = 0;
    for (int k = 0; k < count; ++k) root |= !strcmp(mounts[k].f_mntonname, "/");
    printf("getmntinfo64: %d root %d\n", count > 0, root);

    DIR *dir = opendir(base);
    struct dirent entry, *result;
    int seen = 0;
    long mark = -1;
    char marked[64] = "";
    while (!readdir_r(dir, &entry, &result) && result) {
        if (entry.d_name[0] == '.') continue;
        ++seen;
        if (mark < 0) {
            mark = telldir(dir);
            readdir_r(dir, &entry, &result);
            snprintf(marked, sizeof(marked), "%s", result ? entry.d_name : "");
            seekdir(dir, mark);
        }
    }
    printf("readdir_r: %d\n", seen);
    seekdir(dir, mark);
    readdir_r(dir, &entry, &result);
    printf("seekdir returns to the same entry: %d\n", result && !strcmp(entry.d_name, marked));
    closedir(dir);

    struct dirent **names = NULL;
    count = scandir(base, &names, not_dot, alphasort);
    printf("scandir:");
    for (int k = 0; k < count; ++k) {
        printf(" %s", names[k]->d_name);
        free(names[k]);
    }
    printf("\n");
    free(names);
    count = scandir_b(base, &names, ^(SCAN_CONST struct dirent *e) { return (int)(e->d_name[0] != '.' && e->d_name[0] != 'b'); },
                      ^(SCAN_ARG x, SCAN_ARG y) {
                          return -strcmp((*(struct dirent **)x)->d_name, (*(struct dirent **)y)->d_name);
                      });
    printf("scandir_b:");
    for (int k = 0; k < count; ++k) printf(" %s", names[k]->d_name);
    printf("\n");
#if defined(__i386__)
    struct dirent_old **old_names = NULL;
    count = scandir_old(base, &old_names, not_dot_old, alphasort_old);
    printf("scandir old:");
    for (int k = 0; k < count; ++k) printf(" %s/%d", old_names[k]->d_name, old_names[k]->d_namlen);
    printf("\n");
    DIR *old_dir = opendir_old(base);
    struct dirent_old old_entry, *old_result;
    seen = 0;
    while (!readdir_r_old(old_dir, &old_entry, &old_result) && old_result) seen += old_entry.d_name[0] != '.';
    printf("readdir_r old: %d\n", seen);
    closedir_old(old_dir);

    fd = open(base, O_RDONLY);
    char buffer[4096];
    long position = 0;
    seen = 0;
    for (int n; (n = getdirentries_old(fd, buffer, sizeof(buffer), &position)) > 0;) {
        for (int at = 0; at < n;) {
            struct dirent_old *e = (struct dirent_old *)(buffer + at);
            seen += e->d_name[0] != '.';
            at += e->d_reclen;
        }
    }
    printf("getdirentries: %d\n", seen);
    close(fd);

#else
    count = scandir(base, &names, not_dot, alphasort);
    printf("scandir old:");
    for (int k = 0; k < count; ++k) printf(" %s/%d", names[k]->d_name, names[k]->d_namlen);
    printf("\n");
    printf("readdir_r old: %d\n", count);
    printf("getdirentries: %d\n", count);
#endif
    acl_t acl = acl_from_text("!#acl 1\nuser:FFFFEEEE-DDDD-CCCC-BBBB-AAAA000000C9:root:0:allow:read,write\n");
    printf("acl_from_text: %d valid %d\n", acl != NULL, acl_valid(acl));
    acl_entry_t ace = NULL;
    printf("acl_get_entry: %d\n", acl_get_entry(acl, ACL_FIRST_ENTRY, &ace));
    acl_tag_t tag = 0;
    acl_get_tag_type(ace, &tag);
    printf("tag allow: %d\n", tag == ACL_EXTENDED_ALLOW);
    acl_permset_t perms = NULL;
    acl_get_permset(ace, &perms);
    printf("read %d write %d execute %d\n", acl_get_perm_np(perms, ACL_READ_DATA), acl_get_perm_np(perms, ACL_WRITE_DATA),
           acl_get_perm_np(perms, ACL_EXECUTE));
    acl_add_perm(perms, ACL_EXECUTE);
    acl_delete_perm(perms, ACL_WRITE_DATA);
    acl_set_permset(ace, perms);
    acl_flagset_t flags = NULL;
    acl_get_flagset_np(ace, &flags);
    acl_add_flag_np(flags, ACL_ENTRY_FILE_INHERIT);
    acl_set_flagset_np(ace, flags);
    printf("inherit flag: %d\n", acl_get_flag_np(flags, ACL_ENTRY_FILE_INHERIT));
    void *qualifier = acl_get_qualifier(ace);
    printf("qualifier: %02x\n", qualifier ? ((unsigned char *)qualifier)[15] : 0);
    acl_free(qualifier);
    ssize_t text_length = 0;
    char *text = acl_to_text(acl, &text_length);
    printf("acl_to_text: execute %d read %d write %d inherit %d length ok %d\n", strstr(text, "execute") != NULL,
           strstr(text, "read") != NULL, strstr(text, "write") != NULL, strstr(text, "file_inherit") != NULL,
           text_length == (ssize_t)strlen(text));
    acl_free(text);
    ssize_t size = acl_size(acl);
    void *external = malloc(size);
    printf("acl_copy_ext: %d\n", acl_copy_ext(external, acl, size) == size);
    acl_t internal = acl_copy_int(external);
    char *again = acl_to_text(internal, NULL);
    char *first = acl_to_text(acl, NULL);
    printf("round trip: %d\n", !strcmp(again, first));
    acl_free(again);
    acl_free(first);
    acl_free(internal);
    acl_t copy = acl_dup(acl);
    acl_entry_t extra = NULL;
    printf("acl_create_entry: %d\n", acl_create_entry(&copy, &extra));
    printf("acl_copy_entry: %d\n", acl_copy_entry(extra, ace));
    int entries = 0;
    for (int id = ACL_FIRST_ENTRY; !acl_get_entry(copy, id, &extra); id = ACL_NEXT_ENTRY) ++entries;
    printf("entries: %d\n", entries);
    printf("acl_set_file: %d\n", acl_set_file(in_base("c.txt"), ACL_TYPE_EXTENDED, acl));
    acl_t read_back = acl_get_file(in_base("c.txt"), ACL_TYPE_EXTENDED);
    text = read_back ? acl_to_text(read_back, NULL) : NULL;
    printf("acl_get_file: %d\n", text && strstr(text, "execute") != NULL);
    acl_free(text);
    acl_free(read_back);
    acl_free(copy);

    filesec_t sec = filesec_init();
    mode_t mode = 0600;
    printf("filesec_set_property mode: %d\n", filesec_set_property(sec, FILESEC_MODE, &mode));
    printf("filesec_set_property acl: %d\n", filesec_set_property(sec, FILESEC_ACL, &acl));
    int valid = 0;
    filesec_query_property(sec, FILESEC_MODE, &valid);
    printf("mode valid: %d\n", valid);
    acl_t from_sec = NULL;
    printf("filesec_get_property acl: %d %d\n", filesec_get_property(sec, FILESEC_ACL, &from_sec), from_sec != NULL);
    acl_free(from_sec);
    size_t alloc = 0;
    printf("acl allocsize: %d %d\n", filesec_get_property(sec, FILESEC_ACL_ALLOCSIZE, &alloc), alloc > 0);
    fd = openx_np(in_base("d.txt"), O_CREAT | O_WRONLY, sec);
    printf("openx_np: %d\n", fd >= 0);
    close(fd);
    stat(in_base("d.txt"), &st);
    printf("d mode: %o\n", st.st_mode & 0777);
    filesec_t got = filesec_init();
    printf("statx_np: %d\n", statx_np(in_base("d.txt"), &st, got));
    mode_t got_mode = 0;
    filesec_get_property(got, FILESEC_MODE, &got_mode);
    printf("statx mode: %o size %lld\n", got_mode & 0777, (long long)st.st_size);
    mode = 0640;
    filesec_set_property(sec, FILESEC_MODE, &mode);
    filesec_set_property(sec, FILESEC_ACL, _FILESEC_REMOVE_ACL);
    printf("chmodx_np: %d\n", chmodx_np(in_base("d.txt"), sec));
    stat(in_base("d.txt"), &st);
    printf("d mode now: %o\n", st.st_mode & 0777);
    printf("filesec_unset_property: %d\n", filesec_unset_property(sec, FILESEC_MODE));
    filesec_t dup = filesec_dup(sec);
    printf("filesec_dup: %d\n", dup != NULL);
    filesec_free(dup);
    filesec_free(got);
    filesec_free(sec);
    acl_free(acl);

    char *flag_text = fflagstostr(UF_HIDDEN | UF_NODUMP);
    printf("fflagstostr: %s\n", flag_text);
    free(flag_text);
    char spec[] = "nodump,hidden,bogus";
    char *cursor = spec;
    unsigned long on = 0, off = 0;
    printf("strtofflags: %d stopped at %s on %lx\n", strtofflags(&cursor, &on, &off), cursor, on);
    void *mode_set = setmode("u+x,g-r");
    printf("getmode: %o\n", getmode(mode_set, 0644));
    free(mode_set);
    stat("/dev/null", &st);
    printf("devname: %s\n", devname(st.st_rdev, S_IFCHR));
    char name_buffer[64];
    printf("devname_r: %s\n", devname_r(st.st_rdev, S_IFCHR, name_buffer, sizeof(name_buffer)));
    int header = 0;
    long block = 0;
    char *bsize = getbsize(&header, &block);
    printf("getbsize: %s %d %ld\n", bsize, header, block);

    int pipe_fds[2];
    pipe(pipe_fds);
    int kq = kqueue();
    struct kevent change, event;
    EV_SET(&change, pipe_fds[0], EVFILT_READ, EV_ADD, 0, 0, (void *)0x1234);
    printf("kevent add: %d\n", kevent(kq, &change, 1, NULL, 0, NULL));
    write(pipe_fds[1], "12345", 5);
    struct timespec zero = {1, 0};
    printf("kevent: %d", kevent(kq, NULL, 0, &event, 1, &zero));
    printf(" ident %d data %d udata %p\n", (int)event.ident == pipe_fds[0], (int)event.data, event.udata);
    close(kq);
    kq = kqueue();
    struct kevent64_s change64, event64;
    EV_SET64(&change64, pipe_fds[0], EVFILT_READ, EV_ADD, 0, 0, 0x5678, 0, 0);
    printf("kevent64: %d", kevent64(kq, &change64, 1, &event64, 1, 0, &zero));
    printf(" data %lld udata %llx\n", (long long)event64.data, (unsigned long long)event64.udata);
    close(kq);

    int pair[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, pair);
    fd = open(in_base("c.txt"), O_RDONLY);
    off_t sent = 0;
    struct iovec head = {"head:", 5};
    struct sf_hdtr hdtr = {&head, 1, NULL, 0};
    r = sendfile(fd, pair[0], 0, &sent, &hdtr, 0);
    char got_text[64] = {0};
    read(pair[1], got_text, sizeof(got_text) - 1);
    printf("sendfile: %d sent %lld got %s\n", r, (long long)sent, got_text);
    close(fd);

    char *memory = malloc(65536);
    memset(memory, 1, 65536);
    char *page = (char *)(((unsigned long)memory + 4095) & ~4095ul);
    printf("mlock: %d\n", mlock(page, 4096));
    printf("munlock: %d\n", munlock(page, 4096));
    printf("mlockall: %d\n", mlockall(MCL_CURRENT));
    printf("munlockall: %d\n", munlockall());
    char vec[2] = {0, 0};
    printf("mincore: %d resident %d\n", mincore(page, 8192, vec), vec[0] & 1);
    printf("minherit: %d\n", minherit(page, 4096, 1));
    void *now = sbrk(0);
    void *grown = sbrk(4096);
    printf("sbrk: %d %d\n", now != (void *)-1, grown == now);
    printf("brk: %ld\n", (long)(intptr_t)brk(now));
    printf("mount: %d %d\n", mount("hfs", "/nonexistent", 0, NULL), errno == EPERM);
    printf("exchangedata: %d\n", exchangedata(in_base("a.txt"), in_base("b.txt"), 0) == 0 || errno == ENOTSUP);

    unlink(in_base("a.txt"));
    unlink(in_base("b.txt"));
    unlink(in_base("c.txt"));
    unlink(in_base("d.txt"));
    rmdir(base);
    return 0;
}
