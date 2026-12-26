// sdk: 10.6
// The video formats of older movies: Animation, Cinepak, Video and Graphics at every depth, decoded frame by frame with
// key and difference frames, in a sequence and from a movie whose time jumps about. The frames were compressed by
// Mac OS X 10.7.5 and the expected pixels are its own.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"
#include "qt_old_video_frames.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { WIDTH = 28, HEIGHT = 12 };

static const struct {
    OSType type;
    int depth;
    const UInt8 *frames[3];
    long sizes[3];
} streams[] = {
    {'rle ', 32, {animation_32_0, animation_32_1, animation_32_2}, {sizeof(animation_32_0), sizeof(animation_32_1), sizeof(animation_32_2)}},
    {'rle ', 24, {animation_24_0, animation_24_1, animation_24_2}, {sizeof(animation_24_0), sizeof(animation_24_1), sizeof(animation_24_2)}},
    {'rle ', 16, {animation_16_0, animation_16_1, animation_16_2}, {sizeof(animation_16_0), sizeof(animation_16_1), sizeof(animation_16_2)}},
    {'rle ', 8, {animation_8_0, animation_8_1, animation_8_2}, {sizeof(animation_8_0), sizeof(animation_8_1), sizeof(animation_8_2)}},
    {'rle ', 4, {animation_4_0, animation_4_1, animation_4_2}, {sizeof(animation_4_0), sizeof(animation_4_1), sizeof(animation_4_2)}},
    {'rle ', 2, {animation_2_0, animation_2_1, animation_2_2}, {sizeof(animation_2_0), sizeof(animation_2_1), sizeof(animation_2_2)}},
    {'rle ', 1, {animation_1_0}, {sizeof(animation_1_0)}},
    {'rle ', 40, {animation_40_0, animation_40_1, animation_40_2}, {sizeof(animation_40_0), sizeof(animation_40_1), sizeof(animation_40_2)}},
    {'cvid', 24, {cinepak_24_0, cinepak_24_1, cinepak_24_2}, {sizeof(cinepak_24_0), sizeof(cinepak_24_1), sizeof(cinepak_24_2)}},
    {'cvid', 40, {cinepak_40_0, cinepak_40_1, cinepak_40_2}, {sizeof(cinepak_40_0), sizeof(cinepak_40_1), sizeof(cinepak_40_2)}},
    {'rpza', 16, {video_16_0, video_16_1, video_16_2}, {sizeof(video_16_0), sizeof(video_16_1), sizeof(video_16_2)}},
    {'smc ', 8, {graphics_8_0, graphics_8_1, graphics_8_2}, {sizeof(graphics_8_0), sizeof(graphics_8_1), sizeof(graphics_8_2)}},
    {'smc ', 40, {graphics_40_0, graphics_40_1, graphics_40_2}, {sizeof(graphics_40_0), sizeof(graphics_40_1), sizeof(graphics_40_2)}},
};

static const char *name(OSType t)
{
    static char s[5];
    for (int k = 0; k < 4; ++k) s[k] = (char)(t >> (24 - 8 * k));
    return s;
}

