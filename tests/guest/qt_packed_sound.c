// sdk: 10.6
// Sound tracks in packets of a fixed size (IMA 4:1, u-law): how many samples they have, what lies where, and what plays
// when the chunks are apart in the data, before and after the movie is stored. Expected results are those of
// Mac OS X 10.7.5.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

enum { PACKETS = 128, GAP = 500, CHUNK = 32 };

static const int steps[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,   21,   23,
                              25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,   73,   80,
                              88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,  253,  279,
                              307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,  876,  963,
                              1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749, 3024, 3327,
                              3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493, 10442, 11487,
                              12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int turns[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

static short tone(long frame, int channel)
{
    int level = (frame / 2048 & 1) ? 20000 : 5000;
    return (short)(level / (channel + 1) * sin(frame * 0.0628));
}

static void ima4(unsigned char *out, long first, int channel)
{
    static int index[2];
    if (!first) index[channel] = 0;
    int value = tone(first, channel) & ~127;
    out[0] = (unsigned char)(value >> 8);
    out[1] = (unsigned char)((value & 128) | index[channel]);
    memset(out + 2, 0, 32);
    for (int k = 0; k < 64; ++k) {
        int step = steps[index[channel]], delta = tone(first + k, channel) - value, code = 0, change = step >> 3;
        if (delta < 0) code = 8, delta = -delta;
        if (delta >= step) code |= 4, delta -= step, change += step;
        if (delta >= step >> 1) code |= 2, delta -= step >> 1, change += step >> 1;
        if (delta >= step >> 2) code |= 1, change += step >> 2;
        value += code & 8 ? -change : change;
        if (value > 32767) value = 32767;
        if (value < -32768) value = -32768;
        index[channel] += turns[code & 7];
        if (index[channel] < 0) index[channel] = 0;
        if (index[channel] > 88) index[channel] = 88;
        out[2 + k / 2] |= (unsigned char)(code << (k & 1 ? 4 : 0));
    }
}

static unsigned char ulaw(int v)
{
    int sign = v < 0 ? 0x80 : 0, e = 7;
    if (v < 0) v = -v;
    v += 132;
    if (v > 32767) v = 32767;
    while (e && !(v & 0x4000 >> (7 - e))) --e;
    return (unsigned char)~(sign | e << 4 | (v >> (e + 3) & 15));
}

static void levels(Movie movie, int channels)
{
    static float samples[PACKETS * 64 * 2 + 4000];
    MovieAudioExtractionRef session = NULL;
    AudioStreamBasicDescription a;
    MovieAudioExtractionBegin(movie, 0, &session);
    MovieAudioExtractionGetProperty(session, kQTPropertyClass_MovieAudioExtraction_Audio,
                                    kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof(a), &a, NULL);
    a.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagsNativeEndian;
    a.mBytesPerFrame = a.mBytesPerPacket = 4 * a.mChannelsPerFrame;
    MovieAudioExtractionSetProperty(session, kQTPropertyClass_MovieAudioExtraction_Audio,
                                    kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof(a), &a);
    UInt32 total = 0, flags = 0, ch = a.mChannelsPerFrame;
    while (!(flags & kQTMovieAudioExtractionComplete) && total < PACKETS * 64 + 1000) {
        UInt32 n = 500;
        AudioBufferList list = {1, {{ch, n * 4 * ch, samples + total * ch}}};
        if (MovieAudioExtractionFillBuffer(session, &n, &list, &flags) || (!n && !flags)) break;
        total += n;
    }
    MovieAudioExtractionEnd(session);
    printf(" plays %lu frames in %lu channels, levels", total, ch);
    for (UInt32 k = 0; k + 2048 <= total; k += 2048) {
        for (UInt32 i = 0; i < ch && i < (UInt32)channels; ++i) {
            float peak = 0;
            for (UInt32 at = k + 200; at < k + 1848; ++at)
                if (fabsf(samples[at * ch + i]) > peak) peak = fabsf(samples[at * ch + i]);
            printf("%s%.1f", i ? "/" : " ", peak);
        }
    }
    printf("\n");
}

static void about(const char *label, Movie movie, int channels)
{
    Media media = GetTrackMedia(GetMovieIndTrack(movie, 1));
    long length = GetMediaDuration(media);
    printf("%s: %ld samples %ld sync, length %ld, %ld bytes, 640 from 64 are %ld", label, GetMediaSampleCount(media),
           GetMediaSyncSampleCount(media), length, GetMediaDataSize(media, 0, length), GetMediaDataSize(media, 64, 640));
    TimeValue at = 0, each = 0;
    long number = 0;
    MediaTimeToSampleNum(media, 1000, &number, &at, &each);
    printf(", 1000 is sample %ld at %ld for %ld", number, (long)at, (long)each);
    SampleNumToMediaTime(media, 3000, &at, &each);
    printf(", sample 3000 at %ld for %ld", (long)at, (long)each);
    Handle data = NewHandle(0);
    long size = 0, count = 0;
    int err = GetMediaSample(media, data, 0, &size, 3000, &at, &each, NULL, NULL, 64, &count, NULL);
    printf(", sample at 3000: %d %ld bytes at %ld, %ld for %ld\n ", err, size, (long)at, count, (long)each);
    DisposeHandle(data);
    levels(movie, channels);
}

static void go(const char *name, OSType format, int version, short compression, int channels)
{
    int each = format == 'ima4' ? 64 : 1, bytes = (format == 'ima4' ? 34 : 1) * channels;
    long units = PACKETS * 64 / each, chunk = CHUNK * 64 / each, stride = chunk * bytes + GAP;
    Handle store = NewHandle(units / chunk * stride), ref = NULL;
    memset(*store, 0x7b, GetHandleSize(store));
    for (long k = 0; k < units; ++k) {
        unsigned char *p = (unsigned char *)*store + k / chunk * stride + k % chunk * bytes;
        for (int c = 0; c < channels; ++c) {
            if (format == 'ima4') ima4(p + 34 * c, k * 64, c);
            else p[c] = ulaw(tone(k, c));
        }
    }
    PtrToHand(&store, &ref, sizeof(store));
    Movie movie = NewMovie(newMovieActive);
    SetMovieTimeScale(movie, 22050);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, SoundMediaType, 22050, ref, HandleDataHandlerSubType);
    SoundDescriptionV1Handle d =
        (SoundDescriptionV1Handle)NewHandleClear(version ? sizeof(SoundDescriptionV1) : sizeof(SoundDescription));
    SoundDescription *s = &(*d)->desc;
    s->descSize = GetHandleSize((Handle)d);
    s->dataFormat = format;
    s->dataRefIndex = 1;
    s->version = version;
    s->numChannels = channels;
    s->sampleSize = 16;
    s->compressionID = compression;
    s->sampleRate = rate22050hz;
    if (version) {
        (*d)->samplesPerPacket = each;
        (*d)->bytesPerPacket = bytes / channels;
        (*d)->bytesPerFrame = bytes;
        (*d)->bytesPerSample = 2;
    }
    BeginMediaEdits(media);
    int err = 0;
    for (long k = 0; k < units / chunk && !err; ++k)
        err = AddMediaSampleReference(media, k * stride, chunk * bytes, 1, (SampleDescriptionHandle)d, chunk * each, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
    printf("-- %s: added %d\n", name, err);
    about("built", movie, channels);
    Handle saved = NewHandle(0);
    Movie reopened = NULL;
    PutMovieIntoHandle(movie, saved);
    printf("reopened %d\n", NewMovieFromHandle(&reopened, saved, newMovieActive, NULL));
    if (reopened) about("reopened", reopened, channels);
}

/* Movies written by QuickTime 7 often have a version 1 description with nothing filled in for plain 16-bit sound. */
static void empty_fields(OSType format)
{
    enum { FRAMES = PACKETS * 64 };
    Handle store = NewHandle(FRAMES * 4), ref = NULL;
    for (long k = 0; k < FRAMES * 2; ++k) ((UInt16 *)*store)[k] = CFSwapInt16HostToBig((UInt16)tone(k / 2, k & 1));
    PtrToHand(&store, &ref, sizeof(store));
    Movie movie = NewMovie(newMovieActive), reopened = NULL;
    SetMovieTimeScale(movie, 22050);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, SoundMediaType, 22050, ref, HandleDataHandlerSubType);
    SoundDescriptionV1Handle d = (SoundDescriptionV1Handle)NewHandleClear(sizeof(SoundDescriptionV1));
    SoundDescription *s = &(*d)->desc;
    s->descSize = sizeof(SoundDescriptionV1);
    s->dataFormat = format;
    s->dataRefIndex = 1;
    s->version = 1;
    s->numChannels = 2;
    s->sampleSize = 16;
    s->sampleRate = rate22050hz;
    BeginMediaEdits(media);
    AddMediaSampleReference(media, 0, FRAMES * 4, 1, (SampleDescriptionHandle)d, FRAMES, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, FRAMES, fixed1);
    Handle saved = NewHandle(0);
    PutMovieIntoHandle(movie, saved);
    for (long k = 0; k + 20 < GetHandleSize(saved); ++k) {
        UInt32 *p = (UInt32 *)(*saved + k);
        if (p[0] != EndianU32_NtoB('stsz')) continue;
        p[2] = EndianU32_NtoB(1);
        p[3] = EndianU32_NtoB(FRAMES);
    }
    for (long k = 0; k + 20 < GetHandleSize(saved); ++k) {
        UInt32 *p = (UInt32 *)(*saved + k);
        if (p[0] == EndianU32_NtoB('stts')) p[3] = EndianU32_NtoB(FRAMES), p[4] = EndianU32_NtoB(1);
        if (p[0] == EndianU32_NtoB('stsc')) p[4] = EndianU32_NtoB(FRAMES);
    }
    printf("-- empty fields reopened %d\n", NewMovieFromHandle(&reopened, saved, newMovieActive, NULL));
    media = GetTrackMedia(GetMovieIndTrack(reopened, 1));
    printf("%ld samples, %ld bytes\n ", GetMediaSampleCount(media), GetMediaDataSize(media, 0, FRAMES));
    levels(reopened, 2);
}

int main(void)
{
    EnterMovies();
    go("ima4, one channel", 'ima4', 1, fixedCompression, 1);
    go("ima4, two channels", 'ima4', 1, fixedCompression, 2);
    go("ima4, old description", 'ima4', 0, fixedCompression, 1);
    go("ima4, old description, two channels", 'ima4', 0, 0, 2);
    go("u-law, old description", 'ulaw', 0, 0, 1);
    go("u-law, old description, two channels", 'ulaw', 0, 0, 2);
    empty_fields('NONE');
    empty_fields('twos');
    ExitMovies();
    return 0;
}
