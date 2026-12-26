// sdk: 10.6
// Movie audio extraction and sound description objects (docs/specs/quicktime-rest.md, Phase 6).
// Expected results come from documentation only:
// - Movies.h (10.6 SDK) header comments: MovieAudioExtractionBegin ("the extracted format defaults to
//   the aggregate channel layout of the movie ..., 32-bit float, de-interleaved, with the sample rate
//   set to the highest sample rate found in the movie"; "you can also set the format to be something
//   else (as long as it is uncompressed, and you do it before the first call to
//   MovieAudioExtractionFillBuffer)"), the 'xmov'/'xaud' property comments (CurrentTime: "When getting,
//   the timescale will be output audio sample rate"; "Setting a compressed output format will fail";
//   "If your output ASBD has a different number of channels that the default extraction mix, you
//   _must_ set the output channel layout"; RemainingAudioDuration "subtracting any extraction start
//   time that has been set"), MovieAudioExtractionFillBuffer ("Each call ... will continue where the
//   last call left off"; "When there is no more audio ... will continue to return noErr, but no audio
//   data will be returned. outFlags will have the kQTMovieAudioExtractionComplete bit set"), the insert
//   note ("Once extraction has begun ..., attempts to set these properties will return qtReadOnlyErr.
//   This is consistent with the behavior of most extraction properties").
// - Movies.h SoundDescription, SoundDescriptionV1 and SoundDescriptionV2 field comments ("'lpcm' for
//   uncompressed", the always* fields, sizeOfStructOnly "sizeof(SoundDescriptionV2)"), the
//   kQTSoundDescriptionKind_* constants, QTSoundDescriptionCreate, QTSoundDescriptionConvert, and the
//   kQTSoundDescriptionPropertyID_* comments ("Get only", "Get/Set", BitRate "in bits per second",
//   UserReadableText "does a CFRetain of the returned CFString").
// - CoreAudioTypes.h: AudioStreamBasicDescription, kAudioFormatFlag* values, kAudioChannelLayoutTag_Stereo.
// - QuickTime File Format Specification, "Sound Sample Descriptions": 'twos' is big-endian and 'sowt'
//   little-endian signed 16-bit; 'mp4a' is MPEG-4 audio.
// - QuickTimeErrors.h: kQTPropertyNotSupportedErr -2195, kQTPropertyReadOnlyErr -2191 (the 10.6 headers
//   define no qtReadOnlyErr; see the spec's decisions).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

enum { RATE = 8000, FRAMES = 8000 };

static short source(int k) { return (short)(((k % 200) - 100) * 256); }

static Track sound_track(Movie movie, int rate, int frames, int silent)
{
    Track track = NewMovieTrack(movie, 0, 0, 0x100);
    Media media = NewTrackMedia(track, SoundMediaType, rate, NULL, 0);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->dataRefIndex = 1;
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)rate << 16;
    Handle data = NewHandleClear(frames * 2);
    for (int k = 0; k < frames && !silent; ++k) {
        short v = source(k);
        (*data)[2 * k] = (char)((unsigned short)v >> 8);
        (*data)[2 * k + 1] = (char)v;
    }
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, frames * 2, 1, (SampleDescriptionHandle)sd, frames, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames, fixed1);
    DisposeHandle(data);
    DisposeHandle((Handle)sd);
    return track;
}

static void print_asbd(const char *label, const AudioStreamBasicDescription *a)
{
    printf("%s: rate %.0f format %c%c%c%c float %d nonint %d bigendian %d signed %d bytes/packet %lu frames/packet %lu "
           "bytes/frame %lu channels %lu bits %lu\n",
           label, a->mSampleRate, (char)(a->mFormatID >> 24), (char)(a->mFormatID >> 16), (char)(a->mFormatID >> 8),
           (char)a->mFormatID, (a->mFormatFlags & kAudioFormatFlagIsFloat) != 0,
           (a->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0, (a->mFormatFlags & kAudioFormatFlagIsBigEndian) != 0,
           (a->mFormatFlags & kAudioFormatFlagIsSignedInteger) != 0, (unsigned long)a->mBytesPerPacket,
           (unsigned long)a->mFramesPerPacket, (unsigned long)a->mBytesPerFrame, (unsigned long)a->mChannelsPerFrame,
           (unsigned long)a->mBitsPerChannel);
}

static void extraction_times(MovieAudioExtractionRef s, const char *label)
{
    TimeRecord now = {{0, 0}, 0, 0}, left = {{0, 0}, 0, 0};
    ByteCount used = 0;
    OSStatus e1 = MovieAudioExtractionGetProperty(s, kQTPropertyClass_MovieAudioExtraction_Movie,
                                                  kQTMovieAudioExtractionMoviePropertyID_CurrentTime, sizeof(now), &now,
                                                  &used);
    OSStatus e2 = MovieAudioExtractionGetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                                  kQTMovieAudioExtractionAudioPropertyID_RemainingAudioDuration,
                                                  sizeof(left), &left, &used);
    long long remaining = left.scale ? (long long)left.value.lo * RATE / left.scale : -1;
    printf("%s: time err %ld value %lu scale %ld; remaining err %ld frames %lld\n", label, (long)e1,
           (unsigned long)now.value.lo, (long)now.scale, (long)e2, remaining);
}

