// sdk: 10.6
#include <dirent.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

/* newer than the 10.6 headers */
extern int __darwin_check_fd_set_overflow(int, const void *, int);
extern char *stpncpy(char *, const char *, size_t), *__stpcpy_chk(char *, const char *, size_t);
extern char *__stpncpy_chk(char *, const char *, size_t, size_t);
extern void *memmem(const void *, size_t, const void *, size_t), *__memccpy_chk(void *, const void *, int, size_t, size_t);
extern wchar_t *wcsdup(const wchar_t *), *wcpcpy(wchar_t *, const wchar_t *);
extern void *aligned_alloc(size_t, size_t);
extern int openat(int, const char *, int, ...);
extern int fstatat(int, const char *, struct stat *, int) __asm__("_fstatat$INODE64");
extern int futimens(int, const struct timespec[2]), utimensat(int, const char *, const struct timespec[2], int);
extern int clock_getres(int, struct timespec *);
extern DIR *fdopendir(int);
extern void dispatch_queue_set_specific(dispatch_queue_t, const void *, void *, dispatch_function_t);
extern void *dispatch_queue_get_specific(dispatch_queue_t, const void *), *dispatch_get_specific(const void *);

extern uint64_t load_8(const volatile uint64_t *, int) __asm__("___atomic_load_8");
extern void store_8(volatile uint64_t *, uint64_t, int) __asm__("___atomic_store_8");
extern uint64_t exchange_8(volatile uint64_t *, uint64_t, int) __asm__("___atomic_exchange_8");
extern uint64_t add_8(volatile uint64_t *, uint64_t, int) __asm__("___atomic_fetch_add_8");
extern uint64_t xor_8(volatile uint64_t *, uint64_t, int) __asm__("___atomic_fetch_xor_8");
extern _Bool compare_8(volatile uint64_t *, uint64_t *, uint64_t, int, int) __asm__("___atomic_compare_exchange_8");
extern void load_any(size_t, const void *, void *, int) __asm__("___atomic_load");
extern void store_any(size_t, void *, const void *, int) __asm__("___atomic_store");
extern _Bool compare_any(size_t, void *, void *, const void *, int, int) __asm__("___atomic_compare_exchange");

static void text(void)
{
    char to[8];
    memset(to, 'x', sizeof(to));
    char *end = stpncpy(to, "abc", 6);
    printf("stpncpy %d [%s] %d %d %c\n", (int)(end - to), to, to[4], to[5], to[6]);
    printf("full %d\n", (int)(stpncpy(to, "abcdefgh", 4) - to));
    end = __stpcpy_chk(to, "hello", sizeof(to));
    printf("stpcpy %d [%s]\n", (int)(end - to), to);
    printf("stpncpy_chk %d\n", (int)(__stpncpy_chk(to, "hi", 5, sizeof(to)) - to));
    end = __memccpy_chk(to, "one,two", ',', 7, sizeof(to));
    printf("memccpy %d\n", (int)(end - to));
    const char *in = "aabaabaac";
    char *found = memmem(in, 9, "aac", 3);
    printf("memmem %d %d %d\n", (int)(found - in), memmem(in, 8, "aac", 3) == NULL, memmem(in, 2, "aab", 3) == NULL);
    wchar_t wide[8], *copy = wcsdup(L"wide");
    printf("wide %d %ls %ls\n", (int)(wcpcpy(wide, L"text") - wide), wide, copy);
    free(copy);
    void *p = aligned_alloc(256, 512);
    printf("aligned %d", (int)((uintptr_t)p % 256));
    free(p);
    errno = 0;
    size_t odd = 24;
    p = aligned_alloc(odd, 48);
    printf(" %d %d\n", p == NULL, errno == EINVAL);
    fd_set set;
    FD_ZERO(&set);
    printf("fd_set %d %d %d %d\n", __darwin_check_fd_set_overflow(3, &set, 0), __darwin_check_fd_set_overflow(1024, &set, 0),
           __darwin_check_fd_set_overflow(1024, &set, 1), __darwin_check_fd_set_overflow(-1, &set, 1));
}

