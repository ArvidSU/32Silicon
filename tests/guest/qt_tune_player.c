// sdk: 10.6
// The tune player: a header with its note requests, tunes queued one after the other, their callbacks, status, time
// scale, stopping, and the note channels behind it, all at zero volume.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static UInt32 header[64], tune[64], other[64];
static int calls, plays;
static long last;
static pthread_t caller;
static TuneStatus seen;

static UInt32 word(UInt32 v) { return EndianU32_NtoB(v); }

static void called(const TuneStatus *status, long refCon)
{
    ++calls;
    last = refCon;
    caller = pthread_self();
    if (status) seen = *status;
}

static void played(unsigned long *event, long seed, long refCon) { ++plays; }

static int request(NoteAllocator na, UInt32 *at, int part, long instrument)
{
    int n = sizeof(NoteRequest) / 4 + 2;
    NoteRequest nr;
    memset(&nr, 0, sizeof nr);
    *(short *)&nr.info.polyphony = EndianS16_NtoB(2);
    *(Fixed *)&nr.info.typicalPolyphony = EndianS32_NtoB(0x10000);
    NAStuffToneDescription(na, instrument, &nr.tone);
    at[0] = word(0xf0000000u | part << 16 | n);
    memcpy(at + 1, &nr, sizeof nr);
    at[n - 1] = word(0xc0000000u | kGeneralEventNoteRequest << 16 | n);
    return n;
}

static UInt32 note(int part, int pitch, int volume, int duration)
{
    return word(0x20000000u | part << 24 | (pitch - 32) << 18 | volume << 11 | duration);
}

static UInt32 rest(int duration) { return word(duration); }

static void show(TunePlayer tp, const char *when)
{
    TuneStatus s;
    memset(&s, 0x55, sizeof s);
    long err = TuneGetStatus(tp, &s);
    printf("status %s: %ld %s time %ld count %d spots %d queued %ld\n", when, err,
           s.tune == (unsigned long *)tune ? "tune" : s.tune == (unsigned long *)other ? "other" : s.tune ? "set" : "none", (long)s.time,
           s.queueCount, s.queueSpots, (long)s.queueTime);
}

