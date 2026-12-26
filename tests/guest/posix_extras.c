#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <glob.h>
#include <mach-o/arch.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wchar.h>

static void make_file(const char *path, int pages)
{
    int fd = open(path, O_CREAT | O_TRUNC | O_RDWR, 0644);
    char page[4096];
    for (int k = 0; k < pages; ++k) {
        memset(page, 'a' + k, sizeof(page));
        write(fd, page, sizeof(page));
    }
    close(fd);
}

int main(void)
{
    char dir[512], path[600], pattern[600];
    const char *tmp = getenv("TMPDIR");
    snprintf(dir, sizeof(dir), "%s/s32-posix-%d", tmp ? tmp : "/tmp", (int)getpid());
    mkdir(dir, 0755);
    snprintf(path, sizeof(path), "%s/data.bin", dir);
    make_file(path, 4);

    char *anon = mmap(NULL, 3 * 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    printf("anon: %d, zero %d\n", anon != MAP_FAILED, anon[5000] == 0);
    anon[5000] = 7;
    printf("partial munmap: %d\n", munmap(anon + 4096, 4096));
    printf("unmap twice: %d\n", munmap(anon + 4096, 4096));
    printf("protect: %d\n", mprotect(anon, 4096, PROT_READ));
    munmap(anon, 3 * 4096);

    int fd = open(path, O_RDWR);
    char *whole = mmap(NULL, 4 * 4096, PROT_READ, MAP_PRIVATE, fd, 0);
    printf("file map: %c %c %c %c\n", whole[0], whole[4096], whole[8192], whole[16383]);
    char *offset = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, fd, 4096);
    printf("offset map: %c %c\n", offset[0], offset[4095]);
    printf("bad offset: %d %d\n", mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, fd, 100) == MAP_FAILED, errno == EINVAL);
    munmap(whole, 4 * 4096);
    munmap(offset, 4096);

    char *shared = mmap(NULL, 2 * 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 4096);
    shared[0] = 'X';
    shared[4096] = 'Y';
    printf("msync: %d\n", msync(shared, 2 * 4096, MS_SYNC));
    char check[2] = {0, 0};
    pread(fd, &check[0], 1, 4096);
    pread(fd, &check[1], 1, 8192);
    printf("shared write-through: %c %c\n", check[0], check[1]);
    shared[1] = 'Z';
    munmap(shared, 2 * 4096);
    pread(fd, &check[0], 1, 4097);
    printf("written back at unmap: %c\n", check[0]);
    char *shared0 = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    shared0[10] = 'Q';
    munmap(shared0, 4096);
    pread(fd, &check[0], 1, 10);
    printf("aligned shared write: %c\n", check[0]);
    close(fd);

    char name[64];
    snprintf(name, sizeof(name), "/s32-shm-%d", (int)getpid());
    int shm = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
    printf("shm_open: %d\n", shm >= 0);
    printf("exclusive again fails: %d\n", shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600) < 0 && errno == EEXIST);
    ftruncate(shm, 4096);
    int *one = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, shm, 0);
    int *two = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, shm, 0);
    one[3] = 1234;
    printf("two views: %d, distinct %d\n", two[3], one != two);
    munmap(one, 4096);
    munmap(two, 4096);
    close(shm);
    printf("shm_unlink: %d\n", shm_unlink(name));

    snprintf(name, sizeof(name), "/s32-sem-%d", (int)getpid());
    sem_t *sem = sem_open(name, O_CREAT, 0600, 1);
    printf("sem: %d, trywait %d, trywait again %d\n", sem != SEM_FAILED, sem_trywait(sem), sem_trywait(sem) == -1 && errno == EAGAIN);
    sem_post(sem);
    printf("sem wait: %d, close %d, unlink %d\n", sem_wait(sem), sem_close(sem), sem_unlink(name));

    snprintf(path, sizeof(path), "%s/b.txt", dir);
    make_file(path, 1);
    snprintf(path, sizeof(path), "%s/a.txt", dir);
    make_file(path, 1);
    snprintf(pattern, sizeof(pattern), "%s/*.txt", dir);
    glob_t g;
    int r = glob(pattern, 0, NULL, &g);
    printf("glob: %d, %zu matches:", r, g.gl_pathc);
    for (size_t k = 0; k < g.gl_pathc; ++k) printf(" %s", strrchr(g.gl_pathv[k], '/') + 1);
    printf("\n");
    globfree(&g);
    printf("fnmatch: %d %d\n", fnmatch("*.t?t", "a.txt", 0), fnmatch("*.png", "a.txt", 0) == FNM_NOMATCH);

    fd = open(path, O_RDONLY);
    char buffer[16] = {0};
    struct aiocb cb;
    memset(&cb, 0, sizeof(cb));
    cb.aio_fildes = fd;
    cb.aio_offset = 4090;
    cb.aio_buf = buffer;
    cb.aio_nbytes = 16;
    printf("aio_read: %d\n", aio_read(&cb));
    while (aio_error(&cb) == EINPROGRESS) usleep(100);
    printf("aio: error %d, return %zd, data %.6s\n", aio_error(&cb), aio_return(&cb), buffer);
    close(fd);

    div_t d = div(-17, 5);
    printf("div: %d %d\n", d.quot, d.rem);
    wchar_t wide[64];
    int n = swprintf(wide, 64, L"%d-%ls-%.2f", 42, L"wide", 2.5);
    printf("swprintf: %d %ls\n", n, wide);
    printf("swprintf overflow: %d\n", swprintf(wide, 4, L"%s", "toolong"));
    int x = 0;
    float f = 0;
    printf("swscanf: %d %d %.1f\n", swscanf(L"17 3.5", L"%d %f", &x, &f), x, f);
    printf("wcstof: %.2f\n", wcstof(L"1.25xyz", NULL));
    int decimal, sign;
    printf("ecvt: %s %d %d\n", ecvt(-3.14159, 4, &decimal, &sign), decimal, sign);
    const NXArchInfo *arch = NXGetLocalArchInfo();
    printf("arch: %s %d\n", arch->name, arch->cputype);

    snprintf(path, sizeof(path), "%s/a.txt", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/b.txt", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/data.bin", dir);
    unlink(path);
    rmdir(dir);
    return 0;
}