static UInt32 fill_float(MovieAudioExtractionRef s, UInt32 frames, int first, UInt32 *flags, int *bad)
{
    float *buffer = calloc(frames ? frames : 1, sizeof(float));
    AudioBufferList list;
    list.mNumberBuffers = 1;
    list.mBuffers[0].mNumberChannels = 1;
    list.mBuffers[0].mDataByteSize = frames * 4;
    list.mBuffers[0].mData = buffer;
    UInt32 n = frames;
    *flags = 0x77;
    OSStatus err = MovieAudioExtractionFillBuffer(s, &n, &list, flags);
    if (err) {
        printf("fill err %ld\n", (long)err);
        n = 0;
    }
    *bad = 0;
    for (UInt32 k = 0; k < n && k < frames; ++k) {
        if (fabsf(buffer[k] - source(first + (int)k) / 32768.0f) > 1.0f / 16384) ++*bad;
    }
    free(buffer);
    return n;
}

static void default_extraction(Movie movie)
{
    MovieAudioExtractionRef s = NULL;
    OSStatus err = MovieAudioExtractionBegin(movie, 0, &s);
    printf("begin err %ld session %d\n", (long)err, s != NULL);
    if (err || !s) return;
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    ByteCount used = 0;
    err = MovieAudioExtractionGetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                          kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription,
                                          sizeof(asbd), &asbd, &used);
    printf("default format err %ld used %lu\n", (long)err, (unsigned long)used);
    print_asbd("default", &asbd);
    QTPropertyValueType type = 0;
    ByteCount size = 0;
    UInt32 pflags = 0;
    err = MovieAudioExtractionGetPropertyInfo(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                              kQTMovieAudioExtractionAudioPropertyID_AudioChannelLayout, &type, &size,
                                              &pflags);
    printf("layout info err %ld size ok %d can get %d can set %d\n", (long)err, size >= 12,
           (pflags & kComponentPropertyFlagCanGetNow) != 0, (pflags & kComponentPropertyFlagCanSetNow) != 0);
    printf("unknown property info %ld\n",
           (long)MovieAudioExtractionGetPropertyInfo(s, kQTPropertyClass_MovieAudioExtraction_Audio, 'zzzz', &type,
                                                     &size, &pflags));
    extraction_times(s, "start");
    UInt32 flags = 0;
    int bad = -1;
    UInt32 n = fill_float(s, 1000, 0, &flags, &bad);
    printf("first fill frames %lu flags %lu mismatches %d\n", (unsigned long)n, (unsigned long)flags, bad);
    n = fill_float(s, 500, 1000, &flags, &bad);
    printf("second fill frames %lu flags %lu mismatches %d\n", (unsigned long)n, (unsigned long)flags, bad);
    TimeRecord seek;
    seek.value.hi = 0;
    seek.value.lo = 4000;
    seek.scale = RATE;
    seek.base = NULL;
    err = MovieAudioExtractionSetProperty(s, kQTPropertyClass_MovieAudioExtraction_Movie,
                                          kQTMovieAudioExtractionMoviePropertyID_CurrentTime, sizeof(seek), &seek);
    printf("seek err %ld\n", (long)err);
    n = fill_float(s, 100, 4000, &flags, &bad);
    printf("after seek frames %lu mismatches %d\n", (unsigned long)n, bad);
    extraction_times(s, "after seek");
    UInt32 total = 0, last_flags = 0;
    for (int loop = 0; loop < 20; ++loop) {
        n = fill_float(s, 1024, 4100 + (int)total, &flags, &bad);
        total += n;
        last_flags = flags;
        if (!n || bad) break;
    }
    printf("rest frames %lu mismatches %d complete %d\n", (unsigned long)total, bad,
           (last_flags & kQTMovieAudioExtractionComplete) != 0);
    n = fill_float(s, 100, 0, &flags, &bad);
    printf("past end frames %lu complete %d\n", (unsigned long)n, (flags & kQTMovieAudioExtractionComplete) != 0);
    err = MovieAudioExtractionSetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                          kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription,
                                          sizeof(asbd), &asbd);
    printf("format after filling %ld\n", (long)err);
    printf("end %ld\n", (long)MovieAudioExtractionEnd(s));
}

