#include <stdio.h>
#include <unistd.h>
#include "qt_decls.h"

static long low(const TimeRecord *t) { return (long)t->value.lo; }

static TimeRecord at(long value, long scale)
{
    TimeRecord t;
    t.value.hi = 0;
    t.value.lo = (UInt32)value;
    t.scale = scale;
    t.base = NULL;
    return t;
}

int main(void)
{
    SInt32 version = 0;
    OSErr err = Gestalt(gestaltQuickTime, &version);
    printf("gestalt %d version %08lx\n", err, (unsigned long)version);
    printf("enter %d\n", EnterMovies());

    TimeRecord t = at(600, 600);
    ConvertTimeScale(&t, 44100);
    printf("convert %ld scale %ld\n", low(&t), (long)t.scale);
    TimeRecord a = at(100, 600), b = at(1, 10);
    AddTime(&a, &b);
    printf("add %ld scale %ld\n", low(&a), (long)a.scale);
    TimeRecord c = at(30, 600);
    SubtractTime(&a, &c);
    printf("subtract %ld\n", low(&a));

    TimeBase tb = NewTimeBase();
    printf("time base %d, rate %lx\n", tb != NULL, (unsigned long)GetTimeBaseRate(tb));
    TimeRecord start = at(1200, 600);
    SetTimeBaseTime(tb, &start);
    TimeRecord now;
    printf("time %ld in 600\n", (long)GetTimeBaseTime(tb, 600, &now));
    printf("time %ld in 1000\n", (long)GetTimeBaseTime(tb, 1000, &now));
    SetTimeBaseValue(tb, 30, 10);
    printf("value %ld in 600\n", (long)GetTimeBaseTime(tb, 600, &now));

    SetTimeBaseRate(tb, 0x10000);
    TimeValue before = GetTimeBaseTime(tb, 1000, &now);
    usleep(300000);
    TimeValue after = GetTimeBaseTime(tb, 1000, &now);
    long elapsed = (long)(after - before);
    printf("running advanced %d\n", elapsed >= 200 && elapsed <= 1500);
    SetTimeBaseRate(tb, 0);
    TimeValue stopped = GetTimeBaseTime(tb, 1000, &now);
    usleep(100000);
    printf("stopped holds %d\n", GetTimeBaseTime(tb, 1000, &now) == stopped);
    SetTimeBaseRate(tb, 0x20000);
    before = GetTimeBaseTime(tb, 1000, &now);
    usleep(300000);
    after = GetTimeBaseTime(tb, 1000, &now);
    elapsed = (long)(after - before);
    printf("double rate advanced %d\n", elapsed >= 450 && elapsed <= 3000);
    DisposeTimeBase(tb);

    ComponentInstance clock = OpenDefaultComponent(clockComponentType, systemMicrosecondClock);
    TimeRecord c1, c2;
    printf("clock %d get %ld\n", clock != NULL, (long)ClockGetTime(clock, &c1));
    usleep(50000);
    ClockGetTime(clock, &c2);
    printf("clock scale %ld, advances %d\n", (long)c1.scale,
           (c2.value.hi > c1.value.hi) || (c2.value.hi == c1.value.hi && c2.value.lo > c1.value.lo));
    CloseComponent(clock);
    ExitMovies();
    return 0;
}
