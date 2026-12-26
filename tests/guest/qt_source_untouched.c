#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "qt_decls.h"

extern OSErr AddEmptyTrackToMovie(Track srcTrack, Movie dstMovie, Handle dataRef, OSType dataRefType, Track *dstTrack);
extern OSErr InsertTrackSegment(Track srcTrack, Track dstTrack, TimeValue srcIn, TimeValue srcDuration, TimeValue dstIn);
extern void SetTrackLayer(Track theTrack, short layer);
extern void SetTrackEnabled(Track theTrack, Boolean isEnabled);
extern OSErr UpdateMovieResource(Movie theMovie, short resRefNum, short resId, ConstStr255Param resName);

static const unsigned char red_blue[2][4] = {{0xFF, 0xFF, 0, 0}, {0xFF, 0, 0, 0xFF}};
static const unsigned char green[4] = {0xFF, 0, 0xFF, 0};

static void reference(const char *path, Handle *ref, OSType *type)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    OSErr err = QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, ref, type);
    if (err) printf("data reference for %s failed %d\n", path, err);
    CFRelease(text);
}

static unsigned long long fingerprint(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    unsigned long long h = 1469598103934665603ULL;
    int ch;
    while ((ch = fgetc(f)) != EOF) h = (h ^ (unsigned char)ch) * 1099511628211ULL;
    long size = ftell(f);
    fclose(f);
    return h ^ (unsigned long long)size;
}

static ImageDescriptionHandle raw_description(void)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 4;
    (*d)->height = 2;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    return d;
}

static Handle green_frame(void)
{
    Handle frame = NewHandle(32);
    for (int p = 0; p < 8; ++p) memcpy(*frame + 4 * p, green, 4);
    return frame;
}

static Track background(TimeScale scale, TimeValue duration)
{
    Movie memory = NewMovie(newMovieActive);
    qt_keep_media_in_memory(memory);
    Track track = NewMovieTrack(memory, 4 << 16, 2 << 16, 0);
    Handle store = NewHandle(0);
    Handle ref = NewHandle(sizeof(Handle));
    memcpy(*ref, &store, sizeof(Handle));
    Media media = NewTrackMedia(track, VideoMediaType, scale, ref, 'hndl');
    BeginMediaEdits(media);
    Handle frame = green_frame();
    OSErr err = AddMediaSample(media, frame, 0, 32, duration, (SampleDescriptionHandle)raw_description(), 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, duration, 0x10000);
    if (err) printf("background sample failed %d\n", err);
    return track;
}

static int shows(Movie movie, const unsigned char *color)
{
    Rect r = {0, 0, 2, 4};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    SetMovieGWorld(movie, gw, NULL);
    SetMovieTimeValue(movie, 0);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    PixMapHandle pm = GetGWorldPixMap(gw);
    const unsigned char *p = (const unsigned char *)GetPixBaseAddr(pm) + GetPixRowBytes(pm) + 4;
    int same = 1;
    for (int k = 1; k < 4; ++k) same &= abs((int)p[k] - (int)color[k]) < 48;
    SetMovieGWorld(movie, NULL, NULL);
    DisposeGWorld(gw);
    return same;
}

static int video_tracks(Movie movie)
{
    int n = 0;
    while (movie && GetMovieIndTrackType(movie, n + 1, VideoMediaType, movieTrackMediaType)) ++n;
    return n;
}

