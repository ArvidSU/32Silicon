// sdk: 10.6
// The rest of the Movie Toolbox: posters, previews and drawing hooks, offset time bases, tasking and
// idle managers, error procs, property atoms, aperture modes, text search, international text, data
// references and time tables (docs/specs/quicktime-rest.md, Phase 6b). Expected results come from
// documentation only:
// - Inside Macintosh: QuickTime and the QuickTime 4 Reference: GetPosterBox ("When you call GetPosterBox
//   without having called SetPosterBox, the current movie matrix is applied to the poster tracks"),
//   SetPosterBox (invalidRect -2036), ShowMoviePoster ("draws the movie poster once, in the movie's
//   graphics world"), SetMoviePreviewMode ("only those tracks identified as preview tracks are
//   serviced"; the active segment becomes the preview segment), PlayMoviePreview and
//   MoviePreviewCallOutProc ("If your function sets this value to false, the Movie Toolbox stops the
//   preview and returns"), SetMovieDrawingCompleteProc (movieDrawingCallWhenChanged "only when the movie
//   has changed", movieDrawingCallAlways "every time your application calls the MoviesTask function"),
//   InvalidateMovieRegion ("To invalidate the entire movie area, pass nil"), SetTrackGWorld and its
//   TrackTransferProc, GetTrackMatte/SetTrackMatte (copies; nil removes), Get/SetMovieColorTable
//   (copies; nil removes), MakeTrackTimeTable/MakeMediaTimeTable (one row per data reference, columns
//   "(endTime - startTime) / timeIncrement, rounded up", byte offsets from the beginning of the data
//   reference, retdataRefSkew the row stride), GetMovieAnchorDataRef ("nil will be returned for the
//   data reference and 0 for the type" when there is neither an anchor nor a default), SetMoviesErrorProc
//   (called "each time the current error value is to be set to a nonzero value"), Get/SetMoviePropertyAtom
//   and Get/SetMediaPropertyAtom (copies), GetMediaShadowSync ("obsolete and is no longer supported").
// - Movie Toolkit / Movie Manager references and What's New in QuickTime 6 and 6.4: SetTimeBaseOffsetTimeBase
//   ("Passing a negative value means the offset time base will start sooner"), GetTimeBaseMasterOffsetTimeBase
//   ("Returns NIL if tb does not contain an offset time base"), ConvertTimeToClockTime (the record "must
//   contain a valid time base; otherwise it remains untouched"), QTGetTimeUntilNextTask (paramErr), the
//   Idle Manager (SetNextIdleTimeNever "will not need to be idled until further notice", Now "needs to be
//   idled right away", Delta "this amount of time from now").
// - develop issue 20, "Supporting Text Tracks": MovieSearchText (searchTrack nil starts at the first
//   track, searchTime -1 uses the current time, the outputs are updated to the found track, time and
//   offset); MacErrors.h movieTextNotFoundErr -2062.
// - Movies.h (10.6 SDK): the aperture-mode properties (kQTVisualPropertyID_HasApertureModeDimensions
//   "Boolean, Read"; "When a movie is in clean, production or encoded pixels aperture mode, each track's
//   dimensions are overriden by special dimensions for that mode"), SetTrackApertureModeDimensions-
//   UsingSampleDescription ("If sampleDesc is NULL, the track's first sample description is used"),
//   RemoveTrackApertureModeDimensions, kQTAudioPropertyID_Gain ("Get/Set/Listenable"); ImageCompression.h,
//   the 'pasp' extension.
// - QuickTime File Format Specification: text sample data is a 16-bit length followed by the text.
// - Decisions in docs/specs/quicktime-rest.md: compositing order, the offset time base's direction, the
//   one-second cap of QTGetTimeUntilNextTask, a new idle manager needing an idle, the time table's end
//   offsets, the international text fallback, featureUnsupported for shadow sync.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static const UInt8 COLORS[3][4] = {{0xFF, 0xC0, 0x20, 0x20}, {0xFF, 0x20, 0xC0, 0x20}, {0xFF, 0x20, 0x20, 0xC0}};

