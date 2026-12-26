// The clock's 64-bit answer arrives whole, however it is called.
#include <mach/mach_time.h>
#include <stdint.h>
#include <stdio.h>

static uint64_t (*volatile by_pointer)(void) = mach_absolute_time;

int main(void)
{
    mach_timebase_info_data_t base;
    mach_timebase_info(&base);
    uint64_t start = mach_absolute_time(), last = start;
    int back = 0, far = 0, still = 0;
    for (int k = 0; k < 2000000; ++k) {
        uint64_t now = k & 1 ? mach_absolute_time() : by_pointer();
        back += now < last;
        far += now - start > UINT64_C(60000000000);
        still += now == last;
        last = now;
    }
    printf("went back %d, jumped %d, moved %d, uses the high half %d\n", back, far, still < 1999000, (last >> 32) != 0);
    int a = 3, b = 5;
    double x = 1.5;
    for (int k = 0; k < 1000; ++k) {
        uint64_t t = mach_absolute_time();
        a = a * 7 + (t != 0);
        b ^= a + k;
        x = x * 1.0001 + (t == 0);
    }
    printf("around it: %d %d %.6f\n", a, b, x);
    return 0;
}
