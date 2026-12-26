#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "qt_decls.h"

extern OSErr AddMediaSample2(Media theMedia, const UInt8 *dataIn, ByteCount size, TimeValue64 decodeDurationPerSample,
                             TimeValue64 displayOffset, SampleDescriptionHandle sampleDescriptionH,
                             ItemCount numberOfSamples, UInt32 sampleFlags, TimeValue64 *sampleDecodeTimeOut);

extern void SetMovieTimeScale(Movie theMovie, TimeScale timeScale);

enum { WIDTH = 128, HEIGHT = 96, FRAMES = 30, KEY_RATE = 10 };

static void code_color(int k, unsigned char *rgb)
{
    rgb[0] = (unsigned char)(20 + 40 * (k % 6));
    rgb[1] = (unsigned char)(20 + 40 * (k / 6 % 5));
    rgb[2] = 128;
}

static void fill(GWorldPtr gw, const unsigned char *rgb)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    unsigned char *base = (unsigned char *)GetPixBaseAddr(pm);
    long rb = GetPixRowBytes(pm) & 0x3FFF;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            unsigned char *p = base + y * rb + 4 * x;
            p[0] = 0xFF;
            memcpy(p + 1, rgb, 3);
        }
}

static int frame_shown(GWorldPtr gw)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    const unsigned char *p =
        (const unsigned char *)GetPixBaseAddr(pm) + (HEIGHT / 2) * (GetPixRowBytes(pm) & 0x3FFF) + 4 * (WIDTH / 2);
    int best = -1, distance = 1 << 30;
    for (int k = 0; k < FRAMES; ++k) {
        unsigned char rgb[3];
        code_color(k, rgb);
        int d = abs(p[1] - rgb[0]) + abs(p[2] - rgb[1]) + abs(p[3] - rgb[2]);
        if (d < distance) {
            distance = d;
            best = k;
        }
    }
    return distance < 45 ? best : -1;
}

/* longest: the most frames from one key frame to the next, or to the end */
struct keys {
    int count, first, longest;
};

static Movie encoded_movie(CodecType type, CodecQ temporal, struct keys *keys)
{
    Rect r = {0, 0, HEIGHT, WIDTH};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    PixMapHandle pm = GetGWorldPixMap(gw);
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
    ImageSequence seq = 0;
    OSErr err = CompressSequenceBegin(&seq, pm, NULL, &r, NULL, 32, type, anyCodec, codecHighQuality, temporal,
                                      KEY_RATE, NULL, 0, desc);
    if (err) {
        printf("compress begin %d\n", err);
        return NULL;
    }
    long max = 0;
    GetMaxCompressionSize(pm, &r, 32, codecHighQuality, type, anyCodec, &max);
    Handle data = NewHandle(max > 0 ? max : WIDTH * HEIGHT * 8);
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    SetMovieTimeScale(movie, 30);
    Track track = NewMovieTrack(movie, WIDTH << 16, HEIGHT << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 30, NULL, 0);
    BeginMediaEdits(media);
    memset(keys, 0, sizeof(*keys));
    int since = 0;
    for (int k = 0; k < FRAMES && !err; ++k) {
        unsigned char rgb[3];
        code_color(k, rgb);
        fill(gw, rgb);
        long size = 0;
        UInt8 similarity = 0;
        HLock(data);
        err = CompressSequenceFrame(seq, pm, &r, 0, *data, &size, &similarity, NULL);
        HUnlock(data);
        if (!err) {
            if (!similarity) {
                ++keys->count;
                if (!k) keys->first = 1;
                since = 0;
            }
            if (++since > keys->longest) keys->longest = since;
            err = AddMediaSample(media, data, 0, size, 1, (SampleDescriptionHandle)desc, 1,
                                 similarity ? mediaSampleNotSync : 0, NULL);
        }
    }
    CDSequenceEnd(seq);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, FRAMES, 0x10000);
    DisposeGWorld(gw);
    if (err) printf("compress frames %d\n", err);
    return movie;
}

static int show(Movie movie, GWorldPtr gw, TimeValue t)
{
    SetMovieTimeValue(movie, t);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    return frame_shown(gw);
}

static void check_order(const char *label, Movie movie)
{
    Rect r = {0, 0, HEIGHT, WIDTH};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    SetMovieGWorld(movie, gw, NULL);
    int forward = 0, backward = 0, jumps = 0;
    for (int k = 0; k < FRAMES; ++k) forward += show(movie, gw, k) == k;
    for (int k = FRAMES - 1; k >= 0; --k) backward += show(movie, gw, k) == k;
    static const int order[] = {17, 3, 29, 4, 12, 11, 25, 0, 19, 18, 9, 21};
    for (unsigned k = 0; k < sizeof(order) / sizeof(order[0]); ++k) jumps += show(movie, gw, order[k]) == order[k];
    printf("%s: forward %d/%d, backward %d/%d, jumps %d/%d\n", label, forward, FRAMES, backward, FRAMES, jumps,
           (int)(sizeof(order) / sizeof(order[0])));
    SetMovieGWorld(movie, NULL, NULL);
    DisposeGWorld(gw);
}

