// sdk: 10.6
// A music track: a movie whose media holds tunes and whose sample description holds their header, its tune player, the
// sound it makes, and what is left of it after a round trip through a handle and a sound export.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static UInt32 word(UInt32 v) { return EndianU32_NtoB(v); }

static UInt32 note(int part, int pitch, int volume, int duration)
{
    return word(0x20000000u | part << 24 | (pitch - 32) << 18 | volume << 11 | duration);
}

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

static void describe(Movie movie, const char *when)
{
    Track track = GetMovieIndTrackType(movie, 1, MusicMediaType, movieTrackMediaType);
    Media media = GetTrackMedia(track);
    printf("%s: track %d samples %ld descriptions %ld duration %ld scale %ld\n", when, track != NULL, (long)GetMediaSampleCount(media),
           (long)GetMediaSampleDescriptionCount(media), (long)GetMediaDuration(media), (long)GetMediaTimeScale(media));
    MusicDescriptionHandle desc = (MusicDescriptionHandle)NewHandle(0);
    GetMediaSampleDescription(media, 1, (SampleDescriptionHandle)desc);
    if (GetHandleSize((Handle)desc) >= 24)
        printf("  description size %ld flags %ld header %08lx last %08lx\n", (long)(**desc).descSize, (long)(**desc).musicFlags,
               (long)EndianU32_BtoN((**desc).headerData[0]), (long)EndianU32_BtoN(*(UInt32 *)(*(Handle)desc + (**desc).descSize - 8)));
    Handle data = NewHandle(0);
    long size = 0, sampleFlags;
    TimeValue at, duration;
    long index = 0, count = 0;
    short flags = 0;
    OSErr err = GetMediaSample(media, data, 0, &size, 0, &at, &duration, NULL, &index, 1, &count, &flags);
    printf("  sample %d size %ld duration %ld word %08lx\n", err, size, (long)duration, size >= 4 ? (long)EndianU32_BtoN(*(UInt32 *)*data) : 0L);
    (void)sampleFlags;
    DisposeHandle(data);
    DisposeHandle((Handle)desc);
}