static ImageDescriptionHandle description(OSType type, int depth)
{
    int colours = depth == 2 || depth == 4 ? 1 << depth : 0;
    long size = sizeof(ImageDescription) + (colours ? 8 + 8 * colours : 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(size);
    (*d)->idSize = size;
    (*d)->cType = type;
    (*d)->width = WIDTH;
    (*d)->height = HEIGHT;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = depth;
    (*d)->clutID = colours ? 0 : depth <= 8 || depth > 32 ? depth : -1;
    if (colours) {
        CTabPtr table = (CTabPtr)((Ptr)*d + sizeof(ImageDescription));
        table->ctSize = colours - 1;
        for (int k = 0; k < colours; ++k) {
            table->ctTable[k].value = k;
            table->ctTable[k].rgb.red = 0x0f0f * k;
            table->ctTable[k].rgb.green = 0xffff - 0x0f0f * k;
            table->ctTable[k].rgb.blue = k & 1 ? 0xffff : 0;
        }
    }
    return d;
}

static GWorldPtr new_world(void)
{
    Rect r = {0, 0, HEIGHT, WIDTH};
    GWorldPtr world = NULL;
    QTNewGWorld(&world, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(world));
    return world;
}

static UInt32 pixel(GWorldPtr world, int x, int y)
{
    PixMapHandle map = GetGWorldPixMap(world);
    return CFSwapInt32BigToHost(*(UInt32 *)(GetPixBaseAddr(map) + y * GetPixRowBytes(map) + 4 * x)) & 0xffffff;
}

static void show(GWorldPtr world, const char *what, int err)
{
    UInt32 sum = 0;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) sum = sum * 31 + pixel(world, x, y);
    printf("  %s err %d sum %08lx:", what, err, (unsigned long)sum);
    static const int at[][2] = {{1, 0}, {3, 4}, {9, 6}, {14, 6}, {19, 6}, {12, 10}, {23, 9}, {25, 9}};
    for (int k = 0; k < 8; ++k) printf(" %06lx", (unsigned long)pixel(world, at[k][0], at[k][1]));
    printf("\n");
}

static void sequences(void)
{
    for (unsigned k = 0; k < sizeof(streams) / sizeof(streams[0]); ++k) {
        ImageDescriptionHandle d = description(streams[k].type, streams[k].depth);
        GWorldPtr world = new_world();
        ImageSequence sequence = 0;
        CodecFlags out = 0;
        int err = DecompressSequenceBegin(&sequence, d, world, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, anyCodec);
        printf("%s %d: begin %d\n", name(streams[k].type), streams[k].depth, err);
        for (int f = 0; f < 3 && streams[k].frames[f]; ++f) {
            char what[16];
            sprintf(what, "frame %d", f);
            err = DecompressSequenceFrameS(sequence, (Ptr)streams[k].frames[f], streams[k].sizes[f], 0, &out, NULL);
            show(world, what, err);
        }
        CDSequenceEnd(sequence);
        DisposeGWorld(world);
        DisposeHandle((Handle)d);
    }
}

static void movies(void)
{
    static const int order[] = {0, 2, 1, 0, 1, 2};
    for (unsigned k = 0; k < sizeof(streams) / sizeof(streams[0]); ++k) {
        int depth = streams[k].depth, grey = streams[k].type != 'rle ';
        if (depth != 16 && depth != (grey ? 40 : 24)) continue;
        Movie movie = NewMovie(newMovieActive);
        qt_keep_media_in_memory(movie);
        Track track = NewMovieTrack(movie, FixRatio(WIDTH, 1), FixRatio(HEIGHT, 1), kNoVolume);
        Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
        ImageDescriptionHandle d = description(streams[k].type, streams[k].depth);
        BeginMediaEdits(media);
        int err = noErr;
        for (int f = 0; f < 3 && !err; ++f) {
            Handle data = NULL;
            PtrToHand(streams[k].frames[f], &data, streams[k].sizes[f]);
            err = AddMediaSample(media, data, 0, GetHandleSize(data), 100, (SampleDescriptionHandle)d, 1,
                                 f ? mediaSampleNotSync : 0, NULL);
            DisposeHandle(data);
        }
        EndMediaEdits(media);
        InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
        GWorldPtr world = new_world();
        SetMovieGWorld(movie, world, NULL);
        printf("movie of %s %d: %d, %ld samples\n", name(streams[k].type), streams[k].depth, err, GetMediaSampleCount(media));
        for (int i = 0; i < 6; ++i) {
            char what[16];
            sprintf(what, "time %d", order[i] * 100 + 50);
            SetMovieTimeValue(movie, order[i] * 100 + 50);
            UpdateMovie(movie);
            MoviesTask(movie, 0);
            show(world, what, GetMoviesError());
        }
        DisposeMovie(movie);
        DisposeGWorld(world);
        DisposeHandle((Handle)d);
    }
}

int main(void)
{
    EnterMovies();
    sequences();
    movies();
    return 0;
}