static void integer_extraction(Movie movie)
{
    MovieAudioExtractionRef s = NULL;
    MovieAudioExtractionBegin(movie, 0, &s);
    if (!s) {
        printf("integer begin failed\n");
        return;
    }
    AudioStreamBasicDescription asbd = {RATE, kAudioFormatLinearPCM,
                                        kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 4, 1, 4, 2, 16, 0};
    OSStatus e1 = MovieAudioExtractionSetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                                  kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription,
                                                  sizeof(asbd), &asbd);
    AudioChannelLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;
    OSStatus e2 = MovieAudioExtractionSetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                                  kQTMovieAudioExtractionAudioPropertyID_AudioChannelLayout,
                                                  offsetof(AudioChannelLayout, mChannelDescriptions), &layout);
    printf("set integer stereo format %ld layout %ld\n", (long)e1, (long)e2);
    AudioStreamBasicDescription back;
    memset(&back, 0, sizeof(back));
    ByteCount used = 0;
    MovieAudioExtractionGetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                    kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof(back),
                                    &back, &used);
    print_asbd("integer", &back);
    short buffer[400];
    memset(buffer, 0x55, sizeof(buffer));
    AudioBufferList list;
    list.mNumberBuffers = 1;
    list.mBuffers[0].mNumberChannels = 2;
    list.mBuffers[0].mDataByteSize = sizeof(buffer);
    list.mBuffers[0].mData = buffer;
    UInt32 n = 200, flags = 0;
    OSStatus err = MovieAudioExtractionFillBuffer(s, &n, &list, &flags);
    int bad = 0;
    for (UInt32 k = 0; k < n && k < 200; ++k) {
        double level = source((int)k) * M_SQRT1_2;
        if (fabs(buffer[2 * k] - level) > 1.5 || fabs(buffer[2 * k + 1] - level) > 1.5) ++bad;
    }
    printf("integer fill err %ld frames %lu bytes %lu mismatches %d\n", (long)err, (unsigned long)n,
           (unsigned long)list.mBuffers[0].mDataByteSize, bad);
    MovieAudioExtractionEnd(s);

    s = NULL;
    MovieAudioExtractionBegin(movie, 0, &s);
    AudioStreamBasicDescription aac = {44100, kAudioFormatMPEG4AAC, 0, 0, 1024, 0, 2, 0, 0};
    err = MovieAudioExtractionSetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                          kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription,
                                          sizeof(aac), &aac);
    printf("compressed output fails %d\n", err != noErr);
    MovieAudioExtractionEnd(s);
}

static void mixed_rates(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    sound_track(movie, RATE, FRAMES, 0);
    sound_track(movie, 16000, 16000, 1);
    MovieAudioExtractionRef s = NULL;
    MovieAudioExtractionBegin(movie, 0, &s);
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    ByteCount used = 0;
    MovieAudioExtractionGetProperty(s, kQTPropertyClass_MovieAudioExtraction_Audio,
                                    kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof(asbd),
                                    &asbd, &used);
    printf("two tracks: rate %.0f channels %lu\n", asbd.mSampleRate, (unsigned long)asbd.mChannelsPerFrame);
    MovieAudioExtractionEnd(s);
    DisposeMovie(movie);
}