static void edit_opened(const char *label, const char *path, const char *copy)
{
    unsigned long long before = fingerprint(path);
    Handle ref = NULL;
    OSType type = 0;
    reference(path, &ref, &type);
    Movie movie = NULL;
    OSErr err = NewMovieFromDataRef(&movie, newMovieActive | 4, NULL, ref, type);
    printf("%s: opened %d with %d video tracks\n", label, err, video_tracks(movie));
    if (err || !movie) return;
    qt_keep_media_in_memory(movie);
    TimeValue duration = GetMovieDuration(movie);
    Track source = background(GetMovieTimeScale(movie), duration);
    Track added = NULL;
    err = AddEmptyTrackToMovie(source, movie, NULL, 0, &added);
    if (added) SetTrackLayer(added, 32767);
    OSErr inserted = added ? InsertTrackSegment(source, added, 0, duration, 0) : -1;
    printf("%s: background track %d, segment %d\n", label, err, inserted);
    Track own = NewMovieTrack(movie, 4 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(own, VideoMediaType, 600, NULL, 0);
    BeginMediaEdits(media);
    Handle frame = green_frame();
    err = AddMediaSample(media, frame, 0, 32, 600, (SampleDescriptionHandle)raw_description(), 1, 0, NULL);
    OSErr ended = EndMediaEdits(media);
    InsertMediaIntoTrack(own, 0, 0, 600, 0x10000);
    SetTrackLayer(own, 1);
    printf("%s: new media sample %d, end edits %d\n", label, err, ended);
    printf("%s: shows the original on top %d\n", label, shows(movie, red_blue[0]));
    SetTrackEnabled(GetMovieIndTrack(movie, 1), 0);
    SetTrackEnabled(own, 0);
    printf("%s: background shows behind it %d\n", label, shows(movie, green));
    SetTrackEnabled(GetMovieIndTrack(movie, 1), 1);
    SetTrackEnabled(own, 1);

    Handle copy_ref = NULL;
    OSType copy_type = 0;
    reference(copy, &copy_ref, &copy_type);
    Movie copied = FlattenMovieDataToDataRef(movie, flattenAddMovieToDataFork, copy_ref, copy_type, 'TVOD', 0,
                                             createMovieFileDeleteCurFile);
    err = GetMoviesError();
    if (copied) DisposeMovie(copied);
    copied = NULL;
    OSErr reopened = err ? -1 : NewMovieFromDataRef(&copied, 0, NULL, copy_ref, copy_type);
    printf("%s: copy %d, reopened %d with %d video tracks\n", label, err, reopened, video_tracks(copied));
    if (copied) DisposeMovie(copied);
    DisposeMovie(movie);
    printf("%s: source unchanged %d\n", label, fingerprint(path) == before);
    unlink(copy);
}

static int spec_for(const char *path, FSSpec *spec)
{
    FSRef ref;
    if (FSPathMakeRef((const UInt8 *)path, &ref, NULL)) return 0;
    return FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, spec, NULL) == noErr;
}

static void update_in_place(const char *path, SInt8 permission, int in_memory, const char *label)
{
    unsigned long long before = fingerprint(path);
    FSSpec spec;
    short file = 0, id = 0;
    Movie movie = NULL;
    OSErr err = spec_for(path, &spec) ? OpenMovieFile(&spec, &file, permission) : fnfErr;
    if (!err) err = NewMovieFromFile(&movie, file, &id, NULL, 0, NULL);
    if (err || !movie) {
        printf("%s: open failed %d\n", label, err);
        return;
    }
    int tracks = video_tracks(movie);
    if (in_memory) qt_keep_media_in_memory(movie);
    Track own = NewMovieTrack(movie, 4 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(own, VideoMediaType, 600, NULL, 0);
    BeginMediaEdits(media);
    Handle frame = green_frame();
    OSErr added = AddMediaSample(media, frame, 0, 32, 600, (SampleDescriptionHandle)raw_description(), 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(own, 0, 0, 600, 0x10000);
    OSErr updated = UpdateMovieResource(movie, file, id, NULL);
    CloseMovieFile(file);
    DisposeMovie(movie);
    unsigned long long after = fingerprint(path);
    Handle ref = NULL;
    OSType type = 0;
    reference(path, &ref, &type);
    Movie again = NULL;
    NewMovieFromDataRef(&again, 0, NULL, ref, type);
    printf("%s: sample %d, update %d, file changed %d, new video tracks after reopening %d\n", label, added, updated,
           after != before, video_tracks(again) - tracks);
    if (again) DisposeMovie(again);
}

int main(void)
{
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
    char mov[1024], mp4[1024], copy[1024];
    snprintf(mov, sizeof(mov), "%s/qt-untouched.mov", dir);
    snprintf(mp4, sizeof(mp4), "%s/qt-untouched.mp4", dir);
    snprintf(copy, sizeof(copy), "%s/qt-untouched-copy.mov", dir);
    EnterMovies();

    Movie colors = qt_color_movie(4, 2, red_blue, 2, 1);
    Handle ref = NULL;
    OSType type = 0;
    reference(mov, &ref, &type);
    Movie flat = FlattenMovieDataToDataRef(colors, flattenAddMovieToDataFork, ref, type, 'TVOD', 0,
                                           createMovieFileDeleteCurFile);
    printf("movie fixture %d\n", flat != NULL);
    if (flat) DisposeMovie(flat);
    reference(mp4, &ref, &type);
    OSErr err = ConvertMovieToDataRef(colors, NULL, ref, type, kQTFileTypeMP4, 'TVOD', createMovieFileDeleteCurFile, NULL);
    printf("mpeg-4 fixture %d\n", err);
    DisposeMovie(colors);

    edit_opened("movie file", mov, copy);
    edit_opened("mpeg-4 file", mp4, copy);
    update_in_place(mov, fsRdPerm, 1, "read-only update");
    update_in_place(mov, fsRdWrPerm, 1, "read-write update");
    update_in_place(mov, fsRdPerm, 0, "media into a read-only file");
    update_in_place(mov, fsRdWrPerm, 0, "media into the file");

    unlink(mov);
    unlink(mp4);
    ExitMovies();
    return 0;
}
