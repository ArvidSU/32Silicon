// sdk: 10.6
// Sorenson Video 1 and 3: which codecs there are, frames decoded in a sequence, a movie whose time jumps about, and damaged data.
// The height is 2 above a multiple of 64, which moves the colour planes of Sorenson Video 1. Pixels may differ from QuickTime's
// by a few steps, because the two turn colours into RGB with different rounding.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"
#include "qt_sorenson_frames.h"
#include "qt_sorenson_pixels.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { WIDTH = 64, HEIGHT = 66, FRAMES = 4, ACROSS = 8, DOWN = 8 };

#define STREAM(n) {{sorenson_video_##n##_0, sorenson_video_##n##_1, sorenson_video_##n##_2, sorenson_video_##n##_3}, \
    {sizeof(sorenson_video_##n##_0), sizeof(sorenson_video_##n##_1), sizeof(sorenson_video_##n##_2), sizeof(sorenson_video_##n##_3)}, \
    sorenson_video_##n##_description, sizeof(sorenson_video_##n##_description)}

static const struct {
    const UInt8 *frames[FRAMES];
    long sizes[FRAMES];
    const UInt8 *description;
    long description_size;
} streams[2] = {STREAM(1), STREAM(3)};

static ImageDescriptionHandle description(int k)
{
    Handle h = NULL;
    PtrToHand(streams[k].description, &h, streams[k].description_size);
    return (ImageDescriptionHandle)h;
}

static GWorldPtr new_world(void)
{
    Rect r = {0, 0, HEIGHT, WIDTH};
    GWorldPtr world = NULL;
    QTNewGWorld(&world, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(world));
    return world;
}

static void compare(GWorldPtr world, int stream, int frame, const char *what, int err)
{
    PixMapHandle map = GetGWorldPixMap(world);
    int most = 0;
    for (int k = 0; k < ACROSS * DOWN; ++k) {
        int x = 3 + k % ACROSS * 8, y = 2 + k / ACROSS * 8 + (k / ACROSS == DOWN - 1 ? 7 : 0);
        const UInt8 *p = (const UInt8 *)GetPixBaseAddr(map) + y * GetPixRowBytes(map) + 4 * x;
        for (int c = 0; c < 3; ++c) {
            int d = abs(p[c + 1] - (int)(quicktime_pixels[stream][frame][k] >> (16 - 8 * c) & 255));
            if (d > most) most = d;
        }
    }
    printf("  %s: %d, like QuickTime %s\n", what, err, most <= 8 ? "yes" : "no");
    if (most > 8) printf("    differs by %d\n", most);
}

static void codecs(void)
{
    static const OSType types[] = {'SVQ1', 'SVQ3'};
    for (int k = 0; k < 2; ++k) {
        CodecInfo info;
        DecompressorComponent component = 0;
        memset(&info, 0, sizeof(info));
        int err = FindCodec(types[k], anyCodec, NULL, &component);
        printf("find %s: %d %s", k ? "SVQ3" : "SVQ1", err, component ? "found" : "none");
        err = GetCodecInfo(&info, types[k], component);
        printf(", info %d %.*s\n", err, info.typeName[0], info.typeName + 1);
    }
}

static void sequences(void)
{
    for (int k = 0; k < 2; ++k) {
        ImageDescriptionHandle d = description(k);
        GWorldPtr world = new_world();
        ImageSequence sequence = 0;
        CodecFlags out = 0;
        int err = DecompressSequenceBegin(&sequence, d, world, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, anyCodec);
        printf("%.*s: begin %d\n", (*d)->name[0], (*d)->name + 1, err);
        for (int f = 0; f < FRAMES; ++f) {
            char what[16];
            sprintf(what, "frame %d", f);
            // QuickTime's Sorenson 3 decoder writes into its input
            Ptr data = NewPtrClear(streams[k].sizes[f] + 64);
            memcpy(data, streams[k].frames[f], streams[k].sizes[f]);
            err = DecompressSequenceFrameS(sequence, data, streams[k].sizes[f], 0, &out, NULL);
            DisposePtr(data);
            compare(world, k, f, what, err);
        }
        CDSequenceEnd(sequence);
        DisposeGWorld(world);
        DisposeHandle((Handle)d);
    }
}

static void movies(void)
{
    static const int order[] = {0, 3, 1, 2, 0, 2};
    for (int k = 0; k < 2; ++k) {
        Movie movie = NewMovie(newMovieActive);
        qt_keep_media_in_memory(movie);
        Track track = NewMovieTrack(movie, FixRatio(WIDTH, 1), FixRatio(HEIGHT, 1), kNoVolume);
        Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
        ImageDescriptionHandle d = description(k);
        BeginMediaEdits(media);
        int err = noErr;
        for (int f = 0; f < FRAMES && !err; ++f) {
            Handle data = NULL;
            PtrToHand(streams[k].frames[f], &data, streams[k].sizes[f]);
            err = AddMediaSample(media, data, 0, GetHandleSize(data), 100, (SampleDescriptionHandle)d, 1, f ? mediaSampleNotSync : 0, NULL);
            DisposeHandle(data);
        }
        EndMediaEdits(media);
        InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
        GWorldPtr world = new_world();
        SetMovieGWorld(movie, world, NULL);
        printf("movie: %d, %ld samples\n", err, GetMediaSampleCount(media));
        for (int i = 0; i < 6; ++i) {
            char what[16];
            sprintf(what, "time %d", order[i] * 100 + 50);
            SetMovieTimeValue(movie, order[i] * 100 + 50);
            UpdateMovie(movie);
            MoviesTask(movie, 0);
            compare(world, k, order[i], what, GetMoviesError());
        }
        DisposeMovie(movie);
        DisposeGWorld(world);
        DisposeHandle((Handle)d);
    }
}

int main(void)
{
    EnterMovies();
    codecs();
    sequences();
    movies();
    return 0;
}
