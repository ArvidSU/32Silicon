// sdk: 10.6
// A CAClock that never runs on a device: its properties, tempo maps, SMPTE offsets, play rates and the translation between its time formats.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <string.h>

static const char *tag(UInt32 v)
{
    static char text[4][5];
    static int turn;
    char *t = text[turn++ & 3];
    for (int k = 0; k < 4; ++k) t[k] = (char)(v >> (24 - 8 * k));
    return t;
}
static void property(CAClockRef clock, UInt32 id)
{
    UInt32 size = 99, got[16] = {0};
    Boolean writable = 9;
    OSStatus err = CAClockGetPropertyInfo(clock, id, &size, &writable);
    printf("%s info %d", tag(id), (int)err);
    if (!err) printf(" size %d writable %d", (int)size, writable);
    UInt32 room = sizeof(got);
    err = CAClockGetProperty(clock, id, &room, got);
    printf(" get %d", (int)err);
    if (!err) {
        printf(" size %d", (int)room);
        if (room == 4 && id != kCAClockProperty_Name) printf(" %d", (int)got[0]);
        if (id == kCAClockProperty_TempoMap && room >= sizeof(CATempoMapEntry)) printf(" beats %.2f tempo %.2f", ((CATempoMapEntry *)got)->beats, ((CATempoMapEntry *)got)->tempoBPM);
        if (id == kCAClockProperty_MeterTrack && room >= sizeof(CAMeterTrackEntry)) printf(" beats %.2f meter %d/%d", ((CAMeterTrackEntry *)got)->beats, ((CAMeterTrackEntry *)got)->meterNumer, ((CAMeterTrackEntry *)got)->meterDenom);
        if (room == 8 && (id == kCAClockProperty_SMPTEOffset || id == kCAClockProperty_MTCFreewheelTime)) printf(" %.2f", *(Float64 *)got);
    }
    printf("\n");
}
static void show(const char *label, OSStatus err, const CAClockTime *t)
{
    printf(" %s %d", label, (int)err);
    if (err) return;
    printf(" %s", tag(t->format));
    if (t->format == kCAClockTimeFormat_SMPTETime) printf(" %02d:%02d:%02d:%02d.%d of %d type %d flags %d", t->time.smpte.mHours, t->time.smpte.mMinutes, t->time.smpte.mSeconds, t->time.smpte.mFrames, t->time.smpte.mSubframes, t->time.smpte.mSubframeDivisor, (int)t->time.smpte.mType, (int)t->time.smpte.mFlags);
    else if (t->format != kCAClockTimeFormat_HostTime) printf(" %.4f", t->time.seconds);
}

