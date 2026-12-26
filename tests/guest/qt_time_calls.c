// sdk: 10.6
// Time bases and their callbacks: flags, masters, status, effective rates, converting times, walking, removing,
// adding and executing callbacks, clocks, and threads.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>

static int calls;

static pascal void called(QTCallBack cb, long refcon)
{
    ++calls;
    printf("  called %ld type %d\n", refcon, GetCallBackType(cb));
}

static void run(int ms)
{
    for (int k = 0; k < ms / 5; ++k) {
        MoviesTask(NULL, 0);
        usleep(5000);
    }
}

static void show(const char *what, const TimeRecord *t)
{
    printf("%s %ld:%lu scale %ld base %d", what, (long)t->value.hi, (unsigned long)t->value.lo, (long)t->scale, t->base != NULL);
}

static void *elsewhere(void *arg)
{
    TimeBase tb = arg;
    EnterMoviesOnThread(0);
    Boolean here = 9, any = 9;
    OSErr err = GetTimeBaseThreadAttachState(tb, &here, &any);
    printf("from another thread %d %d %d", err, here, any);
    err = AttachTimeBaseToCurrentThread(tb);
    GetTimeBaseThreadAttachState(tb, &here, &any);
    printf(" attached %d %d %d", err, here, any);
    err = DetachTimeBaseFromCurrentThread(tb);
    GetTimeBaseThreadAttachState(tb, &here, &any);
    printf(" detached %d %d %d\n", err, here, any);
    printf("leave %d again %d\n", ExitMoviesOnThread(), ExitMoviesOnThread());
    return NULL;
}