static void files(void)
{
    char folder[] = "/tmp/newer_calls.XXXXXX";
    if (!mkdtemp(folder)) return;
    int dir = open(folder, O_RDONLY);
    int fd = openat(dir, "file", O_CREAT | O_RDWR, 0640);
    printf("wrote %d\n", (int)write(fd, "hello", 5));
    struct timespec times[2] = {{1000000000, 5}, {1100000000, 7000}};
    printf("futimens %d\n", futimens(fd, times));
    struct stat s;
    int r = fstatat(dir, "file", &s, 0);
    printf("fstatat %d size %d mode %o time %ld\n", r, (int)s.st_size, s.st_mode & 0777, (long)s.st_mtime);
    times[1].tv_sec = 1200000000;
    r = utimensat(dir, "file", times, 0);
    fstat(fd, &s);
    printf("utimensat %d time %ld.%ld\n", r, (long)s.st_mtimespec.tv_sec, (long)s.st_mtimespec.tv_nsec);
    errno = 0;
    r = fstatat(dir, "none", &s, 0);
    printf("missing %d %d\n", r, errno == ENOENT);
    close(fd);
    DIR *d = fdopendir(dir);
    for (struct dirent *e; d && (e = readdir(d));)
        if (e->d_name[0] != '.') printf("entry %s\n", e->d_name);
    if (d) closedir(d);
    char path[64];
    snprintf(path, sizeof(path), "%s/file", folder);
    unlink(path);
    printf("removed %d\n", rmdir(folder));
    struct timespec step = {-1, -1};
    r = clock_getres(0, &step);
    printf("clock %d %ld %d\n", r, (long)step.tv_sec, step.tv_nsec > 0);
}

static volatile uint64_t shared;
static void *count(void *unused)
{
    for (int i = 0; i < 20000; ++i) add_8(&shared, 0x100000001ull, 5);
    return unused;
}

static void atomics(void)
{
    store_8(&shared, 0x1122334455667788ull, 5);
    printf("load %llx\n", load_8(&shared, 5));
    printf("exchange %llx\n", exchange_8(&shared, 40, 5));
    uint64_t expected = 41;
    int first = compare_8(&shared, &expected, 7, 5, 5);
    printf("compare %d %llu", first, expected);
    printf(" %d", compare_8(&shared, &expected, 7, 5, 5));
    printf(" %llu\n", load_8(&shared, 5));
    printf("xor %llu", xor_8(&shared, 2, 5));
    printf(" %llu\n", load_8(&shared, 5));
    store_8(&shared, 0, 5);
    pthread_t threads[4];
    for (int i = 0; i < 4; ++i) pthread_create(&threads[i], NULL, count, NULL);
    for (int i = 0; i < 4; ++i) pthread_join(threads[i], NULL);
    printf("counted %llu %llu\n", shared >> 32, shared & 0xffffffff);
    struct { int a[5]; } big = {{1, 2, 3, 4, 5}}, other = {{9, 8, 7, 6, 5}}, seen;
    load_any(sizeof(big), &big, &seen, 5);
    printf("big %d %d", seen.a[0], seen.a[4]);
    printf(" %d", compare_any(sizeof(big), &big, &other, &seen, 5, 5));
    printf(" %d", other.a[0]);
    seen.a[0] = 77;
    printf(" %d %d", compare_any(sizeof(big), &big, &other, &seen, 5, 5), big.a[0]);
    store_any(8, (void *)&shared, &seen, 5);
    printf(" %x\n", (unsigned)shared);
}

static dispatch_semaphore_t ended;
static void gone(void *context)
{
    printf("gone %s\n", (char *)context);
    dispatch_semaphore_signal(ended);
}

static void queues(void)
{
    static int key, other;
    ended = dispatch_semaphore_create(0);
    dispatch_queue_t outer = dispatch_queue_create("outer", NULL), inner = dispatch_queue_create("inner", NULL);
    dispatch_queue_set_specific(outer, &key, "first", gone);
    dispatch_queue_set_specific(outer, &key, "second", gone);
    dispatch_semaphore_wait(ended, DISPATCH_TIME_FOREVER);
    printf("specific %s", (char *)dispatch_queue_get_specific(outer, &key));
    printf(" %d %d\n", dispatch_queue_get_specific(outer, &other) == NULL, dispatch_get_specific(&key) == NULL);
    dispatch_sync(outer, ^{ printf("inside %s\n", (char *)dispatch_get_specific(&key)); });
    dispatch_set_target_queue(inner, outer);
    dispatch_sync(inner, ^{ printf("through %s\n", (char *)dispatch_get_specific(&key)); });
    dispatch_queue_set_specific(outer, &key, NULL, NULL);
    dispatch_semaphore_wait(ended, DISPATCH_TIME_FOREVER);
    printf("cleared %d\n", dispatch_queue_get_specific(outer, &key) == NULL);
    dispatch_release(inner);
    dispatch_release(outer);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    text();
    files();
    atomics();
    queues();
    return 0;
}
