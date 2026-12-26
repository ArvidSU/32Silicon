// sdk: 10.6
// Multiprocessing timers and delays.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static UInt64 now(void)
{
    return UnsignedWideToUInt64(AbsoluteToNanoseconds(UpTime())) / 1000000;
}

int main(void)
{
    MPSemaphoreID sem;
    MPCreateSemaphore(100, 0, &sem);
    MPTimerID t;
    AbsoluteTime x;
#define AR(ms, o)                                                                                                      \
    ({                                                                                                                 \
        AbsoluteTime w = DurationToAbsolute(ms);                                                                       \
        (int)MPArmTimer(t, &w, (o) | kMPTimeIsDeltaMask);                                                              \
    })
#define AD(ms, o)                                                                                                      \
    ({                                                                                                                 \
        AbsoluteTime w = {0, 0};                                                                                       \
        w.lo = ms;                                                                                                     \
        (int)MPArmTimer(t, &w, (o) | kMPTimeIsDeltaMask | kMPTimeIsDurationMask);                                      \
    })
#define P kMPPreserveTimerIDMask
#define NEW                                                                                                            \
    MPCreateTimer(&t);                                                                                                 \
    MPSetTimerNotify(t, sem, 0, 0, 0)
#define W(ms, due)                                                                                                     \
    ({                                                                                                                 \
        UInt64 s = now();                                                                                              \
        int e = MPWaitOnSemaphore(sem, ms);                                                                            \
        int d = (int)(now() - s);                                                                                      \
        printf(" [%d after %d]", e, abs(d - due) <= 200 ? due : d);                                                      \
    })
    NEW;
    printf("rearm: %d", AR(100, P));
    W(1000, 100);
    printf(" %d", AR(100, P));
    W(1000, 100);
    usleep(200000);
    printf(" late %d", AR(100, P));
    W(1000, 0);
    printf(" late 300 %d", AR(300, P));
    W(1000, 200);
    printf("\n");
    MPDeleteTimer(t);
    NEW;
    printf("cancelled: %d", AR(1000, P));
    MPCancelTimer(t, &x);
    usleep(200000);
    printf(" %d", AR(300, P));
    W(2500, 1100);
    printf("\n");
    MPDeleteTimer(t);
    NEW;
    printf("armed longer: %d", AR(200, P));
    printf(" %d", AR(500, P));
    W(2000, 700);
    W(1000, 1000);
    printf("\n");
    MPDeleteTimer(t);
    NEW;
    printf("armed shorter: %d", AR(800, P));
    printf(" %d", AR(200, P));
    W(2000, 1000);
    W(1000, 1000);
    printf("\n");
    MPDeleteTimer(t);
    NEW;
    printf("durations: %d", AD(300, P));
    W(2000, 300);
    printf(" %d", AD(-100000, P));
    W(1000, 100);
    printf("\n");
    MPDeleteTimer(t);
    NEW;
    usleep(300000);
    printf("first arm late: %d", AR(200, P));
    W(2000, 200);
    printf("\n");
    MPDeleteTimer(t);
    NEW;
    {
        AbsoluteTime w = AddDurationToAbsolute(300, UpTime());
        printf("absolute then delta: %d", (int)MPArmTimer(t, &w, P));
        W(2000, 300);
        printf(" %d", AR(200, P));
        W(2000, 200);
        w = AddDurationToAbsolute(300, UpTime());
        printf(" %d", (int)MPArmTimer(t, &w, P));
        W(2000, 300);
        printf("\n");
    }
    MPDeleteTimer(t);
    return 0;
}
