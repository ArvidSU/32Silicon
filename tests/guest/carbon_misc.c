#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef int16_t OSErr;
typedef int32_t OSStatus;
typedef struct { uint8_t hidden[80]; } FSRef;
typedef struct { uint32_t lo, hi; } AbsoluteTime;
typedef struct { int16_t top, left, bottom, right; } Rect;
typedef struct { uint16_t highSeconds; uint32_t lowSeconds; uint16_t fraction; } __attribute__((packed)) UTCDateTime;
typedef uint32_t **RgnHandle;
typedef struct ForkParam {
    void *qLink;
    int16_t qType, ioTrap;
    void *ioCmdAddr;
    void (*ioCompletion)(struct ForkParam *);
    volatile int16_t ioResult;
    void *reserved1;
    int16_t reserved2;
    int16_t forkRefNum;
    uint8_t reserved3;
    int8_t permissions;
    const FSRef *ref;
    char *buffer;
    uint32_t requestCount, actualCount;
    uint16_t positionMode;
    int64_t positionOffset;
    uint8_t rest[64];
} __attribute__((packed)) ForkParam;

extern AbsoluteTime AddAbsoluteToAbsolute(AbsoluteTime, AbsoluteTime);
extern uint32_t BitAndAtomic(uint32_t, uint32_t *);
extern uint8_t CompareAndSwap(uint32_t, uint32_t, uint32_t *);
extern uint8_t TestAndSet(uint32_t, void *);
extern int32_t FixDiv(int32_t, int32_t);
extern int32_t FixRatio(int16_t, int16_t);
extern OSStatus UCConvertCFAbsoluteTimeToSeconds(double, uint32_t *);
extern OSStatus UCConvertSecondsToCFAbsoluteTime(uint32_t, double *);
extern OSStatus UCConvertCFAbsoluteTimeToUTCDateTime(double, UTCDateTime *);
extern OSStatus UCConvertUTCDateTimeToCFAbsoluteTime(const UTCDateTime *, double *);
extern void GetFNum(const unsigned char *, int16_t *);
extern RgnHandle NewRgn(void);
extern void DisposeRgn(RgnHandle);
extern void SetRectRgn(RgnHandle, int16_t, int16_t, int16_t, int16_t);
extern void UnionRgn(RgnHandle, RgnHandle, RgnHandle);
extern uint8_t RectInRgn(const Rect *, RgnHandle);
extern Rect *GetRegionBounds(RgnHandle, Rect *);
extern OSErr FSPathMakeRef(const uint8_t *, FSRef *, uint8_t *);
extern OSErr FSOpenFork(const FSRef *, unsigned long, const uint16_t *, int8_t, int16_t *);
extern OSErr FSRead(int16_t, long *, void *);
extern OSErr SetFPos(int16_t, int16_t, long);
extern OSErr GetEOF(int16_t, long *);
extern OSErr FSClose(int16_t);
extern OSErr PBReadForkAsync(ForkParam *);
extern OSErr PBReadForkSync(ForkParam *);

static volatile int completions;

static void completed(ForkParam *pb)
{
    ++completions;
}

int main(void)
{
    AbsoluteTime a = {0xffffffffu, 1}, b = {1, 2}, sum = AddAbsoluteToAbsolute(a, b);
    printf("add absolute: %u %u\n", sum.lo, sum.hi);
    uint32_t word = 0xff00ff00u;
    printf("bit and: %08x -> %08x\n", BitAndAtomic(0x0ff00000u, &word), word);
    printf("cas: %d %d %08x\n", CompareAndSwap(1, 2, &word), CompareAndSwap(0x0f000000u, 7, &word), word);
    uint8_t bits[2] = {0, 0};
    printf("test and set: %d %d %02x %02x\n", TestAndSet(9, bits), TestAndSet(9, bits), bits[0], bits[1]);
    printf("fix: %08x %08x %08x\n", (uint32_t)FixDiv(3 << 16, 2 << 16), (uint32_t)FixDiv(1, 0), (uint32_t)FixRatio(-1, 4));
    uint32_t seconds = 0;
    double back = 0;
    UCConvertCFAbsoluteTimeToSeconds(0, &seconds);
    UCConvertSecondsToCFAbsoluteTime(seconds + 60, &back);
    time_t start_2001 = 978307200;
    struct tm local_2001;
    localtime_r(&start_2001, &local_2001);
    printf("seconds since 1904 at 2001, less the local offset: %u, back %.1f\n",
           seconds - (uint32_t)local_2001.tm_gmtoff, back);
    UTCDateTime utc;
    UCConvertCFAbsoluteTimeToUTCDateTime(1.5, &utc);
    UCConvertUTCDateTimeToCFAbsoluteTime(&utc, &back);
    printf("utc: %u %u %u, back %.2f\n", utc.highSeconds, utc.lowSeconds, utc.fraction, back);
    int16_t font = -1;
    GetFNum((const unsigned char *)"\x06Geneva", &font);
    printf("geneva: %d\n", font);
    GetFNum((const unsigned char *)"\x07Missing", &font);
    printf("missing font: %d\n", font);

    RgnHandle r1 = NewRgn(), r2 = NewRgn(), r3 = NewRgn();
    SetRectRgn(r1, 0, 0, 10, 10);
    SetRectRgn(r2, 20, 5, 30, 40);
    UnionRgn(r1, r2, r3);
    Rect box, probe = {12, 12, 14, 14}, outside = {50, 50, 60, 60};
    GetRegionBounds(r3, &box);
    printf("union bounds: %d %d %d %d, contains %d %d\n", box.top, box.left, box.bottom, box.right,
           RectInRgn(&probe, r3), RectInRgn(&outside, r3));
    DisposeRgn(r1);
    DisposeRgn(r2);
    DisposeRgn(r3);

    char path[512];
    const char *tmp = getenv("TMPDIR");
    snprintf(path, sizeof(path), "%s/s32-fork-%d.txt", tmp ? tmp : "/tmp", (int)getpid());
    FILE *f = fopen(path, "w");
    fputs("0123456789abcdefghij", f);
    fclose(f);
    FSRef ref;
    int16_t fork = 0;
    printf("open: %d %d\n", FSPathMakeRef((const uint8_t *)path, &ref, NULL), FSOpenFork(&ref, 0, NULL, 1, &fork));
    long count = 4, eof = 0;
    char buffer[32] = {0};
    SetFPos(fork, 1, 10);
    printf("classic read: %d %ld %.4s\n", FSRead(fork, &count, buffer), count, buffer);
    GetEOF(fork, &eof);
    printf("eof: %ld\n", eof);
    ForkParam pb;
    memset(&pb, 0, sizeof(pb));
    pb.forkRefNum = fork;
    pb.buffer = buffer;
    pb.requestCount = 5;
    pb.positionMode = 1;
    pb.positionOffset = 2;
    pb.ioCompletion = completed;
    printf("async: %d\n", PBReadForkAsync(&pb));
    while (pb.ioResult == 1) usleep(100);
    while (!completions) usleep(100);
    printf("async done: %d %u %.5s, completions %d\n", pb.ioResult, pb.actualCount, buffer, completions);
    pb.ioCompletion = NULL;
    pb.requestCount = 100;
    pb.positionOffset = 15;
    printf("sync past eof: %d %u %.5s\n", PBReadForkSync(&pb), pb.actualCount, buffer);
    printf("close: %d %d\n", FSClose(fork), FSClose(fork));
    unlink(path);
    return 0;
}