static void loud(Movie movie, double from, double seconds)
{
    MovieAudioExtractionRef session = NULL;
    OSStatus err = MovieAudioExtractionBegin(movie, 0, &session);
    if (err || !session) {
        printf("extraction %ld\n", (long)err);
        return;
    }
    TimeRecord when = {.value = {.lo = (UInt32)(from * 600)}, .scale = 600};
    err = MovieAudioExtractionSetProperty(session, kQTPropertyClass_MovieAudioExtraction_Movie, kQTMovieAudioExtractionMoviePropertyID_CurrentTime,
                                          sizeof when, &when);
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof asbd);
    MovieAudioExtractionGetProperty(session, kQTPropertyClass_MovieAudioExtraction_Audio,
                                    kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof asbd, &asbd, NULL);
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagsNativeEndian;
    asbd.mChannelsPerFrame = 2;
    asbd.mBitsPerChannel = 32;
    asbd.mBytesPerFrame = asbd.mBytesPerPacket = 8;
    asbd.mFramesPerPacket = 1;
    AudioChannelLayout layout;
    memset(&layout, 0, sizeof layout);
    layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;
    MovieAudioExtractionSetProperty(session, kQTPropertyClass_MovieAudioExtraction_Audio, kQTMovieAudioExtractionAudioPropertyID_AudioChannelLayout,
                                    sizeof layout, &layout);
    err = MovieAudioExtractionSetProperty(session, kQTPropertyClass_MovieAudioExtraction_Audio,
                                          kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof asbd, &asbd);
    static float samples[2 * 96000];
    UInt32 want = asbd.mSampleRate * seconds, got = 0, flags = 0;
    double sum = 0;
    while (got < want && got < 96000 && !(flags & kQTMovieAudioExtractionComplete)) {
        UInt32 n = want - got < 4096 ? want - got : 4096;
        AudioBufferList list = {1, {{2, n * 8, samples + 2 * got}}};
        if (MovieAudioExtractionFillBuffer(session, &n, &list, &flags) || !n) break;
        got += n;
    }
    for (UInt32 k = 0; k < 2 * got; ++k) sum += samples[k] * samples[k];
    double rms = got ? sqrt(sum / (2 * got)) : 0;
    printf("sound from %.1f for %.1f: %ld %s, %s\n", from, seconds, (long)err, got == want ? "all" : got ? "part" : "none",
           rms > 0.001 ? "heard" : rms > 0 ? "faint" : "silent");
    fprintf(stderr, "rms %f of %lu\n", rms, (unsigned long)got);
    MovieAudioExtractionEnd(session);
}

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref = NULL;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    NoteAllocator na = OpenDefaultComponent(kNoteAllocatorComponentType, 0);
    static UInt32 header[64], tune[16];
    int n = request(na, header, 0, 1);
    n += request(na, header + n, 1, 41);
    header[n++] = word(0x60000000);
    header[n++] = 0;
    MusicDescriptionHandle desc = (MusicDescriptionHandle)NewHandleClear(20 + n * 4);
    (**desc).descSize = 20 + n * 4;
    (**desc).dataFormat = kMusicComponentType;
    (**desc).dataRefIndex = 1;
    (**desc).musicFlags = getenv("F") ? 0 : kMusicFlagDontPlay2Soft;
    memcpy((**desc).headerData, header, n * 4);
    int words = 0;
    tune[words++] = note(0, 60, 100, 300);
    tune[words++] = note(1, 64, 100, 300);
    tune[words++] = word(600);
    tune[words++] = note(1, 67, 100, 300);
    tune[words++] = word(600);
    tune[words++] = word(0x60000000);

    Movie movie = NewMovie(newMovieActive);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, MusicMediaType, 600, memory(), HandleDataHandlerSubType);
    printf("track %d media %d %d\n", track != NULL, media != NULL, GetMoviesError());
    Handle data = NULL;
    PtrToHand(tune, &data, words * 4);
    printf("edits %d", BeginMediaEdits(media));
    TimeValue at = -1;
    printf(" add %d", AddMediaSample(media, data, 0, words * 4, 1200, (SampleDescriptionHandle)desc, 1, 0, &at));
    printf(" %d at %ld\n", EndMediaEdits(media), (long)at);
    printf("insert %d duration %ld\n", InsertMediaIntoTrack(track, 0, 0, 1200, fixed1), (long)GetMovieDuration(movie));
    describe(movie, "made");
    MediaHandler mh = GetMediaHandler(media);
    TunePlayer tp = NULL;
    printf("tune player %ld", (long)MusicMediaGetIndexedTunePlayer(mh, 1, &tp));
    printf(" %d\n", tp != NULL);
    Str255 name;
    OSType creator;
    MediaHandler no = NULL;
    MediaGetName(mh, name, 0, NULL);
    printf("handler \"%.*s\"\n", name[0], name + 1);
    GetMediaHandlerDescription(media, NULL, name, &creator);
    printf("description \"%.*s\" %d\n", name[0], name + 1, no != NULL);
    loud(movie, 0, 0.4);
    loud(movie, 1, 0.4);
    loud(movie, 1.8, 0.2);
    SetMovieVolume(movie, 0);
    StartMovie(movie);
    for (UInt32 end = TickCount() + 60; TickCount() < end && !GetMovieTime(movie, NULL);) MoviesTask(movie, 0);
    printf("plays %d error %d\n", GetMovieTime(movie, NULL) > 0, GetMoviesError());
    StopMovie(movie);
    Handle saved = NewHandle(0);
    printf("saved %d\n", PutMovieIntoHandle(movie, saved));
    Movie again = NULL;
    printf("read back %d\n", NewMovieFromHandle(&again, saved, newMovieActive, NULL));
    if (again) {
        Track t = GetMovieIndTrackType(again, 1, MusicMediaType, movieTrackMediaType);
        printf("same kind of track %d\n", t != NULL);
        DisposeMovie(again);
    }
    DisposeMovie(movie);
    CloseComponent(na);
    return 0;
}
