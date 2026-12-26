// sdk: 10.6
// Time base callbacks: what CallMeWhen accepts, when each kind of callback is called while the time base
// stands still, runs, jumps, reaches its ends and loops, and callbacks at interrupt time. Expected results are
// those of Mac OS X 10.7.5.
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>

static TimeBase base;
static QTCallBackUPP upp;
static volatile int hits, on_main;
static volatile long last;
static int again, again_flags;

static pascal void called(QTCallBack callback, long refcon)
{
    ++hits;
    on_main = pthread_main_np();
    last = refcon;
    if (again <= 0) return;
    --again;
    if (again_flags) CallMeWhen(callback, upp, refcon, again_flags, 0, 0);
    else CallMeWhen(callback, upp, refcon + 1, triggerTimeFwd, GetTimeBaseTime(base, 600, NULL), 600);
}

static int wait_for(int milliseconds)
{
    double end = CFAbsoluteTimeGetCurrent() + milliseconds / 1000.0;
    hits = 0;
    do {
        MoviesTask(NULL, 0);
        usleep(1000);
    } while (CFAbsoluteTimeGetCurrent() < end);
    return hits;
}

static void bounds(long start, long stop)
{
    TimeRecord a = {{0}, 600, 0}, z = {{0}, 600, 0};
    a.value.lo = start;
    z.value.lo = stop;
    SetTimeBaseStartTime(base, &a);
    SetTimeBaseStopTime(base, &z);
}

static void stop_at(long value)
{
    SetTimeBaseRate(base, 0);
    SetTimeBaseValue(base, value, 600);
}

static void creation(void)
{
    short types[] = {callBackAtTime, callBackAtRate, callBackAtTimeJump, callBackAtExtremes, callBackAtTimeBaseDisposed,
                     0, 6, 77, 0x101, (short)(callBackAtTime | callBackAtInterrupt), callBackAtTime | callBackAtDeferredTask};
    for (size_t k = 0; k < sizeof(types) / sizeof(types[0]); ++k) {
        QTCallBack callback = NewCallBack(base, types[k]);
        printf("type %x: ", (unsigned short)types[k]);
        if (callback)
            printf("type %x same base %d\n", (unsigned short)GetCallBackType(callback), GetCallBackTimeBase(callback) == base);
        else printf("none, err %d\n", GetMoviesError());
        if (callback) DisposeCallBack(callback);
    }
}

static void at_time(void)
{
    QTCallBack t = NewCallBack(base, callBackAtTime);
    printf("no proc %ld", (long)CallMeWhen(t, NULL, 0, triggerTimeFwd, 100, 600));
    printf(" no process %ld\n", (long)CallMeWhen(NULL, upp, 0, triggerTimeFwd, 100, 600));

    bounds(0, 6000);
    stop_at(0);
    printf("ahead %ld", (long)CallMeWhen(t, upp, 7, triggerTimeFwd, 100, 600));
    printf(" twice %ld:", (long)CallMeWhen(t, upp, 8, triggerTimeFwd, 100, 600));
    printf(" stopped %d", wait_for(30));
    SetTimeBaseValue(base, 200, 600);
    printf(" moved past %d", wait_for(30));
    SetTimeBaseValue(base, 50, 600);
    printf(" moved back %d", wait_for(30));
    SetTimeBaseRate(base, 0x10000);
    printf(" running %d", wait_for(200));
    printf(" refcon %ld", last);
    printf(" once %d\n", wait_for(50));

    stop_at(300);
    CallMeWhen(t, upp, 9, triggerTimeFwd, 100, 600);
    printf("behind: stopped %d", wait_for(30));
    SetTimeBaseRate(base, 0x10000);
    printf(" running %d\n", wait_for(30));

    static const struct {
        long from, to, rate, flags;
    } runs[] = {{300, 250, -0x10000, triggerTimeBwd},    {300, 250, -0x10000, triggerTimeFwd},
                {300, 250, -0x10000, triggerTimeEither}, {200, 250, 0x10000, triggerTimeBwd},
                {200, 250, 0x10000, triggerTimeEither},  {200, 250, 0x20000, triggerTimeFwd},
                {200, 250, -0x10000, triggerTimeBwd},    {200, 250, 0x10000, 0}};
    for (size_t k = 0; k < sizeof(runs) / sizeof(runs[0]); ++k) {
        stop_at(runs[k].from);
        CallMeWhen(t, upp, 1, runs[k].flags, runs[k].to, 600);
        SetTimeBaseRate(base, runs[k].rate);
        printf("from %ld to %ld at %ld, flags %ld: %d\n", runs[k].from, runs[k].to, runs[k].rate / 0x10000, runs[k].flags,
               wait_for(200));
        CancelCallBack(t);
    }

    stop_at(0);
    CallMeWhen(t, upp, 1, triggerTimeFwd, 60, 600);
    CancelCallBack(t);
    SetTimeBaseRate(base, 0x10000);
    printf("cancelled %d\n", wait_for(200));

    stop_at(0);
    again = 3;
    CallMeWhen(t, upp, 1, triggerTimeFwd, 30, 600);
    SetTimeBaseRate(base, 0x10000);
    printf("asked again when called %d", wait_for(200));
    printf(" refcon %ld\n", last);

    bounds(0, 300);
    stop_at(250);
    CallMeWhen(t, upp, 1, triggerTimeFwd, 400, 600);
    SetTimeBaseRate(base, 0x10000);
    printf("past the stop time: soon %d", wait_for(120));
    printf(" later %d\n", wait_for(300));
    DisposeCallBack(t);
}