static Movie saved_copy(Movie movie, const char *path)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, &ref, &type);
    CFRelease(text);
    Movie flat = FlattenMovieDataToDataRef(movie, flattenAddMovieToDataFork, ref, type, 'TVOD', 0,
                                           createMovieFileDeleteCurFile);
    if (flat) DisposeMovie(flat);
    Movie again = NULL;
    OSErr err = NewMovieFromDataRef(&again, newMovieActive, NULL, ref, type);
    return err ? NULL : again;
}

static void temporal(CodecType type, const char *name, CodecQ quality, const char *dir)
{
    struct keys keys;
    Movie movie = encoded_movie(type, quality, &keys);
    if (!movie) return;
    /* the rate is a maximum: the hardware encoder adds key frames of its own at times, when other programs use it too */
    if (quality) {
        printf("%s: starts with a key frame %d, no more than %d apart %d, other frames between them %d\n", name, keys.first,
               KEY_RATE, keys.longest <= KEY_RATE, keys.count < FRAMES);
    } else {
        printf("%s: %d key frames in %d\n", name, keys.count, FRAMES);
    }
    check_order(name, movie);
    char path[1024];
    snprintf(path, sizeof(path), "%s/qt-temporal-%s.mov", dir, name);
    Movie again = saved_copy(movie, path);
    Media media = again ? GetTrackMedia(GetMovieIndTrack(again, 1)) : NULL;
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
    if (media) GetMediaSampleDescription(media, 1, (SampleDescriptionHandle)desc);
    OSType stored = media && GetHandleSize((Handle)desc) >= 8 ? (*desc)->cType : 0;
    qt_print_type(name, stored);
    if (again) {
        char label[64];
        snprintf(label, sizeof(label), "%s from the file", name);
        check_order(label, again);
        DisposeMovie(again);
    }
    DisposeMovie(movie);
    unlink(path);
}

static void display_order(void)
{
    static const unsigned char argb[3][4] = {{0xFF, 0xFF, 0, 0}, {0xFF, 0, 0xFF, 0}, {0xFF, 0, 0, 0xFF}};
    static const TimeValue64 offsets[3] = {1, 2, 0};
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    SetMovieTimeScale(movie, 30);
    Track track = NewMovieTrack(movie, 4 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 30, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 4;
    (*d)->height = 2;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    OSErr err = noErr;
    for (int k = 0; k < 3 && !err; ++k) {
        UInt8 frame[32];
        for (int p = 0; p < 8; ++p) memcpy(frame + 4 * p, argb[k], 4);
        err = AddMediaSample2(media, frame, 32, 1, offsets[k], (SampleDescriptionHandle)d, 1, 0, NULL);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 1, 3, 0x10000);
    Rect r = {0, 0, 2, 4};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    SetMovieGWorld(movie, gw, NULL);
    printf("display offsets: samples %d, movie times 0 1 2 show", err);
    for (int t = 0; t < 3; ++t) {
        SetMovieTimeValue(movie, t);
        UpdateMovie(movie);
        MoviesTask(movie, 0);
        PixMapHandle pm = GetGWorldPixMap(gw);
        const unsigned char *p = (const unsigned char *)GetPixBaseAddr(pm) + 4;
        printf(" %s", p[1] > 200 ? "red" : p[2] > 200 ? "green" : p[3] > 200 ? "blue" : "other");
    }
    printf("\n");
    DisposeGWorld(gw);
    DisposeMovie(movie);
}

int main(void)
{
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
    EnterMovies();
    static const CodecType hevc[] = {'hvc1', 'hev1'};
    for (int k = 0; k < 2; ++k) {
        CompressorComponent compressor = 0;
        DecompressorComponent decompressor = 0;
        OSErr err = FindCodec(hevc[k], anyCodec, &compressor, &decompressor);
        printf("%c%c%c%c: find %d, decompressor %d\n", (char)(hevc[k] >> 24), (char)(hevc[k] >> 16),
               (char)(hevc[k] >> 8), (char)hevc[k], err, decompressor != 0);
    }
    temporal('avc1', "avc1", codecHighQuality, dir);
    temporal('hvc1', "hvc1", codecHighQuality, dir);
    temporal('png ', "png", 0, dir);
    display_order();
    ExitMovies();
    return 0;
}
