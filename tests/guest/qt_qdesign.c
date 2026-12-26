// sdk: 10.6
// QDesign Music 1 and 2: a movie's sound against what QuickTime decodes, seeking, the Sound Manager's converter, and damaged data.
// QuickTime plays noise for a damaged packet or without the right settings, 32Silicon silence; only their length is compared.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"
#include "qt_qdesign_clips.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

struct clip {
    const char *name;
    OSType format;
    const UInt8 *wave, *data;
    const SInt16 *want;
    int wave_size, packet, frames, channels, rate, packets, wanted;
};

static const struct clip clips[] = {
    {"QDesign Music 2", 'QDM2', second_wave, second_data, second_want, sizeof(second_wave), 278, 4096, 2, 44100, 5, sizeof(second_want) / 4},
    {"QDesign Music 1", 'QDMC', first_wave, first_data, first_want, sizeof(first_wave), 160, 4096, 1, 22050, 4, sizeof(first_want) / 2},
};

static Movie movie_of(const struct clip *c, const UInt8 *data)
{
    AudioStreamBasicDescription a = {c->rate, c->format, 0, c->packet, c->frames, 0, c->channels, 0, 0};
    SoundDescriptionHandle description = NULL;
    QTSoundDescriptionCreate(&a, NULL, 0, (void *)c->wave, c->wave_size, kQTSoundDescriptionKind_Movie_LowestPossibleVersion, &description);
    Handle bytes = NULL;
    PtrToHand(data, &bytes, c->packets * c->packet);
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, SoundMediaType, c->rate, NULL, 0);
    BeginMediaEdits(media);
    int err = AddMediaSample(media, bytes, 0, c->packets * c->packet, 1, (SampleDescriptionHandle)description, c->packets * c->frames, 0, NULL);
    EndMediaEdits(media);
    if (!err) err = InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
    if (err) printf("movie %d\n", err);
    DisposeHandle(bytes);
    DisposeHandle((Handle)description);
    return movie;
}

static long extract(const struct clip *c, Movie movie, int start, SInt16 *pcm, long room)
{
    MovieAudioExtractionRef x = NULL;
    AudioStreamBasicDescription f = {c->rate, kAudioFormatLinearPCM, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked,
                                     2 * c->channels, 1, 2 * c->channels, c->channels, 16, 0};
    TimeRecord t = {{start, 0}, 600, NULL};
    UInt32 flags = 0;
    long at = 0;
    int err = MovieAudioExtractionBegin(movie, 0, &x);
    if (!err) err = MovieAudioExtractionSetProperty(x, kQTPropertyClass_MovieAudioExtraction_Audio, kQTMovieAudioExtractionAudioPropertyID_AudioStreamBasicDescription, sizeof(f), &f);
    if (!err) err = MovieAudioExtractionSetProperty(x, kQTPropertyClass_MovieAudioExtraction_Movie, kQTMovieAudioExtractionMoviePropertyID_CurrentTime, sizeof(t), &t);
    while (!err && at < room && !(flags & kQTMovieAudioExtractionComplete)) {
        UInt32 n = room - at < 1000 ? room - at : 1000;
        AudioBufferList list = {1, {{c->channels, n * 2 * c->channels, pcm + at * c->channels}}};
        err = MovieAudioExtractionFillBuffer(x, &n, &list, &flags);
        if (!n) break;
        at += n;
    }
    if (err) printf("extraction %d\n", err);
    MovieAudioExtractionEnd(x);
    return at;
}

static int apart(const SInt16 *a, const SInt16 *b, long count)
{
    int most = 0;
    for (long k = 0; k < count; ++k)
        if (abs(a[k] - b[k]) > most) most = abs(a[k] - b[k]);
    return most;
}

static const char *close_to(int difference) { return difference <= 2 ? "same" : "different"; }