static void at_rate(void)
{
    QTCallBack r = NewCallBack(base, callBackAtRate);
    static const struct {
        const char *name;
        long flags;
    } triggers[] = {{"change", triggerRateChange}, {"less", triggerRateLT},           {"greater", triggerRateGT},
                    {"equal", triggerRateEqual},   {"less or equal", triggerRateLTE}, {"greater or equal", triggerRateGTE},
                    {"not equal", triggerRateNotEqual}};
    bounds(0, 6000);
    for (size_t k = 0; k < sizeof(triggers) / sizeof(triggers[0]); ++k) {
        printf("rate %s 1.0:", triggers[k].name);
        for (long rate = 0; rate <= 0x20000; rate += 0x8000) {
            stop_at(100);
            if (!rate) SetTimeBaseRate(base, 0x4000);
            CallMeWhen(r, upp, 1, triggers[k].flags, 0x10000, 0);
            int before = wait_for(5);
            SetTimeBaseRate(base, rate);
            printf(" %d", before * 10 + wait_for(5));
            CancelCallBack(r);
        }
        printf("\n");
    }
    CallMeWhen(r, upp, 1, triggerRateChange, 0, 0);
    SetTimeBaseRate(base, GetTimeBaseRate(base));
    printf("same rate %d\n", wait_for(5));
    DisposeCallBack(r);
}

