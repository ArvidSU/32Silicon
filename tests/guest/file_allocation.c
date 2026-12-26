// sdk: 10.6
// Allocating space, sizes on disk and locked ranges.
#pragma clang diagnostic ignored "-Wpointer-sign"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

int main(void)
{
    char q[1100];
    snprintf(q, 1100, "%s/af", getenv("TMPDIR"));
    int fd = open(q, O_CREAT | O_RDWR | O_TRUNC, 0644);
    write(fd, "0123456789", 10);
    close(fd);
    FSRef f;
    FSPathMakeRef((void *)q, &f, 0);
    short r;
    FSOpenFork(&f, 0, 0, 3, &r);
    UInt64 got;
    int e;
    struct stat st;
#define A(fl, mode, off, n)                                                                                            \
    got = 77;                                                                                                          \
    e = FSAllocateFork(r, fl, mode, off, n, &got);                                                                     \
    stat(q, &st);                                                                                                      \
    printf("alloc %d %d %d %d: %d %lld size %d blocks %d\n", fl, mode, off, n, e, got, (int)st.st_size,                \
           (int)st.st_blocks)
    A(0, 1, 0, 1);
    A(0, 2, 0, 1);
    A(0, 2, 0, 5000);
    A(0, 1, 0, 5000);
    A(1, 2, 0, 4096);
    A(2, 2, 0, 4096);
    A(0, 2, 0, 0);
    A(0, 0, 0, 100);
    A(0, 3, 5, 100);
    A(0, 9, 0, 100);
    A(0, 2, -20, 100);
    A(0, 1, 100000, 1);
    A(0, 2, 0, -1);
#define B(call, n)                                                                                                     \
    {                                                                                                                  \
        long c = n;                                                                                                    \
        e = call(r, &c);                                                                                               \
        stat(q, &st);                                                                                                  \
        printf(#call " %d: %d %ld size %d\n", (int)n, e, c, (int)st.st_size);                                          \
    }
    B(Allocate, 1) B(Allocate, 0) B(Allocate, -1) B(Allocate, 8192) B(AllocContig, 1) B(AllocContig, 5000) IOParam io;
    memset(&io, 0, sizeof io);
    io.ioRefNum = r;
    io.ioReqCount = 100;
    e = PBAllocateSync((ParmBlkPtr)&io);
    printf("pb %d %ld", e, io.ioActCount);
    io.ioActCount = 0;
    e = PBAllocContigSync((ParmBlkPtr)&io);
    printf(" contig %d %ld", e, io.ioActCount);
    FSClose(r);
    long c = 5;
    e = Allocate(r, &c);
    printf(" closed %d %ld", e, c);
    got = 3;
    e = FSAllocateFork(r, 0, 1, 0, 5, &got);
    printf(" %d %lld\n", e, got);
    FSOpenFork(&f, 0, 0, 1, &r);
    c = 5;
    e = Allocate(r, &c);
    printf("read only %d %ld", e, c);
    got = 3;
    e = FSAllocateFork(r, 0, 1, 0, 5, &got);
    printf(" %d %lld\n", e, got);
#define L(n, m, off)                                                                                                   \
    memset(&io, 0, sizeof io);                                                                                         \
    io.ioRefNum = r;                                                                                                   \
    io.ioReqCount = n;                                                                                                 \
    io.ioPosMode = m;                                                                                                  \
    io.ioPosOffset = off;                                                                                              \
    printf(" %d,%d,%d: %d", (int)n, m, off, PBLockRangeSync((ParmBlkPtr) & io));                                       \
    io.ioPosMode = m;                                                                                                  \
    printf("/%d", PBUnlockRangeSync((ParmBlkPtr) & io))
    L(5, 0, 0);
    L(5, 1, 0);
    L(5, 2, 0);
    L(5, 2, -5);
    L(5, 3, 0);
    L(5, 1, 100);
    L(5, 1, -1);
    L(0, 1, 0);
    L(-1, 1, 0);
    L(-2, 1, 0);
    L(5, 9, 0);
    printf("\n");
    return 0;
}
