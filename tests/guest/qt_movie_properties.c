// sdk: 10.6
// What movies, tracks and their media handlers say about their properties (type, size and what can be done with them),
// how the aperture mode of a movie reaches its tracks, and which sound properties a silent movie has. Expected results
// are those of Mac OS X 10.7.5.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static const char *code(OSType t)
{
    static char s[8][5];
    static int next;
    char *r = s[next++ & 7];
    for (int k = 0; k < 4; ++k) r[k] = t ? (char)(t >> (24 - 8 * k)) : '.';
    return r;
}

static Movie picture_movie(void)
{
    static UInt32 frame[8 * 8];
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, FixRatio(8, 1), FixRatio(8, 1), kNoVolume);
    Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = kRawCodecType;
    (*d)->width = (*d)->height = 8;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle data = NULL;
    PtrToHand(frame, &data, sizeof(frame));
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, sizeof(frame), 600, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 600, fixed1);
    return movie;
}

static int add_sound(Movie movie)
{
    static SInt16 tone[4410];
    for (int k = 0; k < 4410; ++k) tone[k] = (SInt16)(k * 90);
    Track track = NewMovieTrack(movie, 0, 0, kFullVolume);
    Media media = NewTrackMedia(track, SoundMediaType, 44100, NULL, 0);
    SoundDescriptionHandle d = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*d)->descSize = sizeof(SoundDescription);
    (*d)->dataFormat = k16BitLittleEndianFormat;
    (*d)->numChannels = 1;
    (*d)->sampleSize = 16;
    (*d)->sampleRate = 44100u << 16;
    Handle data = NULL;
    PtrToHand(tone, &data, sizeof(tone));
    BeginMediaEdits(media);
    int err = AddMediaSample(media, data, 0, sizeof(tone), 1, (SampleDescriptionHandle)d, 4410, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, GetMediaDuration(media), fixed1);
    return err;
}

static const struct {
    OSType group, id;
    const char *name;
    int movie_only;
} properties[] = {
    {kQTPropertyClass_Audio, kQTAudioPropertyID_Gain, "gain", 1},
    {kQTPropertyClass_Audio, kQTAudioPropertyID_Mute, "mute", 0},
    {kQTPropertyClass_Audio, kQTAudioPropertyID_Balance, "balance", 0},
    {kQTPropertyClass_Audio, kQTAudioPropertyID_SummaryChannelLayout, "summary layout", 0},
    {kQTPropertyClass_Audio, kQTAudioPropertyID_SummaryASBD, "summary format", 0},
    {kQTPropertyClass_Audio, kQTAudioPropertyID_DeviceASBD, "device format", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_Hue, "hue", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_Saturation, "saturation", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_Brightness, "brightness", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_Contrast, "contrast", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, "aperture mode", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_HasApertureModeDimensions, "has apertures", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_ClassicDimensions, "classic size", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_CleanApertureDimensions, "clean size", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_ProductionApertureDimensions, "production size", 0},
    {kQTPropertyClass_Visual, kQTVisualPropertyID_EncodedPixelsDimensions, "encoded size", 0},
};

static void info(const char *whose, const char *name, int err, OSType type, ByteCount size, UInt32 flags)
{
    printf("%s %s: %d %s %lu %lx\n", whose, name, err, code(type), (unsigned long)size, (unsigned long)flags);
}

static void descriptions(Movie movie)
{
    Track track = GetMovieIndTrack(movie, 1);
    for (unsigned k = 0; k < sizeof(properties) / sizeof(properties[0]); ++k) {
        OSType type = 0;
        ByteCount size = 0;
        UInt32 flags = 0;
        int err = QTGetMoviePropertyInfo(movie, properties[k].group, properties[k].id, &type, &size, &flags);
        info("movie", properties[k].name, err, type, size, flags);
        if (properties[k].movie_only) continue;
        type = 0, size = 0, flags = 0;
        err = QTGetTrackPropertyInfo(track, properties[k].group, properties[k].id, &type, &size, &flags);
        info("track", properties[k].name, err, type, size, flags);
    }
}