static void at_jumps_and_ends(void)
{
    QTCallBack j = NewCallBack(base, callBackAtTimeJump), e = NewCallBack(base, callBackAtExtremes);
    bounds(0, 300);
    stop_at(100);
    CallMeWhen(j, upp, 1, 0, 0, 0);
    SetTimeBaseValue(base, 100, 600);
    printf("jump to the same time %d", wait_for(5));
    SetTimeBaseValue(base, 5, 600);
    printf(" once %d\n", wait_for(5));

    static const struct {
        long from, rate, flags;
    } runs[] = {{250, 0x10000, triggerAtStop}, {250, 0x10000, triggerAtStart}, {50, -0x10000, triggerAtStart},
                {50, -0x10000, triggerAtStop}, {300, 0, triggerAtStop},        {300, 0x10000, triggerAtStop},
                {0, 0x10000, triggerAtStart},  {250, 0x10000, 0},              {250, 0x10000, triggerAtStart | triggerAtStop}};
    for (size_t k = 0; k < sizeof(runs) / sizeof(runs[0]); ++k) {
        stop_at(runs[k].from);
        CallMeWhen(e, upp, 1, runs[k].flags, 0, 0);
        SetTimeBaseRate(base, runs[k].rate);
        printf("ends from %ld at %ld, flags %ld: %d", runs[k].from, runs[k].rate / 0x10000, runs[k].flags, wait_for(150));
        printf(", rate %ld time %ld\n", (long)GetTimeBaseRate(base) / 0x10000,
               runs[k].from == 0 ? 0 : (long)GetTimeBaseTime(base, 600, NULL));
        CancelCallBack(e);
    }

    stop_at(100);
    CallMeWhen(e, upp, 1, triggerAtStop, 0, 0);
    SetTimeBaseValue(base, 300, 600);
    printf("moved to the stop %d\n", wait_for(20));
    CancelCallBack(e);

    QTCallBack t = NewCallBack(base, callBackAtTime);
    bounds(0, 120);
    SetTimeBaseFlags(base, loopTimeBase);
    stop_at(60);
    CallMeWhen(t, upp, 1, triggerTimeFwd, 100, 600);
    CallMeWhen(j, upp, 1, 0, 0, 0);
    SetTimeBaseRate(base, 0x10000);
    printf("looping: time %d", wait_for(90));
    printf(" jump %d", wait_for(300));
    CancelCallBack(j);
    stop_at(60);
    CallMeWhen(t, upp, 1, triggerTimeFwd, 40, 600);
    SetTimeBaseRate(base, 0x10000);
    printf(" already past %d\n", wait_for(50));
    stop_at(90);
    SetTimeBaseFlags(base, loopTimeBase | palindromeLoopTimeBase);
    SetTimeBaseRate(base, 0x10000);
    wait_for(150);
    GetTimeBaseTime(base, 600, NULL);
    printf("palindrome: rate %ld", (long)GetTimeBaseRate(base) / 0x10000);
    wait_for(200);
    GetTimeBaseTime(base, 600, NULL);
    printf(" then %ld\n", (long)GetTimeBaseRate(base) / 0x10000);
    SetTimeBaseFlags(base, 0);
    SetTimeBaseRate(base, 0);
    DisposeCallBack(t);
    DisposeCallBack(e);
    DisposeCallBack(j);
}

static int sleep_for(int milliseconds)
{
    double end = CFAbsoluteTimeGetCurrent() + milliseconds / 1000.0;
    while (CFAbsoluteTimeGetCurrent() < end) usleep(1000);
    return hits;
}

static void at_interrupt(void)
{
    QTCallBack t = NewCallBack(base, (short)(callBackAtTime | callBackAtInterrupt));
    QTCallBack r = NewCallBack(base, (short)(callBackAtRate | callBackAtInterrupt));
    QTCallBack j = NewCallBack(base, (short)(callBackAtTimeJump | callBackAtInterrupt));
    QTCallBack plain = NewCallBack(base, callBackAtTime);
    bounds(0, 6000);
    stop_at(0);
    again = 0;
    hits = 0;
    CallMeWhen(plain, upp, 1, triggerTimeFwd, 30, 600);
    SetTimeBaseRate(base, 0x10000);
    printf("without MoviesTask: plain %d", sleep_for(150));
    CancelCallBack(plain);
    CallMeWhen(t, upp, 1, triggerTimeFwd, GetTimeBaseTime(base, 600, NULL) + 30, 600);
    int early = hits;
    printf(" interrupt %d %d", early, sleep_for(150));
    printf(" on the main thread %d\n", on_main);
    hits = 0;
    CallMeWhen(r, upp, 1, triggerRateChange, 0, 0);
    SetTimeBaseRate(base, 0);
    printf("at interrupt: rate change at once %d on the main thread %d\n", hits, on_main);
    hits = 0;
    CallMeWhen(j, upp, 1, 0, 0, 0);
    SetTimeBaseValue(base, 0, 600);
    printf("at interrupt: jump at once %d on the main thread %d\n", hits, on_main);
    DisposeCallBack(t);
    DisposeCallBack(r);
    DisposeCallBack(j);
    DisposeCallBack(plain);
}

int main(void)
{
    EnterMovies();
    upp = NewQTCallBackUPP(called);
    base = NewTimeBase();
    creation();
    at_time();
    at_rate();
    at_jumps_and_ends();
    at_interrupt();
    DisposeTimeBase(base);
    DisposeQTCallBackUPP(upp);
    ExitMovies();
    return 0;
}