static int apart_from_wanted(const struct clip *c, const SInt16 *pcm, long frames)
{
    int most = 0;
    for (long k = 0; k < c->wanted && k * 61 < frames; ++k) {
        int d = apart(pcm + k * 61 * c->channels, c->want + k * c->channels, c->channels);
        if (d > most) most = d;
    }
    return most;
}

static void movie(const struct clip *c)
{
    long room = (c->packets + 2) * c->frames;
    SInt16 *whole = calloc(room, 2 * c->channels), *part = calloc(room, 2 * c->channels);
    Movie m = movie_of(c, c->data);
    long frames = extract(c, m, 0, whole, room);
    printf("  movie: %ld frames, %s as QuickTime's\n", frames, close_to(apart_from_wanted(c, whole, frames)));
    for (int start = 20; start < 420; start += 180) {
        long first = (long)start * c->rate / 600, got = extract(c, m, start, part, room);
        printf("  from %d: %ld frames, %s as in one go\n", start, got, close_to(apart(part, whole + first * c->channels, (frames - first < got ? frames - first : got) * c->channels)));
    }
    DisposeMovie(m);

    UInt8 *damaged = malloc(c->packets * c->packet);
    memcpy(damaged, c->data, c->packets * c->packet);
    for (int k = 20; k < 60; ++k) damaged[c->packet + k] ^= 0x5a;
    m = movie_of(c, damaged);
    memset(part, 0, room * 2 * c->channels);
    long got = extract(c, m, 0, part, room);
    printf("  with a damaged packet: %ld frames, %s before it\n", got, close_to(apart(part, whole, (c->frames - 600) * c->channels)));
    DisposeMovie(m);
    free(damaged);
    free(whole);
    free(part);
}

static void converter(const struct clip *c, const UInt8 *settings, const char *name, int step)
{
    SoundComponentData in = {0, c->format, c->channels, 16, (UnsignedFixed)c->rate << 16, 0, 0, 0}, out = {0, k16BitNativeEndianFormat, c->channels, 16, (UnsignedFixed)c->rate << 16, 0, 0, 0};
    SoundConverter converter = NULL;
    int err = SoundConverterOpen(&in, &out, &converter);
    printf("  converter %s: open %d", name, err);
    if (err) {
        printf("\n");
        return;
    }
    if (settings) printf(", settings %d", (int)SoundConverterSetInfo(converter, siDecompressionParams, (void *)settings));
    unsigned long frames = 0, from = 0, to = 0, total = 0;
    err = SoundConverterGetBufferSizes(converter, 2 * c->frames * 2 * c->channels, &frames, &from, &to);
    printf(", sizes %d %lu %lu %lu, begin %d", err, frames, from, to, (int)SoundConverterBeginConversion(converter));
    SInt16 *pcm = calloc((c->packets + 2) * c->frames, 2 * c->channels);
    for (int k = 0; k < c->packets; k += step) {
        int n = c->packets - k < step ? c->packets - k : step;
        err = SoundConverterConvertBuffer(converter, c->data + k * c->packet, n, pcm + total * c->channels, &frames, &to);
        if (err || to != frames * 2 * c->channels) printf(", convert %d %lu %lu", err, frames, to);
        total += frames;
    }
    err = SoundConverterEndConversion(converter, pcm + total * c->channels, &frames, &to);
    printf(", end %d %lu %lu: %lu frames", err, frames, to, total);
    if (settings == c->wave) printf(", %s as QuickTime's", close_to(apart_from_wanted(c, pcm, total)));
    printf("\n");
    SoundConverterClose(converter);
    free(pcm);
}

int main(void)
{
    EnterMovies();
    for (int k = 0; k < 2; ++k) {
        const struct clip *c = &clips[k];
        printf("%s\n", c->name);
        movie(c);
        converter(c, c->wave, "in one go", c->packets);
        converter(c, c->wave, "packet by packet", 1);
        converter(c, clips[1 - k].wave, "with the other's settings", 1);
        converter(c, NULL, "without settings", 1);
    }
    return 0;
}
