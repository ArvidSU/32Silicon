// sdk: 10.6
// What the media handlers of a movie's tracks answer to the calls a program can make on them: names, clocks, codec
// and picture settings, statistics, sample pointers, regions, idle calls and links, one line per call and handler.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref = NULL;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

static void ask(const char *kind, Media media, MediaHandler mh)
{
    Boolean flag = 9;
    long value = -1, more = -1;
    printf("%s opaque %ld", kind, (long)MediaGetTrackOpaque(mh, &flag));
    printf(" %d\n", flag);
    ComponentInstance clock = (ComponentInstance)1;
    printf("%s clock %ld", kind, (long)MediaGetClock(mh, &clock));
    printf(" %d\n", clock != NULL);
    ComponentResult status = -1;
    printf("%s status %ld", kind, (long)MediaGGetStatus(mh, &status));
    printf(" %ld\n", (long)status);
    Str255 text = "";
    printf("%s error string %ld", kind, (long)MediaGetErrorString(mh, noErr, text));
    printf(" \"%.*s\"\n", text[0], text + 1);
    static const long params[] = {kMediaVideoParamBrightness, kMediaVideoParamContrast, kMediaVideoParamHue, kMediaVideoParamSharpness, kMediaVideoParamSaturation};
    for (int k = 0; k < 5; ++k) {
        unsigned short v = 0x1234;
        printf("%s video param %d %ld", kind, k, (long)MediaGetVideoParam(mh, params[k], &v));
        printf(" %x", v);
        v = 0x9000;
        printf(" set %ld", (long)MediaSetVideoParam(mh, params[k], &v));
        v = 0;
        printf(" %ld", (long)MediaGetVideoParam(mh, params[k], &v));
        printf(" %x\n", v);
    }
    printf("%s load state %ld", kind, (long)MediaGetMediaLoadState(mh, &value));
    printf(" %ld\n", value);
    value = -1;
    printf("%s queued %ld", kind, (long)MediaCurrentMediaQueuedData(mh, &value));
    printf(" %ld\n", value);
    TimeRecord latency;
    memset(&latency, 0, sizeof latency);
    printf("%s latency %ld", kind, (long)MediaGGetLatency(mh, &latency));
    printf(" %ld\n", (long)latency.value.lo);
    printf("%s idle %ld empty cache %ld force update %ld\n", kind, (long)MediaDoIdleActions(mh), (long)MediaEmptySampleCache(mh, 1, 1), (long)MediaForceUpdate(mh, 0));
    printf("%s time base changed %ld references changed %ld edited %ld\n", kind, (long)MediaTimeBaseChanged(mh), (long)MediaTrackReferencesChanged(mh),
           (long)MediaTrackEdited(mh));
    Handle link = NULL;
    printf("%s link %ld", kind, (long)MediaGetURLLink(mh, (Point){5, 5}, &link));
    printf(" %d\n", link != NULL);
    Ptr data = NULL;
    value = more = -1;
    printf("%s sample pointer %ld", kind, (long)MediaGetSampleDataPointer(mh, 1, &data, &value, &more));
    printf(" %d size %d index %ld", data != NULL, value > 0, more);
    printf(" release %ld\n", (long)MediaReleaseSampleDataPointer(mh, 1));
    value = -1;
    printf("%s target %ld", kind, (long)MediaHitTestForTargetRefCon(mh, 0, (Point){5, 5}, &value));
    printf(" %ld", value);
    flag = 9;
    printf(" hit %ld", (long)MediaHitTestTargetRefCon(mh, 0, 0, (Point){5, 5}, &flag));
    printf(" %d", flag);
    flag = 9;
    printf(" equal %ld", (long)MediaTargetRefConsEqual(mh, 0, 0, &flag));
    printf(" %d\n", flag);
    IdleManager im = (IdleManager)1;
    printf("%s idle manager %ld", kind, (long)MediaGGetIdleManager(mh, &im));
    printf(" %d\n", im != NULL);
    Rect bounds = {0, 0, 0, 0};
    printf("%s buffer %ld\n", kind, (long)MediaGetOffscreenBufferSize(mh, &bounds, 32, NULL));
    printf("%s statistics %ld reset %ld\n", kind, (long)VideoMediaGetStatistics(mh), (long)VideoMediaResetStatistics(mh));
    unsigned long stalls = 77;
    printf("%s stalls %ld", kind, (long)VideoMediaGetStallCount(mh, &stalls));
    printf(" %ld\n", stalls);
    Handle parameter = NewHandle(0);
    printf("%s codec parameter %ld\n", kind, (long)VideoMediaGetCodecParameter(mh, kAnimationCodecType, 'none', parameter));
    Component output = (Component)1;
    printf("%s output %ld", kind, (long)MediaGetSoundOutputComponent(mh, &output));
    printf(" %d\n", output != NULL);
    MediaEQSpectrumBandsRecord bands = {0, NULL};
    printf("%s bands %ld", kind, (long)MediaGetSoundEqualizerBands(mh, &bands));
    printf(" %d\n", bands.count);
    TimeValue next = -1;
    printf("%s next step %ld", kind, (long)MediaGetNextStepTime(mh, nextTimeStep, 0, &next, fixed1));
    printf(" %ld\n", (long)next);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    static const OSType kinds[] = {VideoMediaType, SoundMediaType, TextMediaType, SpriteMediaType, TimeCodeMediaType, MusicMediaType, TweenMediaType, MovieMediaType, MPEGMediaType, BaseMediaType};
    Movie movie = NewMovie(newMovieActive);
    for (int k = 0; k < 10; ++k) {
        Track track = NewMovieTrack(movie, 32 << 16, 32 << 16, kFullVolume);
        Media media = NewTrackMedia(track, kinds[k], 600, memory(), HandleDataHandlerSubType);
        Str255 name = "";
        long language = -1;
        long err = media ? MediaGetName(GetMediaHandler(media), name, 0, &language) : -1;
        printf("%.4s media %d name %ld \"%.*s\"\n", (char *)&(OSType){EndianU32_NtoB(kinds[k])}, media != NULL, err, name[0], name + 1);
        DisposeMovieTrack(track);
    }
    Rect box = {0, 0, 32, 32};
    GWorldPtr gw = NULL;
    NewGWorld(&gw, 32, &box, NULL, NULL, 0);
    SetGWorld(gw, NULL);
    LockPixels(GetGWorldPixMap(gw));
    EraseRect(&box);
    Track track = NewMovieTrack(movie, 32 << 16, 32 << 16, kNoVolume);
    Media media = NewTrackMedia(track, VideoMediaType, 600, memory(), HandleDataHandlerSubType);
    long size = 0;
    GetMaxCompressionSize(GetGWorldPixMap(gw), &box, 32, codecLosslessQuality, kAnimationCodecType, anyCodec, &size);
    Handle data = NewHandle(size);
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(4);
    HLock(data);
    CompressImage(GetGWorldPixMap(gw), &box, codecLosslessQuality, kAnimationCodecType, desc, *data);
    BeginMediaEdits(media);
    for (int k = 0; k < 3; ++k) AddMediaSample(media, data, 0, (**desc).dataSize, 200, (SampleDescriptionHandle)desc, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 600, fixed1);
    SetMovieGWorld(movie, gw, NULL);
    MoviesTask(movie, 0);
    ask("video", media, GetMediaHandler(media));
    DisposeMovie(movie);
    return 0;
}
