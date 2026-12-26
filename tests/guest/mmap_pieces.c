#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

enum { SIZE = 0x40000, VIEWS = 1500, ROUNDS = 30000 };

static char expected(int at) { return (char)(at * 7 + at / 4096); }

static int right(const char *view, int from, int length)
{
    for (int k = 0; k < length; k += 511)
        if (view[k] != expected(from + k)) return 0;
    return view[length - 1] == expected(from + length - 1);
}

int main(void)
{
    char path[] = "/tmp/s32_mmap_pieces_XXXXXX";
    int fd = mkstemp(path);
    char *contents = malloc(SIZE);
    for (int k = 0; k < SIZE; ++k) contents[k] = expected(k);
    write(fd, contents, SIZE);

    /* sizes that are no multiple of 16 KB, as in Victoria 2: 2.4 GB in all, so what stays behind would not fit */
    int bad = 0;
    for (int k = 0; k < ROUNDS && !bad; ++k) {
        size_t length = 0x10080 + 4096 * (k % 5);
        char *view = mmap(NULL, length, PROT_READ, MAP_PRIVATE, fd, 0);
        if (view == MAP_FAILED) {
            printf("round %d: errno %d\n", k, errno);
            bad = 1;
        } else {
            bad = !right(view, 0, 5000) || view[length - 1] != expected((int)length - 1) || munmap(view, length);
        }
    }
    printf("one after the other: %s\n", bad ? "wrong" : "right");

    /* many at once, given back in pieces of 4 KB from the front, the back and the middle */
    static char *views[VIEWS];
    int made = 0, kept = 0, given = 0;
    for (int k = 0; k < VIEWS; ++k) {
        views[k] = mmap(NULL, 0x9000, PROT_READ, MAP_SHARED, fd, 0x4000 * (k % 8));
        made += views[k] != MAP_FAILED && right(views[k], 0x4000 * (k % 8), 0x9000);
    }
    for (int k = 0; k < VIEWS; ++k) {
        given += !munmap(views[k] + 0x1000 * (k % 9), 0x1000);
        for (int page = 0; page < 9; ++page)
            if (page != k % 9) kept += right(views[k] + 0x1000 * page, 0x4000 * (k % 8) + 0x1000 * page, 0x1000);
    }
    for (int page = 0; page < 9; ++page)
        for (int k = 0; k < VIEWS; ++k)
            if (page != k % 9) given += !munmap(views[k] + 0x1000 * page, 0x1000);
    printf("views %d, kept %d, given back %d\n", made, kept, given);

    /* a page that was given back can be used for something else, and the file keeps what was written through the rest */
    char *shared = mmap(NULL, 0x6000, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    memset(shared + 0x5000, 'x', 0x1000);
    printf("back given: %d\n", munmap(shared + 0x1000, 0x5000));
    memset(shared, 'y', 0x1000);
    printf("front given: %d\n", munmap(shared, 0x1000));
    char *plain = mmap(NULL, 0x3000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    int zero = plain != MAP_FAILED;
    for (int k = 0; zero && k < 0x3000; ++k) zero = !plain[k];
    char at[3] = {0};
    pread(fd, at, 1, 0);
    pread(fd, at + 1, 1, 0x5fff);
    printf("fresh memory is empty: %d, file has %s\n", zero, at);
    close(fd);
    unlink(path);
    return 0;
}