int main(void)
{
    CAClockRef clock = NULL;
    printf("new %d\n", (int)CAClockNew(0, &clock));
    static const UInt32 ids[] = {kCAClockProperty_InternalTimebase, kCAClockProperty_TimebaseSource, kCAClockProperty_SyncMode, kCAClockProperty_SyncSource, kCAClockProperty_SMPTEFormat, kCAClockProperty_SMPTEOffset,
                                 kCAClockProperty_MIDIClockDestinations, kCAClockProperty_MTCDestinations, kCAClockProperty_MTCFreewheelTime, kCAClockProperty_TempoMap, kCAClockProperty_MeterTrack, kCAClockProperty_SendMIDISPP, 'junk'};
    for (int k = 0; k < 13; ++k) property(clock, ids[k]);
    CFStringRef name = CFSTR("My clock"), got = NULL;
    UInt32 size = 4;
    printf("name %d", (int)CAClockSetProperty(clock, kCAClockProperty_Name, 4, &name));
    OSStatus err = CAClockGetProperty(clock, kCAClockProperty_Name, &size, &got);
    printf(" %d %d\n", (int)err, got && CFEqual(got, name));
    CATempoMapEntry map[] = {{0, 120}, {4, 60}, {8, 240}};
    CAMeterTrackEntry meter[] = {{0, 4, 4}, {8, 3, 4}};
    UInt32 smpte = kSMPTETimeType25, wrong = 77;
    Float64 offset = 3600;
    printf("tempo map %d meter %d format %d offset %d", (int)CAClockSetProperty(clock, kCAClockProperty_TempoMap, sizeof(map), map), (int)CAClockSetProperty(clock, kCAClockProperty_MeterTrack, sizeof(meter), meter),
           (int)CAClockSetProperty(clock, kCAClockProperty_SMPTEFormat, 4, &smpte), (int)CAClockSetProperty(clock, kCAClockProperty_SMPTEOffset, 8, &offset));
    printf(" wrong size %d wrong sync %d unknown %d\n", (int)CAClockSetProperty(clock, kCAClockProperty_SMPTEFormat, 3, &smpte), (int)CAClockSetProperty(clock, kCAClockProperty_SyncMode, 4, &wrong), (int)CAClockSetProperty(clock, 'junk', 4, &wrong));
    for (int k = 4; k < 11; ++k) property(clock, ids[k]);

    static const UInt32 formats[] = {kCAClockTimeFormat_Beats, kCAClockTimeFormat_Seconds, kCAClockTimeFormat_SMPTESeconds, kCAClockTimeFormat_SMPTETime, kCAClockTimeFormat_HostTime, 'junk'};
    static const double beats[] = {0, 2, 4, 6.5, 9, 20};
    CAClockTime in, out;
    for (int k = 0; k < 6; ++k) {
        memset(&in, 0, sizeof(in));
        in.format = kCAClockTimeFormat_Beats, in.time.beats = beats[k];
        printf("beat %.1f:", beats[k]);
        for (int f = 0; f < 6; ++f) {
            memset(&out, 0, sizeof(out));
            err = CAClockTranslateTime(clock, &in, formats[f], &out);
            show(tag(formats[f]), err, &out);
            if (!err && f > 0 && f < 4) {
                CAClockTime back;
                memset(&back, 0, sizeof(back));
                err = CAClockTranslateTime(clock, &out, kCAClockTimeFormat_Beats, &back);
                printf(" back %d %.3f", (int)err, back.time.beats);
            }
        }
        printf("\n");
    }
    UInt64 host[2];
    for (int k = 0; k < 2; ++k) {
        in.format = kCAClockTimeFormat_Seconds, in.time.seconds = 1 + 2 * k;
        CAClockTranslateTime(clock, &in, kCAClockTimeFormat_HostTime, &out);
        host[k] = out.time.hostTime;
    }
    err = CAClockTranslateTime(clock, &out, kCAClockTimeFormat_Seconds, &in);
    printf("two seconds of host time %.3f s, back %d %.3f\n", AudioConvertHostTimeToNanos(host[1] - host[0]) / 1e9, (int)err, in.time.seconds);
    printf("start:");
    memset(&out, 0, sizeof(out));
    err = CAClockGetStartTime(clock, kCAClockTimeFormat_Beats, &out);
    show("beats", err, &out);
    in.format = kCAClockTimeFormat_Beats, in.time.beats = 4;
    printf(" set %d", (int)CAClockSetCurrentTime(clock, &in));
    err = CAClockGetStartTime(clock, kCAClockTimeFormat_Seconds, &out);
    show("start", err, &out);
    err = CAClockGetCurrentTime(clock, kCAClockTimeFormat_Beats, &out);
    printf("\nstopped at 4 beats, now");
    show("current", err, &out);
    printf("\n");
    err = CAClockGetCurrentTime(clock, 'junk', &out);
    printf("a junk format %d\n", (int)err);
    Float64 rate = -1, tempo = -1;
    CAClockTime at;
    memset(&at, 0, sizeof(at));
    err = CAClockGetPlayRate(clock, &rate);
    printf("rate at first %d %.2f\n", (int)err, rate);
    printf("rate set %d", (int)CAClockSetPlayRate(clock, 2));
    err = CAClockGetPlayRate(clock, &rate);
    printf(" now %d %.2f zero %d negative %d\n", (int)err, rate, (int)CAClockSetPlayRate(clock, 0), (int)CAClockSetPlayRate(clock, -1));
    err = CAClockGetCurrentTempo(clock, &tempo, &at);
    printf("tempo %d", (int)err);
    if (!err) printf(" %.2f", tempo);
    printf(" set %d\n", (int)CAClockSetCurrentTempo(clock, 90, NULL));
    printf("arm %d disarm %d\n", (int)CAClockArm(clock), (int)CAClockDisarm(clock));
    static const double seconds[] = {0, 1.5, 59.99, 3661.26};
    static const UInt32 types[] = {kSMPTETimeType24, kSMPTETimeType25, kSMPTETimeType30Drop, kSMPTETimeType30, kSMPTETimeType2997, kSMPTETimeType2997Drop};
    for (int f = 0; f < 6; ++f) {
        CAClockSetProperty(clock, kCAClockProperty_SMPTEFormat, 4, &types[f]);
        for (int k = 0; k < 4; ++k) {
            SMPTETime t;
            memset(&t, 0, sizeof(t));
            err = CAClockSecondsToSMPTETime(clock, seconds[k], 80, &t);
            Float64 back = -1;
            printf(" %d %02d:%02d:%02d:%02d.%d/%d", (int)err, t.mHours, t.mMinutes, t.mSeconds, t.mFrames, t.mSubframes, (int)t.mType);
            err = CAClockSMPTETimeToSeconds(clock, &t, &back);
            printf(" %d %.4f", (int)err, back);
        }
        printf("\n");
    }
    MIDIPacketList none = {0};
    printf("midi %d dispose %d\n", (int)CAClockParseMIDI(clock, &none), (int)CAClockDispose(clock));
    return 0;
}
