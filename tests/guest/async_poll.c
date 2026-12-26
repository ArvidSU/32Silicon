// sdk: 10.6
// Asynchronous Toolbox calls without a completion routine, in a program with one thread that watches the result change in
// memory, as Inside Macintosh shows it: everything the call reports must be there once ioResult says it is over.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

/* the results lie in different cache lines */
static char room[4096] __attribute__((aligned(4096)));
static char buffer[4096] __attribute__((aligned(4096)));

static __attribute__((noinline)) SInt16 watch(volatile SInt16 *result, volatile SInt32 *a, volatile char *b, SInt32 *seen, char *last)
{
    SInt16 r;
    SInt32 x;
    char y;
    do {
        r = *result;
        x = *a;
        y = *b;
    } while (r == 1);
    *seen = x;
    *last = y;
    return r;
}

static int fired;

static void timer(TMTaskPtr task)
{
    (void)task;
    ++fired;
}

int main(void)
{
    char path[1100];
    snprintf(path, sizeof(path), "%s/async_poll-%d", getenv("TMPDIR"), getpid());
    FILE *f = fopen(path, "w");
    if (!f) return 1;
    for (int k = 0; k < 65536; ++k) fputc(k * 7 + (k >> 8), f);
    fclose(f);
    FSRef ref;
    HFSUniStr255 name;
    SInt16 fork;
    if (FSPathMakeRef((const UInt8 *)path, &ref, NULL) || FSGetDataForkName(&name) ||
        FSOpenFork(&ref, name.length, name.unicode, fsRdPerm, &fork))
        return 2;
    int errors = 0, position = 0, data = 0;
    FSForkIOParam *pb = (FSForkIOParam *)(room + 1024 - (offsetof(FSForkIOParam, positionOffset) & ~3u));
    for (int k = 0; k < 20000; ++k) {
        memset(pb, 0, sizeof(*pb));
        SInt32 from = (k * 7) & 32767, count = 1 + (k & 7);
        pb->forkRefNum = fork;
        pb->positionMode = fsFromStart;
        pb->positionOffset = from;
        pb->requestCount = count;
        pb->buffer = buffer + 256 * (k & 7);
        SInt32 seen;
        char last, *end = (char *)pb->buffer + count - 1, want = (char)((from + count - 1) * 7 + ((from + count - 1) >> 8));
        *end = (char)~want;
        PBReadForkAsync(pb);
        errors += watch(&pb->ioResult, (SInt32 *)&pb->positionOffset, end, &seen, &last) != 0;
        position += seen != from + count;
        data += last != want;
    }
    printf("reads: %d errors, %d old positions, %d old bytes\n", errors, position, data);
    unlink(path);

    TMTask task;
    memset(&task, 0, sizeof(task));
    task.tmAddr = NewTimerUPP(timer);
    InstallTimeTask((QElemPtr)&task);
    PrimeTimeTask((QElemPtr)&task, 5);
    volatile short *type = &task.qType;
    while (*type & kTMTaskActive) {}
    for (int k = 0; k < 2000 && !*(volatile int *)&fired; ++k) usleep(1000);
    RemoveTimeTask((QElemPtr)&task);
    printf("timer ran %d time%s\n", fired, fired == 1 ? "" : "s");
    return 0;
}
