// sdk: 10.6
// What a movie, its tracks and media answer about themselves: times, matrices, regions, usage, hints, load
// settings, references, pictures, states and picture controls.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static const char *name(OSType t)
{
    static char s[4][5];
    static int n;
    char *p = s[n++ & 3];
    sprintf(p, "%c%c%c%c", (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
    return t ? p : "none";
}

static Track add_video(Movie movie, int w, int h, int frames, int gray)
{
    Track track = NewMovieTrack(movie, w << 16, h << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 10, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = w;
    (*d)->height = h;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (int k = 0; k < frames; ++k) {
        Handle frame = NewHandleClear(w * h * 4);
        memset(*frame, gray + k, w * h * 4);
        AddMediaSample(media, frame, 0, w * h * 4, 10, (SampleDescriptionHandle)d, 1, 0, NULL);
        DisposeHandle(frame);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames * 10, fixed1);
    DisposeHandle((Handle)d);
    return track;
}

static void region(const char *what, RgnHandle r)
{
    if (!r) {
        printf("%s: none err %d\n", what, GetMoviesError());
        return;
    }
    Rect b;
    GetRegionBounds(r, &b);
    printf("%s: %d,%d,%d,%d%s\n", what, b.left, b.top, b.right, b.bottom, IsRegionRectangular(r) ? "" : " with corners");
    DisposeRgn(r);
}

static void matrix(const char *what, const MatrixRecord *m)
{
    printf("%s: %.2f %.2f %.2f %.2f %.1f %.1f\n", what, m->matrix[0][0] / 65536.0, m->matrix[0][1] / 65536.0, m->matrix[1][0] / 65536.0,
           m->matrix[1][1] / 65536.0, m->matrix[2][0] / 65536.0, m->matrix[2][1] / 65536.0);
}

static void picture(const char *what, PicHandle p)
{
    if (!p) {
        printf("%s: none err %d\n", what, GetMoviesError());
        return;
    }
    Rect f;
    QDGetPictureBounds(p, &f);
    printf("%s: %d,%d,%d,%d\n", what, f.left, f.top, f.right, f.bottom);
    KillPicture(p);
}

static OSErr covered(Movie m, RgnHandle r, long refcon)
{
    return noErr;
}

static OSErr progress(Movie m, short message, short what, Fixed done, long refcon)
{
    return noErr;
}

int main(void)
{
    EnterMovies();
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    CGrafPtr port = NULL;
    GWorldPtr world;
    Rect box = {0, 0, 200, 200};
    QTNewGWorld(&world, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    SetMovieGWorld(movie, world, GetGWorldDevice(world));
    GDHandle device = NULL;
    GetMovieGWorld(movie, &port, &device);
    printf("world %d device %d\n", port == world, device != NULL);
    Track a = add_video(movie, 40, 30, 4, 10), b = add_video(movie, 20, 20, 2, 90);
    Media media = GetTrackMedia(a);

    UInt32 now;
    GetDateTime(&now);
    unsigned long times[] = {GetMovieCreationTime(movie), GetMovieModificationTime(movie), GetTrackCreationTime(a), GetTrackModificationTime(a),
                             GetMediaCreationTime(media), GetMediaModificationTime(media)};
    printf("times are now:");
    for (int k = 0; k < 6; ++k) printf(" %d", labs((long)(now - times[k])) < 20);
    printf("\n");

    MatrixRecord m;
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 5 << 16, 6 << 16);
    SetTrackMatrix(a, &m);
    memset(&m, 0, sizeof m);
    GetTrackMatrix(a, &m);
    matrix("track matrix", &m);
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, 2 << 16, 2 << 16, 0, 0);
    SetMovieMatrix(movie, &m);
    memset(&m, 0, sizeof m);
    GetMovieMatrix(movie, &m);
    matrix("movie matrix", &m);
    OSErr err = GetTrackDisplayMatrix(a, &m);
    printf("display matrix %d\n", err);
    matrix("display matrix", &m);

    region("track clip", GetTrackClipRgn(a));
    region("movie clip", GetMovieClipRgn(movie));
    region("display clip", GetMovieDisplayClipRgn(movie));
    RgnHandle r = NewRgn();
    SetRectRgn(r, 0, 0, 10, 12);
    SetTrackClipRgn(a, r);
    SetRectRgn(r, 0, 0, 30, 25);
    SetMovieClipRgn(movie, r);
    SetRectRgn(r, 0, 0, 44, 33);
    SetMovieDisplayClipRgn(movie, r);
    region("track clip set", GetTrackClipRgn(a));
    region("movie clip set", GetMovieClipRgn(movie));
    region("display clip set", GetMovieDisplayClipRgn(movie));
    SetTrackClipRgn(a, NULL);
    SetMovieClipRgn(movie, NULL);
    SetMovieDisplayClipRgn(movie, NULL);
    DisposeRgn(r);

    printf("layers %d %d\n", GetTrackLayer(a), GetTrackLayer(b));
    SetTrackLayer(a, 7);
    printf("layer set %d\n", GetTrackLayer(a));
    printf("usage %ld", GetTrackUsage(a));
    SetTrackUsage(a, trackUsageInMovie | trackUsageInPoster);
    printf(" then %ld\n", GetTrackUsage(a));
    printf("offset %ld", (long)GetTrackOffset(b));
    SetTrackOffset(b, 300);
    printf(" then %ld duration %ld\n", (long)GetTrackOffset(b), (long)GetTrackDuration(b));
    SetTrackOffset(b, 0);
    printf("track movie %d\n", GetTrackMovie(a) == movie);
    printf("language %d quality %d\n", GetMediaLanguage(media), GetMediaQuality(media));
    SetMediaLanguage(media, langGerman);
    SetMediaQuality(media, mediaQualityBest);
    printf("language %d quality %d\n", GetMediaLanguage(media), GetMediaQuality(media));

    long hints = -1;
    GetMediaPlayHints(media, &hints);
    printf("play hints %lx", hints);
    SetMediaPlayHints(media, hintsHighQuality | hintsScrubMode, hintsHighQuality | hintsScrubMode);
    GetMediaPlayHints(media, &hints);
    printf(" %lx", hints);
    SetMediaPlayHints(media, 0, hintsScrubMode);
    GetMediaPlayHints(media, &hints);
    printf(" %lx", hints);
    SetMoviePlayHints(movie, hintsLoop, hintsLoop);
    GetMediaPlayHints(media, &hints);
    printf(" with movie %lx err %d\n", hints, GetMoviesError());
    TimeValue start = -5, length = -5;
    long flags = -5, dh = -5;
    GetTrackLoadSettings(a, &start, &length, &flags, &dh);
    printf("load settings %ld %ld %lx %lx\n", (long)start, (long)length, flags, dh);
    SetTrackLoadSettings(a, 60, 120, preloadAlways, hintsHighQuality);
    GetTrackLoadSettings(a, &start, &length, &flags, &dh);
    printf("load settings %ld %ld %lx %lx\n", (long)start, (long)length, flags, dh);
    err = LoadTrackIntoRam(a, 0, 600, 0);
    OSErr e2 = LoadMediaIntoRam(media, 0, 10, keepInRam), e3 = LoadMovieIntoRam(movie, 0, 600, unkeepInRam), e4 = LoadMovieIntoRam(movie, 0, 600, keepInRam);
    printf("load into ram %d %d %d %d\n", err, e2, e3, e4);

    TimeValue pt = -1, pd = -1;
    GetMoviePreviewTime(movie, &pt, &pd);
    printf("poster time %ld preview %ld %ld\n", (long)GetMoviePosterTime(movie), (long)pt, (long)pd);
    SetMoviePosterTime(movie, 700);
    SetMoviePreviewTime(movie, 120, 240);
    GetMoviePreviewTime(movie, &pt, &pd);
    printf("poster time %ld preview %ld %ld\n", (long)GetMoviePosterTime(movie), (long)pt, (long)pd);
    picture("movie picture", GetMoviePict(movie, 0));
    picture("movie picture past the end", GetMoviePict(movie, 100000));
    picture("poster picture", GetMoviePosterPict(movie));
    picture("track picture", GetTrackPict(a, 0));

    Track problem = (Track)-1;
    printf("movie status %ld problem track %d\n", (long)GetMovieStatus(movie, &problem), problem != NULL);
    printf("track status %ld load state %ld\n", (long)GetTrackStatus(a), GetMovieLoadState(movie));
    MovieRgnCoverUPP u = NULL, v = NULL;
    long ref = 0;
    err = GetMovieCoverProcs(movie, &u, &v, &ref);
    printf("cover procs %d %d %d %ld", err, u != NULL, v != NULL, ref);
    MovieRgnCoverUPP upp = NewMovieRgnCoverUPP(covered);
    SetMovieCoverProcs(movie, upp, NULL, 77);
    err = GetMovieCoverProcs(movie, &u, &v, &ref);
    printf(" then %d %d %d %ld\n", err, u == upp, v == NULL, ref);
    SetMovieCoverProcs(movie, NULL, NULL, 0);
    DisposeMovieRgnCoverUPP(upp);
    MovieProgressUPP p = (MovieProgressUPP)-1;
    ref = 5;
    GetMovieProgressProc(movie, &p, &ref);
    printf("progress proc %d %ld", p == NULL, ref);
    SetMovieProgressProc(movie, progress, 99);
    GetMovieProgressProc(movie, &p, &ref);
    printf(" then %d %ld", p == progress, ref);
    SetMovieProgressProc(movie, (MovieProgressUPP)-1, 0);
    GetMovieProgressProc(movie, &p, &ref);
    printf(" default %d %ld\n", p == (MovieProgressUPP)-1, ref);
    SetMovieProgressProc(movie, NULL, 0);

    wide big;
    err = GetMovieDataSize64(movie, 0, 2400, &big);
    printf("movie data %ld 64 %d %ld:%lu", GetMovieDataSize(movie, 0, 2400), err, (long)big.hi, (unsigned long)big.lo);
    err = GetTrackDataSize64(a, 0, 1200, &big);
    printf(" track %ld 64 %d %lu", GetTrackDataSize(a, 0, 1200), err, (unsigned long)big.lo);
    err = GetMediaDataSize64(media, 5, 20, &big);
    printf(" media %ld 64 %d %lu\n", GetMediaDataSize(media, 5, 20), err, (unsigned long)big.lo);

    Float32 value[4] = {9, 9, 9, 9};
    printf("picture controls %ld %ld %ld %ld", (long)GetMovieVisualBrightness(movie, &value[0], 0), (long)GetMovieVisualContrast(movie, &value[1], 0),
           (long)GetMovieVisualHue(movie, &value[2], 0), (long)GetMovieVisualSaturation(movie, &value[3], 0));
    printf(": %.2f %.2f %.2f %.2f\n", value[0], value[1], value[2], value[3]);
    printf("set %ld %ld %ld %ld", (long)SetMovieVisualBrightness(movie, 0.5, 0), (long)SetMovieVisualContrast(movie, 1.5, 0),
           (long)SetMovieVisualHue(movie, -0.25, 0), (long)SetMovieVisualSaturation(movie, 0, 0));
    GetMovieVisualBrightness(movie, &value[0], 0);
    GetMovieVisualContrast(movie, &value[1], 0);
    GetMovieVisualHue(movie, &value[2], 0);
    GetMovieVisualSaturation(movie, &value[3], 0);
    printf(": %.2f %.2f %.2f %.2f\n", value[0], value[1], value[2], value[3]);
    printf("too much %ld", (long)SetMovieVisualBrightness(movie, 5, 0));
    GetMovieVisualBrightness(movie, &value[0], 0);
    printf(": %.2f\n", value[0]);
    QTVisualContextRef context = (QTVisualContextRef)-1;
    OSStatus vs = GetMovieVisualContext(movie, &context);
    printf("visual context %ld %d", (long)vs, context == NULL);
    vs = SetMovieVisualContext(movie, NULL);
    context = (QTVisualContextRef)-1;
    OSStatus v2 = GetMovieVisualContext(movie, &context);
    GetMovieGWorld(movie, &port, &device);
    printf(" set to none %ld then %ld %d port %d\n", (long)vs, (long)v2, context == NULL, port != NULL);
    SetMovieGWorld(movie, world, GetGWorldDevice(world));
    printf("back in a world: visual context %ld\n", (long)GetMovieVisualContext(movie, &context));

    printf("references: next %s count %ld\n", name(GetNextTrackReferenceType(a, 0)), GetTrackReferenceCount(a, kTrackModifierReference));
    long index = 0;
    err = AddTrackReference(a, b, kTrackModifierReference, &index);
    long second = 0;
    OSErr again = AddTrackReference(a, b, 'tmcd', &second);
    printf("added %d %ld %d %ld next %s %s %s\n", err, index, again, second, name(GetNextTrackReferenceType(a, 0)),
           name(GetNextTrackReferenceType(a, kTrackModifierReference)), name(GetNextTrackReferenceType(a, 'tmcd')));
    err = SetTrackReference(a, a, 'tmcd', 1);
    printf("changed %d to itself %d", err, GetTrackReference(a, 'tmcd', 1) == a);
    err = SetTrackReference(a, NULL, 'tmcd', 1);
    printf(" none %d %d count %ld", err, GetTrackReference(a, 'tmcd', 1) == NULL, GetTrackReferenceCount(a, 'tmcd'));
    printf(" missing index %d type %d\n", SetTrackReference(a, b, 'tmcd', 2), SetTrackReference(a, b, 'none', 1));
    printf("after missing ones: tmcd %ld second %d none %ld next %s\n", GetTrackReferenceCount(a, 'tmcd'), GetTrackReference(a, 'tmcd', 2) == b,
           GetTrackReferenceCount(a, 'none'), name(GetNextTrackReferenceType(a, 'tmcd')));

    printf("edit rate %lx %lx past the end %lx\n", (long)GetTrackEditRate(a, 0), (long)GetTrackEditRate64(a, 600), (long)GetTrackEditRate(a, 99999));
    ScaleTrackSegment(a, 0, 600, 1200);
    printf("slowed %lx %lx then %lx\n", (long)GetTrackEditRate(a, 0), (long)GetTrackEditRate64(a, 600), (long)GetTrackEditRate(a, 1300));
    printf("track to media %ld %ld %ld past %ld offset past %lld\n", (long)TrackTimeToMediaTime(0, a), (long)TrackTimeToMediaTime(600, a),
           (long)TrackTimeToMediaTime(1500, a), (long)TrackTimeToMediaTime(99999, a), (long long)TrackTimeToMediaDisplayTime(1500, a));
    printf("aperture dimensions %d advance %lld\n", GenerateTrackApertureModeDimensions(a), (long long)GetMediaAdvanceDecodeTime(media));

    printf("sticky %d", GetMoviesStickyError());
    GetTrackMedia(NULL);
    printf(" after a bad track %d %d", GetMoviesError(), GetMoviesStickyError());
    GetMovieDuration(movie);
    printf(" after a good call %d %d", GetMoviesError(), GetMoviesStickyError());
    ClearMoviesStickyError();
    printf(" cleared %d\n", GetMoviesStickyError());
    Boolean here = 9, any = 9;
    err = GetMovieThreadAttachState(movie, &here, &any);
    printf("attached %d %d %d", err, here, any);
    err = DetachMovieFromCurrentThread(movie);
    GetMovieThreadAttachState(movie, &here, &any);
    printf(" detached %d %d %d", err, here, any);
    printf(" used while detached %ld err %d", (long)GetMovieTimeScale(movie), GetMoviesError());
    printf(" detached again %d", DetachMovieFromCurrentThread(movie));
    err = AttachMovieToCurrentThread(movie);
    GetMovieThreadAttachState(movie, &here, &any);
    printf(" attached %d %d %d again %d\n", err, here, any, AttachMovieToCurrentThread(movie));
    TimeRecord least, most;
    memset(&least, 0xff, sizeof least);
    memset(&most, 0xff, sizeof most);
    err = GetMovieRateChangeConstraints(movie, &least, &most);
    printf("rate change constraints %d scales %ld %ld\n", err, (long)least.scale, (long)most.scale);
    err = PrePrerollMovie(movie, 0, fixed1, NULL, NULL);
    printf("preroll ahead %d %d\n", err, PrerollMovie(movie, 0, fixed1));
    AbortPrePrerollMovie(movie, noErr);
    DisposeTrackMedia(GetTrackMedia(b));
    printf("media gone %d err %d track still there %ld\n", GetTrackMedia(b) == NULL, GetMoviesError(), GetMovieTrackCount(movie));
    DisposeMovie(movie);
    DisposeGWorld(world);
    return 0;
}