static void print_description(const char *label, SoundDescriptionHandle h, int show_size)
{
    if (!h) {
        printf("%s: none\n", label);
        return;
    }
    SoundDescriptionPtr d = *h;
    OSType f = (OSType)d->dataFormat;
    if (show_size) printf("%s: size %ld", label, (long)d->descSize);
    else printf("%s: size at least %d", label, d->descSize >= 72);
    printf(" version %d format %c%c%c%c", d->version, (char)(f >> 24), (char)(f >> 16), (char)(f >> 8), (char)f);
    if (d->version == 2) {
        SoundDescriptionV2Ptr v = (SoundDescriptionV2Ptr)d;
        printf(" always %d %d %d %d %lu struct %lu rate %.0f channels %lu 7F %lx bits %lu flags %lx bytes %lu frames %lu\n",
               v->always3, v->always16, v->alwaysMinus2, v->always0, (unsigned long)v->always65536,
               (unsigned long)v->sizeOfStructOnly, v->audioSampleRate, (unsigned long)v->numAudioChannels,
               (unsigned long)v->always7F000000, (unsigned long)v->constBitsPerChannel,
               (unsigned long)v->formatSpecificFlags, (unsigned long)v->constBytesPerAudioPacket,
               (unsigned long)v->constLPCMFramesPerAudioPacket);
    } else {
        printf(" channels %d bits %d rate %lx", d->numChannels, d->sampleSize, (unsigned long)d->sampleRate);
        if (d->version == 1) {
            SoundDescriptionV1Ptr v = (SoundDescriptionV1Ptr)d;
            printf(" per packet %lu bytes/packet %lu bytes/frame %lu bytes/sample %lu", (unsigned long)v->samplesPerPacket,
                   (unsigned long)v->bytesPerPacket, (unsigned long)v->bytesPerFrame, (unsigned long)v->bytesPerSample);
        } else {
            printf(" compression %d packet %d", d->compressionID, d->packetSize);
        }
        printf("\n");
    }
}

static void described_media(double rate, int channels, int bits, int flags, int kind)
{
    enum { COUNT = 400 };
    AudioStreamBasicDescription a = {rate, kAudioFormatLinearPCM, flags | kAudioFormatFlagIsPacked, 0, 1, 0, channels, bits, 0};
    int bytes = bits / 8;
    a.mBytesPerFrame = a.mBytesPerPacket = channels * bytes;
    SoundDescriptionHandle desc = NULL;
    OSStatus err = QTSoundDescriptionCreate(&a, NULL, 0, NULL, 0, kind, &desc);
    printf("%d-bit flags %x channels %d: create %d version %d", bits, flags, channels, (int)err, desc ? (*desc)->version : -1);
    Handle data = NewHandleClear(COUNT * a.mBytesPerFrame);
    for (int k = 0; k < COUNT * channels; ++k) {
        float f = source(k / channels) / 32768.0f;
        long v = flags & kAudioFormatFlagIsFloat ? *(int *)&f : (long)(f * 2147483648.0) >> (32 - bits);
        if (bits == 8 && !(flags & kAudioFormatFlagIsSignedInteger)) v += 128;
        for (int b = 0; b < bytes; ++b)
            (*data)[k * bytes + (flags & kAudioFormatFlagIsBigEndian ? bytes - 1 - b : b)] = (char)(v >> (8 * b));
    }
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 0, 0, 0x100);
    Media media = NewTrackMedia(track, SoundMediaType, (TimeScale)rate, NULL, 0);
    BeginMediaEdits(media);
    OSErr added = AddMediaSample(media, data, 0, COUNT * a.mBytesPerFrame, 1, (SampleDescriptionHandle)desc, COUNT, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, COUNT, fixed1);
    MovieAudioExtractionRef s = NULL;
    MovieAudioExtractionBegin(movie, 0, &s);
    static float buffer[2][COUNT];
    char room[sizeof(AudioBufferList) + sizeof(AudioBuffer)];
    AudioBufferList *list = (AudioBufferList *)room;
    list->mNumberBuffers = channels;
    for (int ch = 0; ch < channels; ++ch) {
        list->mBuffers[ch].mNumberChannels = 1;
        list->mBuffers[ch].mDataByteSize = sizeof(buffer[ch]);
        list->mBuffers[ch].mData = buffer[ch];
    }
    UInt32 n = COUNT, done = 0;
    err = MovieAudioExtractionFillBuffer(s, &n, list, &done);
    int bad = 0;
    for (int k = 0; k < (int)n * channels; ++k)
        if (fabsf(buffer[k % channels][k / channels] - source(k / channels) / 32768.0f) > 1.0f / 16384) ++bad;
    printf(" add %d fill %d frames %lu mismatches %d\n", added, (int)err, (unsigned long)n, bad);
    MovieAudioExtractionEnd(s);
    DisposeMovie(movie);
    DisposeHandle((Handle)desc);
    DisposeHandle(data);
}