static void sound_properties(Movie movie)
{
    static const struct {
        OSType id;
        const char *name;
    } list[] = {{kQTAudioPropertyID_Balance, "balance"},
                {kQTAudioPropertyID_SummaryChannelLayout, "summary layout"},
                {kQTAudioPropertyID_SummaryASBD, "summary format"}};
    for (int k = 0; k < 3; ++k) {
        UInt32 value[32] = {0};
        OSType type = 0;
        ByteCount size = 0, used = 0;
        UInt32 flags = 0;
        int err = QTGetMoviePropertyInfo(movie, kQTPropertyClass_Audio, list[k].id, &type, &size, &flags);
        info("  movie", list[k].name, err, type, size, flags);
        err = QTGetMovieProperty(movie, kQTPropertyClass_Audio, list[k].id, size ? size : sizeof(value), value, &used);
        printf("  value %d used %lu", err, (unsigned long)used);
        for (unsigned w = 0; w < used / 4; ++w) printf(" %lx", (unsigned long)value[w]);
        printf("\n");
    }
    Float32 balance = 0.5f, back = 9;
    int err = QTSetMovieProperty(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_Balance, 4, &balance);
    int again = QTGetMovieProperty(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_Balance, 4, &back, NULL);
    printf("  set balance %d get %d %g\n", err, again, back);
}

static void modes(Movie movie, const char *what, int err)
{
    Track track = GetMovieIndTrack(movie, 1);
    MediaHandler handler = GetMediaHandler(GetTrackMedia(track));
    OSType whole = 0, one = 0, handled = 0;
    QTGetMovieProperty(movie, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, 4, &whole, NULL);
    int a = QTGetTrackProperty(track, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, 4, &one, NULL);
    int b = QTGetComponentProperty(handler, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, 4, &handled, NULL);
    Fixed width = 0, height = 0;
    GetTrackDimensions(track, &width, &height);
    Rect box;
    GetMovieBox(movie, &box);
    printf("%s %d: movie %s, track %d %s, handler %d %s, track %ld x %ld, box %d x %d\n", what, err, code(whole), a, code(one),
           b, code(handled), (long)width >> 16, (long)height >> 16, box.right, box.bottom);
}

static void apertures(Movie movie)
{
    Track track = GetMovieIndTrack(movie, 1);
    MediaHandler handler = GetMediaHandler(GetTrackMedia(track));
    OSType mode = kQTApertureMode_CleanAperture, bad = 'zzzz', encoded = kQTApertureMode_EncodedPixels,
           production = kQTApertureMode_ProductionAperture, classic = kQTApertureMode_Classic;
    FixedPoint size = {FixRatio(6, 1), FixRatio(4, 1)};
#define MOVIE(v) QTSetMovieProperty(movie, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, 4, &v)
#define TRACK(v) QTSetTrackProperty(track, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, 4, &v)
    modes(movie, "start", 0);
    modes(movie, "track clean", TRACK(mode));
    modes(movie, "track unknown", TRACK(bad));
    modes(movie, "movie unknown", MOVIE(bad));
    modes(movie, "movie encoded", MOVIE(encoded));
    modes(movie, "handler production",
          QTSetComponentProperty(handler, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, 4, &production));
    modes(movie, "generated", GenerateMovieApertureModeDimensions(movie));
    modes(movie, "movie clean", MOVIE(mode));
    modes(movie, "track encoded", TRACK(encoded));
    modes(movie, "clean size", QTSetTrackProperty(track, kQTPropertyClass_Visual, kQTVisualPropertyID_CleanApertureDimensions,
                                                  sizeof(size), &size));
    modes(movie, "movie classic", MOVIE(classic));
    modes(movie, "removed", RemoveMovieApertureModeDimensions(movie));
}

int main(void)
{
    EnterMovies();
    Movie movie = picture_movie();
    descriptions(movie);
    printf("silent movie\n");
    sound_properties(movie);
    printf("add sound %d\n", add_sound(movie));
    sound_properties(movie);
    apertures(movie);
    DisposeMovie(movie);
    return 0;
}
