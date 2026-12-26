// sdk: 10.6
// What media handlers do for a program that calls them directly: time code arithmetic and samples, text samples and
// their search, the picture and sound settings of video and sound handlers.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static Handle memory(void)
{
    Handle h = NewHandleClear(sizeof(Handle));
    *(Handle *)*h = NewHandle(0);
    return h;
}

static const char *str(CFStringRef s)
{
    static char b[64];
    b[0] = 0;
    if (!s) return "none";
    CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    CFRelease(s);
    return b;
}

static void arithmetic(MediaHandler mh, const char *what, long flags, TimeScale scale, TimeValue duration, int frames)
{
    TimeCodeDef def = {flags, scale, duration, frames, 0};
    static const long numbers[] = {0, 1, 1799, 1800, 17982, 107892, 2589408, -5};
    printf("%s\n", what);
    for (int k = 0; k < (flags & tcNegTimesOK ? 8 : 7); ++k) {
        TimeCodeRecord rec = {{0}};
        Str255 text = "\0";
        long back = 99;
        SInt64 big = numbers[k], again = 99;
        SMPTETime smpte;
        CFStringRef s = NULL;
        memset(&smpte, 0, sizeof smpte);
        long e1 = TCFrameNumberToTimeCode(mh, numbers[k], &def, &rec);
        long e2 = TCTimeCodeToString(mh, &def, &rec, text);
        long e3 = TCTimeCodeToFrameNumber(mh, &def, &rec, &back);
        printf("  %ld: %ld %d:%d:%d:%d %ld %.*s %ld %ld", numbers[k], e1, rec.t.hours, rec.t.minutes, rec.t.seconds, rec.t.frames, e2, text[0], text + 1, e3, back);
        e1 = TCFrameNumberToTimeCodeTime(mh, &big, &def, &smpte);
        e2 = TCTimeCodeTimeToString(mh, &def, &smpte, &s);
        e3 = TCTimeCodeTimeToFrameNumber(mh, &def, &smpte, &again);
        printf(" smpte %ld %d:%d:%d:%d type %lu flags %lx %ld %s %ld %lld\n", e1, smpte.mHours, smpte.mMinutes, smpte.mSeconds, smpte.mFrames, (unsigned long)smpte.mType,
               (unsigned long)smpte.mFlags, e2, str(s), e3, again);
    }
}