static void described_formats(void)
{
    int big = kAudioFormatFlagIsBigEndian, integer = kAudioFormatFlagIsSignedInteger, real = kAudioFormatFlagIsFloat;
    int lowest = kQTSoundDescriptionKind_Movie_LowestPossibleVersion, any = kQTSoundDescriptionKind_Movie_AnyVersion;
    described_media(11025, 1, 8, 0, lowest);
    described_media(11025, 1, 8, integer, lowest);
    described_media(22050, 2, 8, integer | big, lowest);
    described_media(22050, 2, 16, integer | big, lowest);
    described_media(44100, 2, 16, integer, any);
    described_media(44100, 2, 24, integer | big, lowest);
    described_media(44100, 1, 24, integer, any);
    described_media(48000, 2, 32, integer, lowest);
    described_media(48000, 2, 32, real | big, any);
    described_media(48000, 1, 32, real, lowest);
}

static void sound_descriptions(void)
{
    AudioStreamBasicDescription twos = {44100, kAudioFormatLinearPCM,
                                        kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsBigEndian |
                                            kAudioFormatFlagIsPacked,
                                        4, 1, 4, 2, 16, 0};
    SoundDescriptionHandle d0 = NULL, d1 = NULL, d2 = NULL;
    OSStatus e0 = QTSoundDescriptionCreate(&twos, NULL, 0, NULL, 0, kQTSoundDescriptionKind_Movie_LowestPossibleVersion, &d0);
    OSStatus e1 = QTSoundDescriptionCreate(&twos, NULL, 0, NULL, 0, kQTSoundDescriptionKind_Movie_Version1, &d1);
    OSStatus e2 = QTSoundDescriptionCreate(&twos, NULL, 0, NULL, 0, kQTSoundDescriptionKind_Movie_Version2, &d2);
    printf("create err %ld %ld %ld\n", (long)e0, (long)e1, (long)e2);
    print_description("lowest", d0, 1);
    print_description("version 1", d1, 1);
    print_description("version 2", d2, 1);

    AudioStreamBasicDescription sowt = {22050, kAudioFormatLinearPCM,
                                        kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
    SoundDescriptionHandle little = NULL;
    QTSoundDescriptionCreate(&sowt, NULL, 0, NULL, 0, kQTSoundDescriptionKind_Movie_LowestPossibleVersion, &little);
    print_description("little-endian lowest", little, 1);

    if (d0) {
        AudioStreamBasicDescription a;
        memset(&a, 0, sizeof(a));
        ByteCount used = 0;
        OSStatus err = QTSoundDescriptionGetProperty(d0, kQTPropertyClass_SoundDescription,
                                                     kQTSoundDescriptionPropertyID_AudioStreamBasicDescription,
                                                     sizeof(a), &a, &used);
        printf("asbd err %ld used %lu\n", (long)err, (unsigned long)used);
        print_asbd("from version 0", &a);
        UInt32 bitrate = 0;
        err = QTSoundDescriptionGetProperty(d0, kQTPropertyClass_SoundDescription, kQTSoundDescriptionPropertyID_BitRate,
                                            sizeof(bitrate), &bitrate, &used);
        printf("bit rate err %ld %lu\n", (long)err, (unsigned long)bitrate);
        printf("set asbd %ld unknown %ld\n",
               (long)QTSoundDescriptionSetProperty(d0, kQTPropertyClass_SoundDescription,
                                                   kQTSoundDescriptionPropertyID_AudioStreamBasicDescription, sizeof(a),
                                                   &a),
               (long)QTSoundDescriptionGetProperty(d0, kQTPropertyClass_SoundDescription, 'zzzz', sizeof(a), &a, &used));
        CFStringRef text = NULL;
        err = QTSoundDescriptionGetProperty(d0, kQTPropertyClass_SoundDescription,
                                            kQTSoundDescriptionPropertyID_UserReadableText, sizeof(text), &text, &used);
        printf("text err %ld string %d\n", (long)err, text != NULL && CFStringGetLength(text) > 0);
        if (text) CFRelease(text);
    }

    SoundDescriptionHandle down = NULL, up = NULL;
    OSStatus c1 = QTSoundDescriptionConvert(kQTSoundDescriptionKind_Movie_AnyVersion, d2,
                                            kQTSoundDescriptionKind_Movie_LowestPossibleVersion, &down);
    OSStatus c2 = QTSoundDescriptionConvert(kQTSoundDescriptionKind_Movie_AnyVersion, d0,
                                            kQTSoundDescriptionKind_Movie_Version2, &up);
    printf("convert err %ld %ld\n", (long)c1, (long)c2);
    print_description("converted down", down, 1);
    print_description("converted up", up, 1);

    AudioStreamBasicDescription aac = {44100, kAudioFormatMPEG4AAC, 0, 0, 1024, 0, 2, 0, 0};
    static const UInt8 cookie[] = {0x03, 0x19, 0, 0, 0, 0x04, 0x11, 0x40, 0x15, 0, 0, 0, 0, 0, 0, 0,
                                   0, 0, 0, 0, 0x05, 0x02, 0x12, 0x10, 0x06, 0x01, 0x02};
    SoundDescriptionHandle compressed = NULL;
    OSStatus err = QTSoundDescriptionCreate(&aac, NULL, 0, cookie, sizeof(cookie), kQTSoundDescriptionKind_Movie_Version2,
                                            &compressed);
    printf("aac err %ld\n", (long)err);
    print_description("aac", compressed, 0);
    if (compressed) {
        QTPropertyValueType type = 0;
        ByteCount size = 0, used = 0;
        UInt32 flags = 0;
        QTSoundDescriptionGetPropertyInfo(compressed, kQTPropertyClass_SoundDescription,
                                          kQTSoundDescriptionPropertyID_MagicCookie, &type, &size, &flags);
        UInt8 back[40];
        memset(back, 0, sizeof(back));
        err = QTSoundDescriptionGetProperty(compressed, kQTPropertyClass_SoundDescription,
                                            kQTSoundDescriptionPropertyID_MagicCookie, sizeof(back), back, &used);
        printf("cookie size %lu err %ld used %lu same %d can set %d\n", (unsigned long)size, (long)err,
               (unsigned long)used, !memcmp(back, cookie, sizeof(cookie)),
               (flags & kComponentPropertyFlagCanSetNow) != 0);
        AudioStreamBasicDescription a;
        memset(&a, 0, sizeof(a));
        QTSoundDescriptionGetProperty(compressed, kQTPropertyClass_SoundDescription,
                                      kQTSoundDescriptionPropertyID_AudioStreamBasicDescription, sizeof(a), &a, &used);
        printf("aac asbd: rate %.0f format %c%c%c%c frames/packet %lu channels %lu\n", a.mSampleRate,
               (char)(a.mFormatID >> 24), (char)(a.mFormatID >> 16), (char)(a.mFormatID >> 8), (char)a.mFormatID,
               (unsigned long)a.mFramesPerPacket, (unsigned long)a.mChannelsPerFrame);
    }

    AudioChannelLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.mChannelLayoutTag = kAudioChannelLayoutTag_Stereo;
    SoundDescriptionHandle with_layout = NULL;
    err = QTSoundDescriptionCreate(&twos, &layout, offsetof(AudioChannelLayout, mChannelDescriptions), NULL, 0,
                                   kQTSoundDescriptionKind_Movie_Version2, &with_layout);
    AudioChannelLayout back;
    memset(&back, 0, sizeof(back));
    ByteCount used = 0;
    OSStatus g = with_layout ? QTSoundDescriptionGetProperty(with_layout, kQTPropertyClass_SoundDescription,
                                                             kQTSoundDescriptionPropertyID_AudioChannelLayout,
                                                             sizeof(back), &back, &used)
                             : -1;
    printf("layout create err %ld get err %ld stereo %d\n", (long)err, (long)g,
           back.mChannelLayoutTag == kAudioChannelLayoutTag_Stereo);
}

int main(void)
{
    EnterMovies();
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    sound_track(movie, RATE, FRAMES, 0);
    printf("movie duration %ld\n", (long)GetMovieDuration(movie));
    default_extraction(movie);
    integer_extraction(movie);
    mixed_rates();
    DisposeMovie(movie);
    sound_descriptions();
    described_formats();
    printf("done\n");
    return 0;
}