static void wait_for(TunePlayer tp, int count, int ticks)
{
    for (UInt32 end = TickCount() + ticks; calls < count && TickCount() < end;) {
        TuneTask(tp);
        EventRecord e;
        WaitNextEvent(0, &e, 1, NULL);
    }
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    TunePlayer tp = OpenDefaultComponent(kTunePlayerComponentType, 0);
    printf("player %d\n", tp != NULL);
    if (!tp) return 0;
    NoteAllocator na = TuneGetNoteAllocator(tp);
    printf("allocator before a header %d\n", na != NULL);
    TimeScale scale = -1;
    TimeBase base = NULL;
    printf("volume at first %lx\n", (long)TuneGetVolume(tp));
    printf("scale at first %ld", (long)TuneGetTimeScale(tp, &scale));
    printf(" %ld\n", (long)scale);
    printf("time base %ld", (long)TuneGetTimeBase(tp, &base));
    printf(" %d rate %lx\n", base != NULL, base ? (long)GetTimeBaseRate(base) : -1L);
    show(tp, "at first");
    NoteAllocator own = OpenDefaultComponent(kNoteAllocatorComponentType, 0);
    int n = request(own, header, 0, 1);
    n += request(own, header + n, 1, 41);
    header[n++] = word(0x60000000);
    printf("queue without header %ld\n", (long)TuneQueue(tp, (unsigned long *)tune, 0x10000, 0, 0x7fffffff, 0, NULL, 0));
    TuneStop(tp, 0);
    printf("header %ld\n", (long)TuneSetHeader(tp, (unsigned long *)header));
    printf("header with size %ld\n", (long)TuneSetHeaderWithSize(tp, (unsigned long *)header, n * 4));
    printf("volume %ld", (long)TuneSetVolume(tp, 0));
    printf(" now %lx\n", (long)TuneGetVolume(tp));
    na = TuneGetNoteAllocator(tp);
    printf("allocator %d\n", na != NULL);
    NoteChannel each[4] = {0};
    for (int k = 0; k < 4; ++k) {
        long parts = TuneGetIndexedNoteChannel(tp, k, &each[k]);
        printf("channel %d: %ld %d\n", k, parts, each[k] != 0);
    }
    NoteRequest back;
    memset(&back, 0, sizeof back);
    long e1 = NAGetNoteRequest(own, each[1], &back);
    printf("first channel plays %ld \"%.*s\"\n", e1, back.tone.instrumentName[0], back.tone.instrumentName + 1);
    printf("preroll %ld", (long)TunePreroll(tp));
    printf(" unroll %ld\n", (long)TuneUnroll(tp));
    printf("set scale %ld", (long)TuneSetTimeScale(tp, 1000));
    TuneGetTimeScale(tp, &scale);
    printf(" %ld\n", (long)scale);
    long volume, balance, flags;
    printf("softer %ld balance %ld localization %ld\n", (long)TuneSetSofter(tp, 1), (long)TuneSetBalance(tp, 10), (long)TuneSetSoundLocalization(tp, NULL));
    printf("transpose %ld %ld %ld\n", (long)TuneSetPartTranspose(tp, 0, 256, 0), (long)TuneSetPartTranspose(tp, 1, 0, 0), (long)TuneSetPartTranspose(tp, 9, 0, 0));
    for (int k = 0; k < 3; ++k) {
        volume = balance = flags = -1;
        printf("mix %d: %ld", k, (long)TuneGetPartMix(tp, k, &volume, &balance, &flags));
        printf(" %lx %ld %ld\n", volume, balance, flags);
    }
    printf("set mix %ld", (long)TuneSetPartMix(tp, 1, 0x8000, 64, kTuneMixMute));
    volume = balance = flags = -1;
    printf(" %ld", (long)TuneGetPartMix(tp, 1, &volume, &balance, &flags));
    printf(" %lx %ld %ld\n", volume, balance, flags);

    n = 0;
    tune[n++] = note(0, 60, 80, 100);
    tune[n++] = rest(100);
    tune[n++] = note(1, 64, 80, 100);
    tune[n++] = rest(200);
    tune[n++] = word(0x60000000);
    n = 0;
    other[n++] = note(0, 62, 80, 50);
    other[n++] = rest(150);
    other[n++] = word(0x60000000);
    TuneCallBackUPP done = NewTuneCallBackUPP(called);
    printf("queue %ld\n", (long)TuneQueue(tp, (unsigned long *)tune, 0x10000, 0, 0x7fffffff, 0, done, 7));
    printf("queue another %ld\n", (long)TuneQueue(tp, (unsigned long *)other, 0x10000, 0, 0x7fffffff, 0, done, 8));
    TuneStatus s;
    TuneGetStatus(tp, &s);
    printf("playing %d count %d spots %d\n", s.tune == (unsigned long *)tune, s.queueCount, s.queueSpots);
    for (UInt32 end = TickCount() + 60; !calls && TickCount() < end;) usleep(1000);
    printf("without a task: calls %d on %s thread\n", calls, caller == pthread_self() ? "this" : "another");
    wait_for(tp, 1, 120);
    printf("first over: calls %d refcon %ld\n", calls, last);
    printf("callback saw %s count %d spots %d\n", seen.tune == (unsigned long *)tune ? "tune" : seen.tune == (unsigned long *)other ? "other" : "none",
           seen.queueCount, seen.queueSpots);
    TuneGetStatus(tp, &s);
    printf("playing %s count %d\n", s.tune == (unsigned long *)other ? "other" : "not other", s.queueCount);
    wait_for(tp, 2, 120);
    printf("second over: calls %d refcon %ld\n", calls, last);
    show(tp, "over");
    printf("stop %ld\n", (long)TuneStop(tp, 0));

    calls = 0;
    UInt32 before = TickCount();
    printf("double speed %ld", (long)TuneQueue(tp, (unsigned long *)tune, 0x20000, 0, 0x7fffffff, 0, done, 9));
    wait_for(tp, 1, 200);
    UInt32 took = TickCount() - before;
    printf(" calls %d %s\n", calls, took >= 6 && took < 15 ? "takes half as long" : "takes another time");
    show(tp, "after double speed");
    TuneStop(tp, 0);
    if (took < 6 || took >= 15) fprintf(stderr, "took %lu\n", (unsigned long)took);
    calls = 0;
    printf("part of it %ld", (long)TuneQueue(tp, (unsigned long *)tune, 0x10000, 250, 0x7fffffff, 0, done, 10));
    before = TickCount();
    wait_for(tp, 1, 200);
    took = TickCount() - before;
    printf(" calls %d %s\n", calls, took < 12 ? "starts late" : "starts early");
    show(tp, "after part of it");
    TuneStop(tp, 0);
    calls = 0;
    printf("up to 150 %ld", (long)TuneQueue(tp, (unsigned long *)tune, 0x10000, 0, 150, 0, done, 10));
    before = TickCount();
    wait_for(tp, 1, 200);
    took = TickCount() - before;
    printf(" calls %d %s\n", calls, took < 14 ? "stops early" : "stops late");
    show(tp, "after a stop position");
    calls = 0;
    printf("held %ld", (long)TuneQueue(tp, (unsigned long *)tune, 0, 0, 0x7fffffff, 0, done, 11));
    TuneGetStatus(tp, &s);
    printf(" count %d\n", s.queueCount);
    printf("stop %ld calls %d refcon %ld\n", (long)TuneStop(tp, 0), calls, last);
    show(tp, "stopped");
    calls = 0;
    int queued = 0;
    long err = noErr;
    for (int k = 0; k < 12 && !err; ++k) {
        err = TuneQueue(tp, (unsigned long *)tune, 0x10000, 0, 0x7fffffff, 0, done, 20 + k);
        queued += !err;
    }
    TuneGetStatus(tp, &s);
    printf("queued %d then %ld count %d spots %d time %ld\n", queued, err, s.queueCount, s.queueSpots, (long)s.queueTime);
    printf("stop instantly %ld calls %d refcon %ld\n", (long)TuneStop(tp, kTuneStopInstant), calls, last);
    calls = 0;
    printf("loop %ld\n", (long)TuneQueue(tp, (unsigned long *)other, 0x10000, 0, 0x7fffffff, kTuneLoopUntil, done, 30));
    wait_for(tp, 1, 40);
    TuneGetStatus(tp, &s);
    printf("still playing %d calls %d time %ld\n", s.queueCount, calls, (long)s.queueTime);
    printf("next %ld", (long)TuneQueue(tp, (unsigned long *)tune, 0x10000, 0, 0x7fffffff, 0, done, 31));
    wait_for(tp, 1, 60);
    TuneGetStatus(tp, &s);
    printf(" calls %d refcon %ld playing %s\n", calls, last, s.tune == (unsigned long *)tune ? "tune" : "not tune");
    TuneStop(tp, 0);
    static const long ways[] = {kTuneStartNow, kTuneDontClipNotes, kTuneExcludeEdgeNotes, kTuneQuickStart, kTunePlayDifference, kTunePlayConcurrent, kTuneStartNewMaster};
    for (int k = 0; k < 7; ++k) {
        calls = 0;
        TuneQueue(tp, (unsigned long *)tune, 0x10000, 0, 0x7fffffff, 0, done, 50);
        err = TuneQueue(tp, (unsigned long *)other, 0x10000, 0, 0x7fffffff, ways[k], done, 51);
        TuneGetStatus(tp, &s);
        printf("queued with flag %ld: %ld playing %s count %d calls %d\n", ways[k], err, s.tune == (unsigned long *)other ? "other" : "tune", s.queueCount, calls);
        TuneStop(tp, 0);
    }
    printf("stop and release %ld\n", (long)TuneStop(tp, kTuneStopReleaseChannels));
    each[1] = 0;
    e1 = TuneGetIndexedNoteChannel(tp, 1, &each[1]);
    printf("channel after release %ld %d\n", e1, each[1] != 0);
    printf("instant %ld\n", (long)TuneInstant(tp, (unsigned long *)tune, 0));
    printf("task %ld\n", (long)TuneTask(tp));
    NoteChannel mine[2] = {0, 0};
    memcpy(&back, header + 1, sizeof back);
    NANewNoteChannel(own, &back, &mine[0]);
    NANewNoteChannel(own, &back, &mine[1]);
    NASetNoteChannelVolume(own, mine[0], 0);
    NASetNoteChannelVolume(own, mine[1], 0);
    TunePlayCallBackUPP proc = NewTunePlayCallBackUPP(played);
    printf("set channels %ld", (long)TuneSetNoteChannels(tp, 2, mine, proc, 5));
    TuneSetVolume(tp, 0);
    calls = 0;
    e1 = TuneQueue(tp, (unsigned long *)tune, 0x10000, 0, 0x7fffffff, 0, done, 40);
    wait_for(tp, 1, 120);
    printf(" queue %ld calls %d events seen %d\n", e1, calls, plays);
    printf("close %d\n", CloseComponent(tp));
    CloseComponent(own);
    return 0;
}
