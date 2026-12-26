// sdk: 10.6
// Guests see an Intel Mac's clock: mach_timebase_info is 1/1, so mach_absolute_time counts
// nanoseconds, and every host time handed over (CoreAudio, CoreVideo, UpTime) uses the same units.
// Feral's games divide by 1e9 * numer / denom and ran 1,700 times slow on the 125/3 timebase.
#include <CoreAudio/HostTime.h>
#include <CoreServices/CoreServices.h>
#include <CoreVideo/CoreVideo.h>
#include <mach/mach_time.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

static int near(uint64_t a, uint64_t b, uint64_t slack) { return a > b ? a - b <= slack : b - a <= slack; }

int main(void)
{
    mach_timebase_info_data_t info;
    mach_timebase_info(&info);
    printf("timebase %u/%u\n", info.numer, info.denom);
    uint64_t start = mach_absolute_time();
    usleep(100000);
    uint64_t elapsed = mach_absolute_time() - start;
    printf("100 ms sleep measures 90-400 ms: %d\n", elapsed >= 90000000ull && elapsed <= 400000000ull);
    uint64_t now = mach_absolute_time();
    printf("audio host time matches: %d\n", near(AudioGetCurrentHostTime(), now, 50000000ull));
    printf("audio frequency %.0f, nanos identity %d %d\n", AudioGetHostClockFrequency(),
           AudioConvertHostTimeToNanos(123456789ull) == 123456789ull,
           AudioConvertNanosToHostTime(987654321ull) == 987654321ull);
    printf("video host time matches: %d, frequency %.0f\n", near(CVGetCurrentHostTime(), now, 50000000ull),
           CVGetHostClockFrequency());
    AbsoluteTime up = UpTime();
    Nanoseconds ns = AbsoluteToNanoseconds(up);
    uint64_t up_ns = ((uint64_t)ns.hi << 32) | ns.lo;
    printf("UpTime matches: %d\n", near(up_ns, now, 50000000ull));
    uint64_t deadline = mach_absolute_time() + 50000000ull;
    mach_wait_until(deadline);
    uint64_t after = mach_absolute_time();
    printf("mach_wait_until 50 ms: %d\n", after >= deadline && after - deadline < 300000000ull);
    return 0;
}
