// sdk: 10.6
#import <Foundation/Foundation.h>
#include <dlfcn.h>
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

@interface NSValue (S32CMTime)
+ (NSValue *)valueWithCMTime:(CMTime)time;
- (CMTime)CMTimeValue;
+ (NSValue *)valueWithCMTimeRange:(CMTimeRange)range;
- (CMTimeRange)CMTimeRangeValue;
@end

static void show(const char *label, CMTime t)
{
    printf("%s: value %lld timescale %d flags %u epoch %lld\n", label, (long long)t.value, t.timescale, t.flags,
           (long long)t.epoch);
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    dlopen("/System/Library/Frameworks/AVFoundation.framework/AVFoundation", RTLD_NOW);
    CMTime time = {123456789012LL, 2500, 1, 7};
    NSValue *one = [NSValue valueWithCMTime:time];
    show("time", [one CMTimeValue]);
    CMTimeRange range = {{900, 600, 1, 0}, {5000000000LL, 2500, 3, 0}};
    NSValue *two = [NSValue valueWithCMTimeRange:range];
    CMTimeRange back = [two CMTimeRangeValue];
    show("range start", back.start);
    show("range duration", back.duration);
    [pool release];
    return 0;
}
