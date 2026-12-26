#include <stdint.h>
#include <stdio.h>

typedef struct {
    int64_t value;
    int32_t timescale;
    uint32_t flags;
    int64_t epoch;
} CMTime;

typedef struct {
    CMTime start;
    CMTime duration;
} CMTimeRange;

extern const CMTime kCMTimeZero, kCMTimeInvalid, kCMTimePositiveInfinity;
extern const CMTimeRange kCMTimeRangeZero;
CMTime CMTimeMake(int64_t value, int32_t timescale);
CMTime CMTimeMakeWithSeconds(double seconds, int32_t timescale);
CMTime CMTimeAdd(CMTime a, CMTime b);
CMTime CMTimeSubtract(CMTime a, CMTime b);
CMTime CMTimeConvertScale(CMTime time, int32_t timescale, uint32_t method);
double CMTimeGetSeconds(CMTime time);
int32_t CMTimeCompare(CMTime a, CMTime b);
CMTimeRange CMTimeRangeMake(CMTime start, CMTime duration);

static void show(const char *label, CMTime t)
{
    printf("%s: value %lld timescale %d flags %u epoch %lld\n", label, (long long)t.value, t.timescale, t.flags,
           (long long)t.epoch);
}

int main(void)
{
    show("zero", kCMTimeZero);
    show("invalid", kCMTimeInvalid);
    show("infinity", kCMTimePositiveInfinity);
    CMTime a = CMTimeMake(5000000000LL, 2500), b = CMTimeMakeWithSeconds(1.5, 600);
    show("make", a);
    show("seconds", b);
    show("add", CMTimeAdd(a, b));
    show("subtract", CMTimeSubtract(a, b));
    show("scale", CMTimeConvertScale(b, 1000, 0));
    printf("get seconds %.3f %.3f\n", CMTimeGetSeconds(a), CMTimeGetSeconds(b));
    printf("compare %d %d %d\n", CMTimeCompare(a, b), CMTimeCompare(b, a), CMTimeCompare(a, a));
    CMTimeRange r = CMTimeRangeMake(b, a);
    show("range start", r.start);
    show("range duration", r.duration);
    show("range zero duration", kCMTimeRangeZero.duration);
    return 0;
}