static void time_codes(void)
{
    Movie m = NewMovie(0);
    SetMovieTimeScale(m, 600);
    Track t = NewMovieTrack(m, 100 << 16, 20 << 16, 0);
    Media media = NewTrackMedia(t, TimeCodeMediaType, 600, memory(), HandleDataHandlerSubType);
    MediaHandler mh = GetMediaHandler(media);
    arithmetic(mh, "25 frames", tc24HourMax, 600, 24, 25);
    arithmetic(mh, "drop frame", tcDropFrame | tc24HourMax, 30000, 1001, 30);
    arithmetic(mh, "30 frames, negative times", tcNegTimesOK, 2997, 100, 30);
    TimeCodeDef counter = {tcCounter, 600, 24, 10, 0};
    TimeCodeRecord rec = {{0}};
    Str255 text = "\0";
    long back = 99;
    long e1 = TCFrameNumberToTimeCode(mh, 105, &counter, &rec), e2 = TCTimeCodeToString(mh, &counter, &rec, text), e3 = TCTimeCodeToFrameNumber(mh, &counter, &rec, &back);
    printf("counter %ld %lu %ld %.*s %ld %ld\n", e1, (unsigned long)rec.c.counter, e2, text[0], text + 1, e3, back);
    TimeCode64Counter big = {0};
    SInt64 n = 105, again = 99;
    CFStringRef s = NULL;
    e1 = TCFrameNumberToTimeCodeCounter(mh, &n, &counter, &big);
    e2 = TCTimeCodeCounterToString(mh, &counter, &big, &s);
    e3 = TCTimeCodeCounterToFrameNumber(mh, &counter, &big, &again);
    printf("counter 64 %ld %ld %s %ld %lld\n", e1, e2, str(s), e3, again);

    long flags = 99;
    e1 = TCGetTimeCodeFlags(mh, &flags);
    printf("flags %ld %ld", e1, flags);
    e1 = TCSetTimeCodeFlags(mh, tcdfShowTimeCode, tcdfShowTimeCode);
    TCGetTimeCodeFlags(mh, &flags);
    printf(" set %ld %ld\n", e1, flags);
    TCTextOptions o;
    memset(&o, 0x55, sizeof o);
    e1 = TCGetDisplayOptions(mh, &o);
    printf("display options %ld face %d size %d colours %x %x", e1, o.txFace, o.txSize, o.foreColor.red, o.backColor.red);
    o.txSize = 18;
    o.foreColor.red = 0x1234;
    e1 = TCSetDisplayOptions(mh, &o);
    memset(&o, 0, sizeof o);
    TCGetDisplayOptions(mh, &o);
    printf(" set %ld %d %x\n", e1, o.txSize, o.foreColor.red);

    TimeCodeDescriptionHandle d = (TimeCodeDescriptionHandle)NewHandleClear(sizeof(TimeCodeDescription));
    TimeCodeDef def = {tc24HourMax, 600, 24, 25, 0};
    (*d)->descSize = sizeof(TimeCodeDescription);
    (*d)->dataFormat = TimeCodeMediaType;
    (*d)->timeCodeDef = def;
    UserData ud = NULL, got = NULL;
    NewUserData(&ud);
    Handle name = NewHandle(5);
    memcpy(*name, "Reel1", 5);
    AddUserDataText(ud, name, TCSourceRefNameType, 1, langEnglish);
    e1 = TCSetSourceRef(mh, d, ud);
    e2 = TCGetSourceRef(mh, d, &got);
    Handle found = NewHandle(0);
    e3 = got ? GetUserDataText(got, found, TCSourceRefNameType, 1, langEnglish) : 99;
    printf("source %ld %ld %ld %.*s\n", e1, e2, e3, (int)GetHandleSize(found), *found);
    Handle sample = NewHandle(4);
    *(long *)*sample = EndianS32_NtoB(90000);
    BeginMediaEdits(media);
    OSErr err = AddMediaSample(media, sample, 0, 4, 2400, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(t, 0, 0, 2400, fixed1);
    printf("sample %d", err);
    TimeCodeDef found_def = {0};
    long frame = 99;
    memset(&rec, 0, sizeof rec);
    got = NULL;
    e1 = TCGetTimeCodeAtTime(mh, 240, &frame, &found_def, &rec, &got);
    printf(" at 240 %ld frame %ld %d:%d:%d:%d scale %ld frames %d source %d", e1, frame, rec.t.hours, rec.t.minutes, rec.t.seconds, rec.t.frames, found_def.fTimeScale, found_def.numFrames, got != NULL);
    TimeValue64 at = 480;
    n = 99;
    e1 = TCGetFrameAndTimeCodeDefAtTime(mh, &at, &n, &found_def);
    printf(" at 480 %ld\n", e1);
    SetMovieTimeValue(m, 1200);
    MoviesTask(m, 0);
    frame = 99;
    e1 = TCGetCurrentTimeCode(mh, &frame, &found_def, &rec, NULL);
    n = 99;
    e2 = TCGetCurrentFrameAndTimeCodeDef(mh, &n, &found_def);
    printf("now %ld %ld %d:%d:%d:%d and %ld\n", e1, frame, rec.t.hours, rec.t.minutes, rec.t.seconds, rec.t.frames, e2);
    DisposeMovie(m);
}

static pascal OSErr shown(Handle text, Movie movie, short *display, long refcon)
{
    const UInt8 *b = (const UInt8 *)*text;
    printf("  shown \"%.*s\" flag %d refcon %ld\n", b[0] << 8 | b[1], b + 2, *display, refcon);
    return noErr;
}

static void texts(void)
{
    Movie m = NewMovie(0);
    SetMovieTimeScale(m, 600);
    Track t = NewMovieTrack(m, 200 << 16, 40 << 16, 0);
    Media media = NewTrackMedia(t, TextMediaType, 600, memory(), HandleDataHandlerSubType);
    MediaHandler mh = GetMediaHandler(media);
    static const char *lines[] = {"The quick brown fox", "jumps over", "the lazy dog"};
    Rect box = {0, 0, 40, 200};
    RGBColor black = {0, 0, 0}, white = {0xffff, 0xffff, 0xffff}, blue = {0, 0, 0xffff};
    BeginMediaEdits(media);
    for (int k = 0; k < 3; ++k) {
        TimeValue at = 99;
        long err = TextMediaAddTextSample(mh, (Ptr)lines[k], strlen(lines[k]), 0, 12, bold, &black, &white, teCenter, &box, dfClipToTextBox, 0, k == 1 ? 6 : 0, k == 1 ? 10 : 0, &blue, 300, &at);
        printf("text %d %ld at %ld\n", k, err, at);
    }
    TimeValue at = 99;
    long err = TextMediaAddHiliteSample(mh, 1, 4, &blue, 100, &at);
    printf("highlight %ld at %ld\n", err, at);
    EndMediaEdits(media);
    InsertMediaIntoTrack(t, 0, 0, GetMediaDuration(media), fixed1);
    printf("samples %ld duration %ld descriptions %ld\n", GetMediaSampleCount(media), GetMediaDuration(media), GetMediaSampleDescriptionCount(media));
    for (int k = 0; k < 4; ++k) {
        Handle h = NewHandle(0);
        TextDescriptionHandle d = (TextDescriptionHandle)NewHandle(0);
        long size = 0, index = 0, count = 0;
        TimeValue start = 0, length = 0;
        short flags = 0;
        err = GetMediaSample(media, h, 0, &size, k * 300 + 1, &start, &length, (SampleDescriptionHandle)d, &index, 1, &count, &flags);
        const UInt8 *b = (const UInt8 *)*h;
        int n = size >= 2 ? b[0] << 8 | b[1] : -1;
        printf("  sample %ld at %ld+%ld length %d \"%.*s\" extra", err, start, length, n, n > 0 ? n : 0, n > 0 ? (const char *)b + 2 : "");
        for (int at = n + 2; n > 0 && at + 8 <= size;) {
            long s = b[at] << 24 | b[at + 1] << 16 | b[at + 2] << 8 | b[at + 3];
            printf(" %.4s %ld", b + at + 4, s);
            if (s < 8) break;
            at += s;
        }
        if (GetHandleSize((Handle)d) >= (Size)sizeof(TextDescription))
            printf(" flags %lx just %ld box %d,%d,%d,%d face %d size %d", (*d)->displayFlags, (*d)->textJustification, (*d)->defaultTextBox.top, (*d)->defaultTextBox.left,
                   (*d)->defaultTextBox.bottom, (*d)->defaultTextBox.right, (*d)->defaultStyle.scrpFace, (*d)->defaultStyle.scrpSize);
        printf("\n");
        DisposeHandle(h);
        DisposeHandle((Handle)d);
    }
    TimeValue found = 99, length = 99;
    long offset = 99;
    err = TextMediaFindNextText(mh, (Ptr)"LAZY", 4, findTextEdgeOK, 0, &found, &length, &offset);
    printf("find %ld at %ld+%ld offset %ld\n", err, found, length, offset);
    printf("highlight %ld", (long)TextMediaHiliteTextSample(mh, 0, 0, 3, &blue));
    printf(" procedure %ld\n", (long)TextMediaSetTextProc(mh, (TextMediaUPP)shown, 21));
    GWorldPtr gw = NULL;
    Rect r = {0, 0, 40, 200};
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    SetMovieGWorld(m, gw, NULL);
    SetMovieActive(m, true);
    for (int k = 0; k < 4; ++k) {
        SetMovieTimeValue(m, k == 3 ? 10 : k * 300 + 50);
        MoviesTask(m, 0);
        MoviesTask(m, 0);
    }
    DisposeMovie(m);
}

static void settings(OSType type, const char *what)
{
    Movie m = NewMovie(0);
    Track t = NewMovieTrack(m, type == VideoMediaType ? 32 << 16 : 0, type == VideoMediaType ? 16 << 16 : 0, kFullVolume);
    Media media = NewTrackMedia(t, type, 600, memory(), HandleDataHandlerSubType);
    MediaHandler mh = GetMediaHandler(media);
    printf("==== %s\n", what);
    Str255 name = "\0";
    long language = 99;
    long err = MediaGetName(mh, name, 0, &language);
    printf("name %ld %d", err, name[0] > 0);
    Boolean yes = 9;
    err = MediaGetTrackOpaque(mh, &yes);
    printf(" opaque %ld %d", err, yes);
    TimeValue next = 99;
    err = MediaGetNextBoundsChange(mh, &next);
    printf(" next bounds %ld %ld", err, next);
    long state = 99;
    err = MediaGetMediaLoadState(mh, &state);
    printf(" load state %ld %ld\n", err, state);
    static const long params[] = {kMediaVideoParamBrightness, kMediaVideoParamContrast, kMediaVideoParamHue, kMediaVideoParamSharpness, kMediaVideoParamSaturation, kMediaVideoParamBlackLevel, kMediaVideoParamWhiteLevel};
    printf("video parameters");
    for (int k = 0; k < 7; ++k) {
        unsigned short v = 99, w = 0x4000, x = 99;
        long e1 = MediaGetVideoParam(mh, params[k], &v), e2 = MediaSetVideoParam(mh, params[k], &w);
        MediaGetVideoParam(mh, params[k], &x);
        printf(" %ld %x %ld %x", e1, v, e2, x);
    }
    short a = 99, b = 99;
    err = MediaSetSoundBalance(mh, -64);
    long e2 = MediaGetSoundBalance(mh, &a);
    printf("\nbalance %ld %ld %d", err, e2, a);
    a = 99;
    err = MediaGetEffectiveSoundBalance(mh, &a);
    printf(" effective %ld %d", err, a);
    a = 99;
    err = MediaGetEffectiveVolume(mh, &a);
    printf(" volume %ld %d", err, a);
    a = 99;
    err = MediaGetSoundBassAndTreble(mh, &a, &b);
    printf(" bass and treble %ld %d %d", err, a, b);
    err = MediaSetSoundBassAndTreble(mh, 50, -50);
    MediaGetSoundBassAndTreble(mh, &a, &b);
    printf(" set %ld %d %d\n", err, a, b);
    yes = 9;
    err = MediaGetSoundLevelMeteringEnabled(mh, &yes);
    printf("metering %ld %d", err, yes);
    err = MediaSetSoundLevelMeteringEnabled(mh, true);
    MediaGetSoundLevelMeteringEnabled(mh, &yes);
    printf(" set %ld %d", err, yes);
    LevelMeterInfo info = {9, 9, 9};
    err = MediaGetSoundLevelMeterInfo(mh, &info);
    printf(" info %ld\n", err);
    UInt32 flags = 99;
    err = MediaGetChunkManagementFlags(mh, &flags);
    printf("chunk flags %ld", err);
    Size room = 99;
    err = MediaGetPurgeableChunkMemoryAllowance(mh, &room);
    printf(" allowance %ld", err);
    CodecComponentHandle codecs = NULL;
    err = MediaGetUserPreferredCodecs(mh, &codecs);
    printf(" preferred codecs %ld %d", err, codecs != NULL);
    printf(" none %ld", (long)MediaSetUserPreferredCodecs(mh, NULL));
    unsigned long stalls = 99;
    if (type == VideoMediaType) {
        printf(" statistics %ld", (long)VideoMediaResetStatistics(mh));
        err = VideoMediaGetStallCount(mh, &stalls);
        printf(" stalls %ld %lu", err, stalls);
    }
    printf("\nlock %ld hints %ld clip %ld\n", (long)MediaSetScreenLock(mh, false), (long)MediaSetHints(mh, hintsHighQuality), (long)MediaSetClip(mh, NULL));
    DisposeMovie(m);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    time_codes();
    texts();
    settings(VideoMediaType, "video");
    settings(SoundMediaType, "sound");
    return 0;
}