static Track colour_track(Movie movie, int frames, short layer)
{
    Track track = NewMovieTrack(movie, 4 << 16, 4 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 1, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 4;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (int k = 0; k < frames; ++k) {
        Handle frame = NewHandle(64);
        for (int p = 0; p < 16; ++p) memcpy(*frame + 4 * p, COLORS[k % 3], 4);
        AddMediaSample(media, frame, 0, 64, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
        DisposeHandle(frame);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames, fixed1);
    SetTrackLayer(track, layer);
    DisposeHandle((Handle)d);
    return track;
}

static GWorldPtr world(int size)
{
    Rect r = {0, 0, (short)size, (short)size};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static int colour_at(GWorldPtr gw, int x, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    const UInt8 *p = (const UInt8 *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm) + 4 * x;
    for (int k = 0; k < 3; ++k)
        if (abs(p[1] - COLORS[k][1]) < 16 && abs(p[2] - COLORS[k][2]) < 16 && abs(p[3] - COLORS[k][3]) < 16) return k + 1;
    return 0;
}

static int callouts;
static pascal Boolean callout(long refcon)
{
    TimeValue start = -1, duration = -1;
    GetMovieActiveSegment((Movie)refcon, &start, &duration);
    if (++callouts == 1) printf("callout segment %ld+%ld mode %d\n", (long)start, (long)duration,
                                GetMoviePreviewMode((Movie)refcon));
    return callouts < 3;
}

static int drawn;
static pascal OSErr drawing_complete(Movie m, long refcon)
{
    ++drawn;
    return noErr;
}

static int transfers;
static pascal OSErr transfer(Track t, long refcon)
{
    ++transfers;
    return noErr;
}

static int sooner_calls;
static pascal void sooner(TimeValue duration, unsigned long flags, void *refcon)
{
    ++sooner_calls;
}

static OSErr errors_seen;
static long errors_refcon;
static pascal void error_proc(OSErr err, long refcon)
{
    errors_seen = err;
    errors_refcon = refcon;
}

static void drawing(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = colour_track(movie, 3, 0);
    Rect box = {0, 0, 0, 0};
    GetPosterBox(movie, &box);
    printf("default poster box %d %d %d %d\n", box.top, box.left, box.bottom, box.right);
    Rect pb = {10, 10, 20, 30}, bad = {20, 20, 10, 10};
    SetPosterBox(movie, &pb);
    GetPosterBox(movie, &box);
    printf("poster box %d %d %d %d\n", box.top, box.left, box.bottom, box.right);
    SetPosterBox(movie, &bad);
    printf("bad poster box err %d", GetMoviesError());
    GetPosterBox(movie, &box);
    printf(" kept %d %d %d %d\n", box.top, box.left, box.bottom, box.right);
    Rect four = {0, 0, 4, 4};
    SetPosterBox(movie, &four);
    GWorldPtr gw = world(8);
    SetMovieGWorld(movie, gw, NULL);
    SetMoviePosterTime(movie, 600);
    ShowMoviePoster(movie);
    printf("poster drawn %d outside %d time %ld\n", colour_at(gw, 1, 1), colour_at(gw, 6, 6), (long)GetMovieTime(movie, NULL));

    SetMoviePreviewTime(movie, 1200, 600);
    SetMoviePreviewMode(movie, true);
    TimeValue start = -1, duration = -1;
    GetMovieActiveSegment(movie, &start, &duration);
    printf("preview mode %d segment %ld+%ld\n", GetMoviePreviewMode(movie), (long)start, (long)duration);
    SetMoviePreviewMode(movie, false);
    printf("preview mode off %d\n", GetMoviePreviewMode(movie));
    callouts = 0;
    PlayMoviePreview(movie, NewMoviePreviewCallOutUPP(callout), (long)movie);
    printf("preview played callouts %d mode %d rate %ld\n", callouts > 0, GetMoviePreviewMode(movie), (long)GetMovieRate(movie));

    Track back = colour_track(movie, 3, 1), front = colour_track(movie, 3, -1);
    Track first = GetNextTrackForCompositing(movie, NULL);
    Track second = GetNextTrackForCompositing(movie, first);
    Track third = GetNextTrackForCompositing(movie, second);
    printf("compositing order %d %d %d end %d last %d previous %d\n", first == back, second == track, third == front,
           GetNextTrackForCompositing(movie, third) == NULL, GetPrevTrackForCompositing(movie, NULL) == front,
           GetPrevTrackForCompositing(movie, track) == back);
    DisposeMovieTrack(back);
    DisposeMovieTrack(front);

    CTabHandle ctab = GetCTable(8);
    CTabHandle got = NULL;
    OSErr e1 = SetMovieColorTable(movie, ctab);
    OSErr e2 = GetMovieColorTable(movie, &got);
    printf("color table set %d get %d copy %d entries %d\n", e1, e2, got && got != ctab,
           got ? (*got)->ctSize == (*ctab)->ctSize : 0);
    if (got) DisposeCTable(got);
    SetMovieColorTable(movie, NULL);
    got = (CTabHandle)1;
    GetMovieColorTable(movie, &got);
    printf("color table removed %d\n", got == NULL);

    SetMovieTimeValue(movie, 0);
    drawn = 0;
    SetMovieDrawingCompleteProc(movie, movieDrawingCallWhenChanged, NewMovieDrawingCompleteUPP(drawing_complete), 5);
    MoviesTask(movie, 0);
    int a = drawn;
    MoviesTask(movie, 0);
    int b = drawn;
    SetMovieTimeValue(movie, 600);
    MoviesTask(movie, 0);
    int c = drawn;
    InvalidateMovieRegion(movie, NULL);
    MoviesTask(movie, 0);
    int d = drawn;
    SetMovieDrawingCompleteProc(movie, movieDrawingCallAlways, NewMovieDrawingCompleteUPP(drawing_complete), 5);
    MoviesTask(movie, 0);
    MoviesTask(movie, 0);
    printf("drawing complete counts %d %d %d %d %d\n", a, b, c, d, drawn);
    SetMovieDrawingCompleteProc(movie, 0, NULL, 0);

    GWorldPtr own = world(4);
    transfers = 0;
    SetTrackGWorld(track, own, NULL, NewTrackTransferUPP(transfer), 9);
    SetMovieTimeValue(movie, 1200);
    MoviesTask(movie, 0);
    printf("track gworld %d transfers %d\n", colour_at(own, 2, 2), transfers);
    SetTrackGWorld(track, NULL, NULL, NULL, 0);

    GWorldPtr matte = world(4);
    SetTrackMatte(track, GetGWorldPixMap(matte));
    PixMapHandle copy = GetTrackMatte(track);
    Rect mb = {0, 0, 0, 0};
    if (copy) mb = (*copy)->bounds;
    printf("matte copy %d bounds %dx%d\n", copy && copy != GetGWorldPixMap(matte), mb.right - mb.left, mb.bottom - mb.top);
    if (copy) DisposeMatte(copy);
    SetTrackMatte(track, NULL);
    printf("matte removed %d\n", GetTrackMatte(track) == NULL);
    DisposeMovie(movie);
    DisposeGWorld(own);
    DisposeGWorld(matte);
    DisposeGWorld(gw);
}

static TimeRecord record(long long value, TimeScale scale, TimeBase base)
{
    TimeRecord r;
    r.value.hi = (SInt32)(value >> 32);
    r.value.lo = (UInt32)value;
    r.scale = scale;
    r.base = base;
    return r;
}

static void time_bases(void)
{
    TimeBase master = NewTimeBase(), offset = NewTimeBase(), plain = NewTimeBase();
    SetTimeBaseValue(master, 600, 600);
    TimeRecord zero = record(0, 600, NULL);
    OSErr err = SetTimeBaseOffsetTimeBase(master, offset, &zero);
    printf("offset err %d master %d none %d time %ld\n", err, GetTimeBaseMasterOffsetTimeBase(offset) == master,
           GetTimeBaseMasterOffsetTimeBase(plain) == NULL, (long)GetTimeBaseTime(offset, 600, NULL));
    Fixed rate = -1;
    TimeBaseStatus flags = 0;
    err = GetTimeBaseRateChangeStatus(master, 600, &rate, &flags, NULL, NULL, NULL);
    printf("rate change status err %d rate %ld changing %d\n", err, (long)rate, (flags & timeBaseRateChanging) != 0);
    TimeRecord untouched = record(1234, 600, NULL);
    ConvertTimeToClockTime(&untouched);
    printf("no time base untouched %d\n", untouched.value.lo == 1234 && untouched.scale == 600);
    TimeRecord stopped = record(600, 600, master);
    ConvertTimeToClockTime(&stopped);
    printf("stopped scale %ld base %d\n", (long)stopped.scale, stopped.base != NULL);
    SetTimeBaseRate(master, fixed1);
    TimeRecord now;
    GetTimeBaseTime(master, 600, &now);
    ConvertTimeToClockTime(&now);
    ComponentInstance clock = GetTimeBaseMasterClock(master);
    TimeRecord tick;
    ClockGetTime(clock, &tick);
    long long a = ((long long)now.value.hi << 32) | now.value.lo, b = ((long long)tick.value.hi << 32) | tick.value.lo;
    printf("clock time scale %ld base %d close %d\n", (long)now.scale, now.base == NULL, llabs(a - b) < 100000);
    DisposeTimeBase(offset);
    DisposeTimeBase(plain);
    DisposeTimeBase(master);
}

static void tasking(void)
{
    long d = -1;
    OSErr err = QTGetTimeUntilNextTask(&d, 1000);
    printf("idle task err %d duration %ld bad scale %d\n", err, d, QTGetTimeUntilNextTask(&d, 0));
    QTNextTaskNeededSoonerCallbackUPP upp = NewQTNextTaskNeededSoonerCallbackUPP(sooner);
    OSErr i = QTInstallNextTaskNeededSoonerCallback(upp, 1000, 0, (void *)3);
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    colour_track(movie, 3, 0);
    GWorldPtr gw = world(4);
    SetMovieGWorld(movie, gw, NULL);
    int new_movie = sooner_calls > 0;
    sooner_calls = 0;
    QTGetTimeUntilNextTask(&d, 1000);
    long shown = d;
    MoviesTask(movie, 0);
    QTGetTimeUntilNextTask(&d, 1000);
    printf("install %d new movie calls %d needs %ld after tasking %ld calls %d\n", i, new_movie, shown, d, sooner_calls);
    StartMovie(movie);
    int started = sooner_calls;
    StopMovie(movie);
    MoviesTask(movie, 0);
    StartMovie(movie);
    MoviesTask(movie, 0);
    d = -1;
    QTGetTimeUntilNextTask(&d, 1000);
    StopMovie(movie);
    printf("start calls %d again %d playing duration in range %d\n", started, sooner_calls, d >= 0 && d <= 1000);
    printf("uninstall %d again %d\n", QTUninstallNextTaskNeededSoonerCallback(upp, (void *)3),
           QTUninstallNextTaskNeededSoonerCallback(upp, (void *)3));
    DisposeMovie(movie);
    DisposeGWorld(gw);

    IdleManager im = QTIdleManagerOpen(), child = QTIdleManagerOpen();
    Boolean needs = 0;
    QTIdleManagerNeedsAnIdle(im, &needs);
    printf("idle manager %d needs %d", im != NULL, needs);
    QTIdleManagerSetNextIdleTimeNever(im);
    QTIdleManagerNeedsAnIdle(im, &needs);
    printf(" never %d", needs);
    QTIdleManagerSetNextIdleTimeNow(im);
    QTIdleManagerNeedsAnIdle(im, &needs);
    printf(" now %d", needs);
    QTIdleManagerSetNextIdleTimeDelta(im, 10, 1);
    QTIdleManagerNeedsAnIdle(im, &needs);
    printf(" in ten seconds %d", needs);
    TimeRecord next, wall;
    QTIdleManagerGetNextIdleTime(im, &next);
    TimeBase wallbase = NULL;
    QTGetWallClockTimeBase(&wallbase);
    GetTimeBaseTime(wallbase, 1000, &wall);
    ConvertTimeScale(&next, 1000);
    long long ahead = (((long long)next.value.hi << 32) | next.value.lo) - (((long long)wall.value.hi << 32) | wall.value.lo);
    printf(" ahead %d\n", ahead > 9000 && ahead <= 10001);
    QTIdleManagerSetParent(child, im);
    QTIdleManagerSetNextIdleTimeNow(child);
    QTIdleManagerNeedsAnIdle(im, &needs);
    printf("child makes parent need %d close %d %d\n", needs, QTIdleManagerClose(child), QTIdleManagerClose(im));
}

static int listened;
static pascal void listener(Movie m, QTPropertyClass cls, QTPropertyID id, void *data)
{
    ++listened;
    printf("  listener %c%c%c%c data %ld\n", (char)(id >> 24), (char)(id >> 16), (char)(id >> 8), (char)id, (long)data);
}

static void errors_and_properties(void)
{
    SetMoviesErrorProc(NewMoviesErrorUPP(error_proc), 42);
    errors_seen = 0;
    GetMovieDuration(NULL);
    printf("error proc %d refcon %ld\n", errors_seen, errors_refcon);
    SetMoviesErrorProc(NULL, 0);
    errors_seen = 0;
    GetMovieDuration(NULL);
    printf("error proc removed %d\n", errors_seen);

    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = colour_track(movie, 3, 0);
    printf("add movie error %d invalid %d\n", QTAddMovieError(movie, 0, paramErr, NULL), QTAddMovieError(NULL, 0, paramErr, NULL));
    QTMoviePropertyListenerUPP lu = NewQTMoviePropertyListenerUPP(listener);
    OSErr l1 = QTAddMoviePropertyListener(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_Gain, lu, (void *)7);
    Float32 gain = 0.5f;
    QTSetMovieProperty(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_Gain, sizeof(gain), &gain);
    OSErr l2 = QTRemoveMoviePropertyListener(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_Gain, lu, (void *)7);
    gain = 1.0f;
    QTSetMovieProperty(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_Gain, sizeof(gain), &gain);
    printf("listener add %d remove %d calls %d\n", l1, l2, listened);
    QTAtomContainer props = NULL, back = NULL;
    QTNewAtomContainer(&props);
    QTInsertChild(props, kParentAtomIsContainer, 'test', 1, 0, 3, "xyz", NULL);
    OSErr e1 = SetMoviePropertyAtom(movie, props);
    OSErr e2 = GetMoviePropertyAtom(movie, &back);
    printf("movie property atom set %d get %d copy %d children %d\n", e1, e2, back && back != props,
           back ? QTCountChildrenOfType(back, kParentAtomIsContainer, 'test') : -1);
    if (back) QTDisposeAtomContainer(back);
    back = NULL;
    Media media = GetTrackMedia(track);
    e1 = SetMediaPropertyAtom(media, props);
    e2 = GetMediaPropertyAtom(media, &back);
    printf("media property atom set %d get %d children %d\n", e1, e2,
           back ? QTCountChildrenOfType(back, kParentAtomIsContainer, 'test') : -1);
    if (back) QTDisposeAtomContainer(back);
    Handle flat = NewHandle(0);
    PutMovieIntoHandle(movie, flat);
    Movie reopened = NULL;
    NewMovieFromHandle(&reopened, flat, newMovieActive, NULL);
    back = NULL;
    if (reopened) GetMoviePropertyAtom(reopened, &back);
    printf("saved property atom children %d\n", back ? QTCountChildrenOfType(back, kParentAtomIsContainer, 'test') : -1);
    long sync = 9, second = 9;
    OSErr h1 = GetMediaShadowSync(media, 1, &sync), h2 = SetMediaShadowSync(media, 2, 1), h3 = GetMediaShadowSync(media, 2, &second);
    printf("shadow sync %d %ld set %d get %d %ld no such sample %d\n", h1, sync, h2, h3, second,
           GetMediaShadowSync(media, 99, &sync));

    Boolean has = 7;
    ByteCount used = 0;
    OSErr s = SetTrackApertureModeDimensionsUsingSampleDescription(track, NULL);
    QTGetTrackProperty(track, kQTPropertyClass_Visual, kQTVisualPropertyID_HasApertureModeDimensions, 1, &has, &used);
    printf("aperture set %d has %d", s, has);
    RemoveTrackApertureModeDimensions(track);
    has = 7;
    QTGetTrackProperty(track, kQTPropertyClass_Visual, kQTVisualPropertyID_HasApertureModeDimensions, 1, &has, &used);
    printf(" removed %d", has);
    GenerateMovieApertureModeDimensions(movie);
    has = 7;
    QTGetMovieProperty(movie, kQTPropertyClass_Visual, kQTVisualPropertyID_HasApertureModeDimensions, 1, &has, &used);
    printf(" movie generated %d\n", has);

    Track wide = colour_track(movie, 1, 0);
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
    GetMediaSampleDescription(GetTrackMedia(wide), 1, (SampleDescriptionHandle)desc);
    Handle pasp = NewHandle(8);
    UInt8 ratio[8] = {0, 0, 0, 2, 0, 0, 0, 1};
    memcpy(*pasp, ratio, 8);
    AddImageDescriptionExtension(desc, pasp, 'pasp');
    s = SetTrackApertureModeDimensionsUsingSampleDescription(wide, (SampleDescriptionHandle)desc);
    FixedPoint clean = {0, 0}, encoded = {0, 0};
    QTGetTrackProperty(wide, kQTPropertyClass_Visual, kQTVisualPropertyID_CleanApertureDimensions, sizeof(clean), &clean, &used);
    QTGetTrackProperty(wide, kQTPropertyClass_Visual, kQTVisualPropertyID_EncodedPixelsDimensions, sizeof(encoded),
                       &encoded, &used);
    printf("wide pixels set %d clean %ldx%ld encoded %ldx%ld\n", s, (long)(clean.x >> 16), (long)(clean.y >> 16),
           (long)(encoded.x >> 16), (long)(encoded.y >> 16));
    OSType mode = kQTApertureMode_CleanAperture;
    OSErr m1 = QTSetMovieProperty(movie, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, sizeof(mode), &mode);
    Fixed w = 0, h = 0;
    GetTrackDimensions(wide, &w, &h);
    printf("clean aperture mode %d dimensions %ldx%ld", m1, (long)(w >> 16), (long)(h >> 16));
    mode = kQTApertureMode_Classic;
    QTSetMovieProperty(movie, kQTPropertyClass_Visual, kQTVisualPropertyID_ApertureMode, sizeof(mode), &mode);
    GetTrackDimensions(wide, &w, &h);
    printf(" classic %ldx%ld\n", (long)(w >> 16), (long)(h >> 16));
    DisposeMovie(movie);
    if (reopened) DisposeMovie(reopened);
}

static void add_text(Media media, const char *text, TimeValue duration)
{
    size_t n = strlen(text);
    Handle sample = NewHandle(2 + n);
    (*sample)[0] = (char)(n >> 8);
    (*sample)[1] = (char)n;
    memcpy(*sample + 2, text, n);
    TextDescriptionHandle td = (TextDescriptionHandle)NewHandleClear(sizeof(TextDescription));
    (*td)->descSize = sizeof(TextDescription);
    (*td)->dataFormat = TextMediaType;
    (*td)->dataRefIndex = 1;
    AddMediaSample(media, sample, 0, 2 + n, duration, (SampleDescriptionHandle)td, 1, 0, NULL);
    DisposeHandle(sample);
    DisposeHandle((Handle)td);
}

static void text(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    colour_track(movie, 3, 0);
    Track tt = NewMovieTrack(movie, 200 << 16, 100 << 16, 0);
    Media tm = NewTrackMedia(tt, TextMediaType, 600, NULL, 0);
    BeginMediaEdits(tm);
    add_text(tm, "hello world", 600);
    add_text(tm, "goodbye", 600);
    EndMediaEdits(tm);
    InsertMediaIntoTrack(tt, 0, 0, 1200, fixed1);
    GWorldPtr gw = world(200);
    SetMovieGWorld(movie, gw, NULL);
    Track found = NULL;
    TimeValue when = -1;
    long offset = -1;
    OSErr err = MovieSearchText(movie, "good", 4, 0, &found, &when, &offset);
    printf("search good err %d track %d time %ld offset %ld movie time %ld\n", err, found == tt, (long)when, offset,
           (long)GetMovieTime(movie, NULL));
    found = NULL;
    when = -1;
    SetMovieTimeValue(movie, 0);
    offset = -1;
    err = MovieSearchText(movie, "WORLD", 5, 0, &found, &when, &offset);
    printf("search WORLD after the current text err %d\n", err);
    when = 0;
    offset = 0;
    err = MovieSearchText(movie, "WORLD", 5, 0, &found, &when, &offset);
    printf("search WORLD err %d time %ld offset %ld\n", err, (long)when, offset);
    found = NULL;
    when = 1199;
    offset = 0;
    err = MovieSearchText(movie, "o", 1, findTextReverseSearch, &found, &when, &offset);
    printf("search backwards err %d time %ld offset %ld movie time %ld\n", err, (long)when, offset,
           (long)GetMovieTime(movie, NULL));
    found = NULL;
    when = offset = 0;
    err = MovieSearchText(movie, "WORLD", 5, findTextCaseSensitive, &found, &when, &offset);
    printf("case-sensitive WORLD err %d\n", err);

    QTAtomContainer c = NULL;
    QTNewAtomContainer(&c);
    static const unsigned char hello[] = {5, 'H', 'e', 'l', 'l', 'o'}, bonjour[] = {7, 'B', 'o', 'n', 'j', 'o', 'u', 'r'};
    OSErr a1 = ITextAddString(c, kParentAtomIsContainer, 0, hello);
    OSErr a2 = ITextAddString(c, kParentAtomIsContainer, 1, bonjour);
    Str255 s;
    RegionCode region = -1;
    OSErr g1 = ITextGetString(c, kParentAtomIsContainer, 1, &region, s);
    printf("itext add %d %d get %d region %d \"%.*s\"", a1, a2, g1, region, s[0], s + 1);
    ITextGetString(c, kParentAtomIsContainer, 77, NULL, s);
    printf(" fallback \"%.*s\"\n", s[0], s + 1);
    printf("itext atoms in the container %d\n", QTCountChildrenOfType(c, kParentAtomIsContainer, kITextStringAtomType));
    ITextAddString(c, kParentAtomIsContainer, 1, hello);
    ITextGetString(c, kParentAtomIsContainer, 1, &region, s);
    printf("itext add again \"%.*s\"\n", s[0], s + 1);
    OSErr r = ITextRemoveString(c, kParentAtomIsContainer, 1, kITextRemoveEverythingBut);
    ITextGetString(c, kParentAtomIsContainer, 1, NULL, s);
    printf("itext remove french %d now \"%.*s\" left %d\n", r, s[0], s + 1,
           QTCountChildrenOfType(c, kParentAtomIsContainer, kITextStringAtomType));
    QTDisposeAtomContainer(c);

    Handle native = NewHandle(5);
    memcpy(*native, "caf\xC3\xA9", 5);
    err = QTTextToNativeText(native, ((long)kUnicodeUTF8Format << 26) | kTextEncodingUnicodeDefault, 0);
    printf("native text err %d size %ld last %02x\n", err, GetHandleSize(native), (UInt8)(*native)[GetHandleSize(native) - 1]);
    char href[] = "<http://example.com/a.mov>";
    QTAtomContainer parsed = NULL;
    err = QTParseTextHREF(href, (SInt32)strlen(href), NULL, &parsed);
    long size = 0;
    Ptr url = NULL;
    if (parsed) {
        QTLockContainer(parsed);
        QTGetAtomDataPtr(parsed, QTFindChildByIndex(parsed, kParentAtomIsContainer, 'url ', 1, NULL), &size, &url);
    }
    printf("parse href err %d url \"%.*s\"\n", err, url ? (int)size : 0, url ? url : "");
    DisposeMovie(movie);
}

static void data_references(void)
{
    Movie movie = NewMovie(newMovieActive);
    Handle none = (Handle)1;
    OSType none_type = 7;
    printf("new movie default %d", GetMovieDefaultDataRef(movie, &none, &none_type));
    printf(" ref %d type %ld\n", none != NULL, (long)none_type);
    qt_keep_media_in_memory(movie);
    Track track = colour_track(movie, 3, 0);
    Handle anchor = NULL;
    OSType type = 7;
    long flags = 7;
    CFStringRef path = CFStringCreateWithCString(NULL, "/tmp/anchor.mov", kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType reftype = 0;
    QTNewDataReferenceFromFullPathCFString(path, kQTPOSIXPathStyle, 0, &ref, &reftype);
    CFRelease(path);
    OSErr s = SetMovieAnchorDataRef(movie, ref, reftype);
    OSErr g = GetMovieAnchorDataRef(movie, &anchor, &type, &flags);
    printf("anchor set %d get %d copy %d type %c%c%c%c flags %ld\n", s, g, anchor && anchor != ref,
           (char)(type >> 24), (char)(type >> 16), (char)(type >> 8), (char)type, flags);
    SetMovieAnchorDataRef(movie, NULL, 0);
    anchor = (Handle)1;
    GetMovieAnchorDataRef(movie, &anchor, &type, &flags);
    printf("no anchor: default type %d\n", type == HandleDataHandlerSubType && anchor);

    Handle typed = NewHandle(0);
    printf("typed handle for an atom type %d\n",
           PutMovieIntoTypedHandle(movie, NULL, 'moov', typed, 0, GetMovieDuration(movie), 0, NULL));
    OSErr p = PutMovieIntoTypedHandle(movie, NULL, kQTFileTypeMovie, typed, 0, GetMovieDuration(movie), 0, NULL);
    printf("typed handle err %d moov %d\n", p, GetHandleSize(typed) > 8 && !memcmp(*typed + 4, "moov", 4));

    Handle data = NewHandle(16);
    Handle hdr = NewHandle(sizeof(Handle));
    *(Handle *)*hdr = data;
    ComponentInstance dh = NULL;
    OSErr o = OpenADataHandler(hdr, HandleDataHandlerSubType, NULL, 0, NULL, kDataHCanRead, &dh);
    printf("open data handler err %d handler %d close %ld\n", o, dh != NULL, dh ? (long)CloseComponent(dh) : -1);

    long **table = (long **)NewHandle(0);
    long skew = 0;
    OSErr t = MakeTrackTimeTable(track, table, 0, 1800, 600, 1, 1, &skew);
    long size = GetHandleSize((Handle)table);
    printf("track time table err %d skew %ld size %ld values", t, skew, size);
    for (long k = 0; k < size / 4 && k < 4; ++k) printf(" %ld", (*table)[k]);
    printf("\n");
    long **mtable = (long **)NewHandle(0);
    t = MakeMediaTimeTable(GetTrackMedia(track), mtable, 0, 3, 1, -1, 0, &skew);
    size = GetHandleSize((Handle)mtable);
    printf("media time table err %d skew %ld size %ld values", t, skew, size);
    for (long k = 0; k < size / 4 && k < 4; ++k) printf(" %ld", (*mtable)[k]);
    printf("\n");
    Boolean needs = 7;
    TimeValue loaded = -1;
    QTMovieNeedsTimeTable(movie, &needs);
    GetMaxLoadedTimeInMovie(movie, &loaded);
    long max = 0;
    printf("needs time table %d loaded %ld max offset %d %lx\n", needs, (long)loaded,
           QTGetDataRefMaxFileOffset(movie, reftype, ref, &max), (unsigned long)max);
    DisposeMovie(movie);
}

int main(void)
{
    EnterMovies();
    SetGWorld(world(8), NULL);
    drawing();
    time_bases();
    tasking();
    errors_and_properties();
    text();
    data_references();
    printf("done\n");
    return 0;
}