int main(void)
{
    EnterMovies();
    printf("enter on this thread %d", EnterMoviesOnThread(0));
    printf(" exit %d\n", ExitMoviesOnThread());
    TimeBase tb = NewTimeBase();
    printf("flags %lx", GetTimeBaseFlags(tb));
    SetTimeBaseFlags(tb, loopTimeBase | palindromeLoopTimeBase);
    printf(" %lx", GetTimeBaseFlags(tb));
    SetTimeBaseFlags(tb, 0);
    printf(" %lx\n", GetTimeBaseFlags(tb));
    TimeRecord t = {{0, 0}, 600, NULL}, got;
    t.value.lo = 6000;
    SetTimeBaseStopTime(tb, &t);
    t.value.lo = 600;
    SetTimeBaseStartTime(tb, &t);
    static const long at[] = {0, 600, 1200, 6000, 7000};
    for (int k = 0; k < 5; ++k) {
        SetTimeBaseValue(tb, at[k], 600);
        memset(&got, 0x55, sizeof got);
        got.scale = 600;
        got.base = NULL;
        long status = GetTimeBaseStatus(tb, &got);
        printf("at %ld value %ld status %lx", at[k], (long)GetTimeBaseTime(tb, 600, NULL), status);
        show(" unpinned", &got);
        printf("\n");
    }
    printf("rate %lx effective %lx\n", (long)GetTimeBaseRate(tb), (long)GetTimeBaseEffectiveRate(tb));
    SetTimeBaseRate(tb, 0x8000);
    SetTimeBaseValue(tb, 1200, 600);
    printf("rate %lx effective %lx status %lx", (long)GetTimeBaseRate(tb), (long)GetTimeBaseEffectiveRate(tb), GetTimeBaseStatus(tb, NULL));
    SetTimeBaseValue(tb, 6000, 600);
    printf(" stopped at the end %lx effective %lx\n", GetTimeBaseStatus(tb, NULL), (long)GetTimeBaseEffectiveRate(tb));
    SetTimeBaseRate(tb, 0);

    TimeBase slave = NewTimeBase();
    printf("master %d clock %d", GetTimeBaseMasterTimeBase(slave) != NULL, GetTimeBaseMasterClock(slave) != NULL);
    TimeRecord zero = {{0, 0}, 600, NULL};
    SetTimeBaseValue(tb, 1800, 600);
    SetTimeBaseMasterTimeBase(slave, tb, &zero);
    printf(" set %d clock %d err %d", GetTimeBaseMasterTimeBase(slave) == tb, GetTimeBaseMasterClock(slave) != NULL, GetMoviesError());
    printf(" value %ld\n", (long)GetTimeBaseTime(slave, 600, NULL));
    SetTimeBaseRate(slave, 2 << 16);
    printf("follows %lx effective %lx value %ld", (long)GetTimeBaseRate(slave), (long)GetTimeBaseEffectiveRate(slave), (long)GetTimeBaseTime(slave, 600, NULL));
    SetTimeBaseRate(tb, 1 << 16);
    printf(" master runs: effective %lx", (long)GetTimeBaseEffectiveRate(slave));
    SetTimeBaseRate(tb, 0);
    SetTimeBaseValue(tb, 2400, 600);
    printf(" master moved: %ld\n", (long)GetTimeBaseTime(slave, 600, NULL) / 100);
    TimeRecord from = {{0, 0}, 600, NULL};
    from.value.lo = 300;
    from.base = slave;
    ConvertTime(&from, tb);
    show("converted", &from);
    printf(" to the master %d err %d\n", from.base == tb, GetMoviesError());
    from.value.lo = 1500;
    from.scale = 600;
    from.base = tb;
    ConvertTimeScale(&from, 100);
    show("scaled", &from);
    printf("\n");
    TimeRecord z = {{0, 0}, 600, NULL};
    z.value.lo = 60;
    SetTimeBaseZero(slave, &z);
    printf("zero moved err %d value %ld\n", GetMoviesError(), (long)GetTimeBaseTime(slave, 600, NULL) / 100);
    TimeBase other = NewTimeBase();
    SetTimeBaseValue(other, 500, 600);
    z.value.lo = 200;
    SetTimeBaseMasterTimeBase(other, tb, &z);
    printf("zero with a master %ld", (long)GetTimeBaseTime(other, 600, NULL));
    SetTimeBaseMasterClock(other, GetTimeBaseMasterClock(tb) ? FindNextComponent(NULL, &(ComponentDescription){clockComponentType, systemMicrosecondClock, 0, 0, 0}) : NULL, &z);
    printf(" with a clock %ld\n", (long)GetTimeBaseTime(other, 600, NULL));
    from.value.lo = 700;
    from.scale = 600;
    from.base = NULL;
    ConvertTime(&from, tb);
    show("without a base", &from);
    from.value.lo = 700;
    from.scale = 600;
    from.base = tb;
    ConvertTime(&from, tb);
    show(" to itself", &from);
    printf("\n");
    DisposeTimeBase(other);
    Component clock = FindNextComponent(NULL, &(ComponentDescription){clockComponentType, systemMicrosecondClock, 0, 0, 0});
    SetTimeBaseMasterClock(slave, clock, NULL);
    printf("clock %d master %d err %d\n", GetTimeBaseMasterClock(slave) != NULL, GetTimeBaseMasterTimeBase(slave) != NULL, GetMoviesError());
    DisposeTimeBase(slave);

    QTCallBackUPP upp = NewQTCallBackUPP(called);
    printf("first %d", GetFirstCallBack(tb) != NULL);
    QTCallBack a = NewCallBack(tb, callBackAtTime), b = NewCallBack(tb, callBackAtRate), c = NewCallBack(tb, callBackAtTimeJump);
    printf(" before arming %d", GetFirstCallBack(tb) != NULL);
    printf(" arm %d %d %d\n", CallMeWhen(a, upp, 1, triggerTimeFwd, 3000, 600), CallMeWhen(b, upp, 2, triggerRateChange, 0, 0), CallMeWhen(c, upp, 3, 0, 0, 0));
    int count = 0, seen = 0;
    for (QTCallBack k = GetFirstCallBack(tb); k && count < 10; k = GetNextCallBack(k)) {
        ++count;
        seen += GetCallBackType(k) == callBackAtTime ? 1 : GetCallBackType(k) == callBackAtRate ? 10 : 100;
    }
    printf("walk %d seen %d err %d time base %d\n", count, seen, GetMoviesError(), GetCallBackTimeBase(a) == tb);
    printf("execute\n");
    ExecuteCallBack(a);
    ExecuteCallBack(b);
    run(30);
    printf("calls %d\n", calls);
    count = 0;
    for (QTCallBack k = GetFirstCallBack(tb); k && count < 10; k = GetNextCallBack(k)) ++count;
    printf("left %d\n", count);
    printf("cancel then remove\n");
    CancelCallBack(a);
    printf("remove %d", RemoveCallBackFromTimeBase(a));
    printf(" again %d", RemoveCallBackFromTimeBase(a));
    printf(" add %d", AddCallBackToTimeBase(a));
    printf(" again %d\n", AddCallBackToTimeBase(a));
    calls = 0;
    printf("rate change\n");
    CallMeWhen(b, upp, 4, triggerRateChange, 0, 0);
    SetTimeBaseRate(tb, 1 << 16);
    run(30);
    SetTimeBaseRate(tb, 0);
    printf("calls %d\njump\n", calls);
    calls = 0;
    CallMeWhen(c, upp, 5, 0, 0, 0);
    SetTimeBaseValue(tb, 5000, 600);
    run(30);
    printf("calls %d\n", calls);
    DisposeCallBack(a);
    DisposeCallBack(b);
    DisposeCallBack(c);
    printf("disposed, first %d\n", GetFirstCallBack(tb) != NULL);
    DisposeQTCallBackUPP(upp);

    Boolean here = 9, any = 9;
    OSErr err = GetTimeBaseThreadAttachState(tb, &here, &any);
    printf("attached %d %d %d again %d", err, here, any, AttachTimeBaseToCurrentThread(tb));
    err = DetachTimeBaseFromCurrentThread(tb);
    GetTimeBaseThreadAttachState(tb, &here, &any);
    printf(" detached %d %d %d again %d\n", err, here, any, DetachTimeBaseFromCurrentThread(tb));
    pthread_t thread;
    pthread_create(&thread, NULL, elsewhere, tb);
    pthread_join(thread, NULL);
    printf("back %d\n", AttachTimeBaseToCurrentThread(tb));

    ComponentInstance ci = OpenComponent(clock);
    TimeRecord now = {{0, 0}, 0, NULL}, later = {{0, 0}, 0, NULL};
    err = ClockGetTime(ci, &now);
    usleep(20000);
    ClockGetTime(ci, &later);
    printf("clock time %d scale %ld passed %d\n", err, (long)now.scale, later.value.lo - now.value.lo > 15000 && later.value.lo - now.value.lo < 2000000);
    Fixed rate = -1;
    ComponentResult r = ClockGetRate(ci, &rate);
    printf("clock rate %ld %lx\n", (long)r, (long)rate);
    printf("clock tells: base %ld\n", (long)ClockSetTimeBase(ci, tb));
    CloseComponent(ci);
    DisposeTimeBase(tb);
    return 0;
}
