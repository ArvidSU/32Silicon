// sdk: 10.6
// A movie with an effect track: two video tracks feed a dissolve or a wipe through the track's input map, and are not
// drawn by themselves.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

enum { W = 64, H = 48 };
static GWorldPtr out;

static GWorldPtr filled(unsigned short r, unsigned short g, unsigned short b)
{
    Rect box = {0, 0, H, W};
    GWorldPtr w = NULL;
    QTNewGWorld(&w, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    SetGWorld(w, NULL);
    RGBColor c = {r, g, b};
    RGBForeColor(&c);
    PaintRect(&box);
    c.red = c.green = c.blue = 0;
    RGBForeColor(&c);
    SetGWorld(port, device);
    return w;
}

static unsigned pixel(int x, int y)
{
    PixMapHandle p = GetGWorldPixMap(out);
    return EndianU32_BtoN(*(UInt32 *)(void *)(GetPixBaseAddr(p) + y * QTGetPixMapHandleRowBytes(p) + 4 * x)) & 0xffffff;
}

static QTAtomContainer parameters(OSType type, int sources, long wipe)
{
    QTAtomContainer c = NULL;
    QTNewAtomContainer(&c);
    OSType t = EndianU32_NtoB(type);
    QTInsertChild(c, kParentAtomIsContainer, kParameterWhatName, kParameterWhatID, 0, sizeof t, &t, NULL);
    for (int k = 0; k < sources; ++k) {
        t = EndianU32_NtoB(k ? 'srcB' : 'srcA');
        QTInsertChild(c, kParentAtomIsContainer, k ? kEffectSourceName + 0 : kEffectSourceName, k + 1, 0, sizeof t, &t, NULL);
    }
    if (type != 'fire') {
        QTAtom tween = 0;
        long v = EndianS32_NtoB(kTweenTypeFixed);
        QTInsertChild(c, kParentAtomIsContainer, 'pcnt', 1, 0, 0, NULL, &tween);
        QTInsertChild(c, tween, kTweenType, 1, 0, sizeof v, &v, NULL);
        Fixed ends[2] = {0, EndianS32_NtoB(fixed1)};
        QTInsertChild(c, tween, kTweenData, 1, 0, sizeof ends, ends, NULL);
    }
    if (type == kWipeTransitionType || type == kIrisTransitionType || type == kRadialTransitionType || type == kMatrixTransitionType) {
        wipe = EndianS32_NtoB(wipe);
        QTInsertChild(c, kParentAtomIsContainer, 'wpID', 1, 0, sizeof wipe, &wipe, NULL);
    }
    return c;
}

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

static Track picture_track(Movie m, GWorldPtr world)
{
    Track t = NewMovieTrack(m, W << 16, H << 16, 0);
    Media media = NewTrackMedia(t, VideoMediaType, 600, memory(), HandleDataHandlerSubType);
    ImageDescriptionHandle d = NULL;
    PixMapHandle p = GetGWorldPixMap(world);
    MakeImageDescriptionForPixMap(p, &d);
    Handle data;
    PtrToHand(GetPixBaseAddr(p), &data, QTGetPixMapHandleRowBytes(p) * H);
    BeginMediaEdits(media);
    OSErr err = AddMediaSample(media, data, 0, GetHandleSize(data), 600, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    printf("  picture track %d %d\n", err, InsertMediaIntoTrack(t, 0, 0, 600, fixed1));
    return t;
}

static void run(const char *what, OSType type, long wipe)
{
    printf("%s\n", what);
    Movie m = NewMovie(newMovieActive);
    SetMovieTimeScale(m, 600);
    Track a = picture_track(m, filled(0xffff, 0, 0)), b = picture_track(m, filled(0, 0, 0xffff));
    Track t = NewMovieTrack(m, W << 16, H << 16, 0);
    Media media = NewTrackMedia(t, VideoMediaType, 600, memory(), HandleDataHandlerSubType);
    ImageDescriptionHandle d = NULL;
    printf("  description %ld", (long)MakeImageDescriptionForEffect(type, &d));
    (**d).width = W;
    (**d).height = H;
    QTAtomContainer c = parameters(type, 2, wipe), map = NULL;
    BeginMediaEdits(media);
    printf(" sample %d", AddMediaSample(media, (Handle)c, 0, GetHandleSize((Handle)c), 600, (SampleDescriptionHandle)d, 1, 0, NULL));
    EndMediaEdits(media);
    printf(" insert %d\n", InsertMediaIntoTrack(t, 0, 0, 600, fixed1));
    QTNewAtomContainer(&map);
    for (int k = 0; k < 2; ++k) {
        long index = 0;
        QTAtom input = 0;
        printf("  reference %d", AddTrackReference(t, k ? b : a, kTrackModifierReference, &index));
        printf(" %ld", index);
        OSType kind = EndianU32_NtoB(kTrackModifierTypeImage), name = EndianU32_NtoB(k ? 'srcB' : 'srcA');
        QTInsertChild(map, kParentAtomIsContainer, kTrackModifierInput, index, 0, 0, NULL, &input);
        QTInsertChild(map, input, kTrackModifierType, 1, 0, sizeof kind, &kind, NULL);
        printf(" %d\n", QTInsertChild(map, input, kEffectDataSourceType, 1, 0, sizeof name, &name, NULL));
    }
    printf("  input map %d\n", SetMediaInputMap(media, map));
    SetTrackLayer(t, 1);
    Rect box = {0, 0, H, W};
    SetMovieBox(m, &box);
    SetMovieGWorld(m, out, NULL);
    for (int k = 0; k < 4; ++k) {
        SetMovieTimeValue(m, 150 * k);
        printf("  time %d: %d", 150 * k, UpdateMovie(m));
        MoviesTask(m, 0);
        printf(" %d left %06x right %06x\n", GetMoviesError(), pixel(12, 24), pixel(52, 24));
    }
    SetMovieTimeValue(m, 0);
    MoviesTask(m, 0);
    StartMovie(m);
    unsigned seen[8], shades = 0;
    for (int k = 0; k < 400 && !IsMovieDone(m); ++k) {
        MoviesTask(m, 0);
        unsigned now = pixel(12, 24);
        unsigned j = 0;
        while (j < shades && seen[j] != now) ++j;
        if (j == shades && shades < 8) seen[shades++] = now;
        usleep(5000);
    }
    printf("  playing: done %d shades %s\n", IsMovieDone(m), shades > 4 ? "many" : shades > 1 ? "two" : "one");
    DisposeMovie(m);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    out = filled(0, 0xffff, 0);
    run("dissolve", kCrossFadeTransitionType, 0);
    run("wipe", kWipeTransitionType, 1);
    return 0;
}
