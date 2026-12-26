// sdk: 10.6
// Movies kept as 'moov' resources: where CreateMovieFile, AddMovieResource and FlattenMovie put a movie,
// which one NewMovieFromFile and NewMovieFromDataRef open, and what counts as a change to a movie.
// Expected results are those of Mac OS X 10.7.5.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static char base[1024];
static long directory;

static void spec_of(const char *name, FSSpec *spec)
{
    Str255 p;
    p[0] = strlen(name);
    memcpy(p + 1, name, p[0]);
    FSMakeFSSpec(-100, directory, p, spec);
}

static int data_fork_movies(const char *name)
{
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", base, name);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    UInt8 h[8];
    int n = 0;
    for (long at = 0; !fseek(f, at, SEEK_SET) && fread(h, 1, 8, f) == 8;) {
        UInt32 size = (UInt32)h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3];
        n += !memcmp(h + 4, "moov", 4);
        if (size < 8) break;
        at += size;
    }
    fclose(f);
    return n;
}

static void state(const char *name)
{
    printf("  data fork movies %d", data_fork_movies(name));
    FSSpec spec;
    spec_of(name, &spec);
    short was = CurResFile(), file = FSpOpenResFile(&spec, fsRdPerm);
    if (file <= 0) {
        printf(", no resource fork\n");
        return;
    }
    UseResFile(file);
    printf(", resources %d", Count1Resources('moov'));
    for (int k = 1; k <= Count1Resources('moov'); ++k) {
        Handle h = Get1IndResource('moov', k);
        short id;
        ResType type;
        Str255 title;
        GetResInfo(h, &id, &type, title);
        printf(" [%d \"%.*s\" %.4s]", id, title[0], title + 1, GetHandleSize(h) > 8 ? *h + 4 : "none");
    }
    printf("\n");
    CloseResFile(file);
    UseResFile(was);
}

static Track add_frames(Movie movie, int frames)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 4;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Track track = NewMovieTrack(movie, 4 << 16, 4 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
    Handle h = NewHandleClear(64);
    BeginMediaEdits(media);
    for (int k = 0; k < frames; ++k) AddMediaSample(media, h, 0, 64, 100, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames * 100, 0x10000);
    DisposeHandle(h);
    DisposeHandle((Handle)d);
    return track;
}

static void load(const char *name, int id, const char *label)
{
    FSSpec spec;
    spec_of(name, &spec);
    short file = 0, found = id;
    Movie movie = NULL;
    Str255 title = "\p";
    Boolean changed = 7;
    OSErr opened = OpenMovieFile(&spec, &file, fsRdPerm);
    OSErr err = NewMovieFromFile(&movie, file, &found, title, newMovieActive, &changed);
    printf("  open %s: %d %d movie %d id %d \"%.*s\" references changed %d duration %ld", label, opened, err, movie != NULL,
           found, title[0], title + 1, changed, movie ? (long)GetMovieDuration(movie) : -1L);
    if (movie) {
        Media media = GetTrackMedia(GetMovieIndTrack(movie, 1));
        Handle h = NewHandle(0);
        long size = 0;
        err = GetMediaSample(media, h, 0, &size, 0, NULL, NULL, NULL, NULL, 1, NULL, NULL);
        printf(" sample %d %ld changed %d", err, size, HasMovieChanged(movie));
        DisposeHandle(h);
        DisposeMovie(movie);
    }
    printf(" close %d\n", CloseMovieFile(file));
}

static void files(void)
{
    static const long flags[] = {createMovieFileDeleteCurFile,
                                 createMovieFileDeleteCurFile | createMovieFileDontCreateResFile};
    static const short wanted[] = {0, movieInDataForkResID, 5, 0};
    for (int f = 0; f < 2; ++f) {
        for (int how = 0; how < 4; ++how) {
            FSSpec spec;
            spec_of("movie.mov", &spec);
            short file = 0, id = wanted[how], before = CurResFile();
            Movie movie = NULL;
            printf("create %d", CreateMovieFile(&spec, 'TVOD', smSystemScript, flags[f], &file, &movie));
            printf(" resource file %d open as current %d\n", !f, CurResFile() == file);
            add_frames(movie, 2);
            OSErr err = AddMovieResource(movie, file, how == 3 ? NULL : &id, "\pfirst");
            printf(" add %d id %d changed %d\n", err, id, HasMovieChanged(movie));
            state("movie.mov");
            add_frames(movie, 3);
            err = UpdateMovieResource(movie, file, id, "\prenamed");
            printf(" update %d changed %d\n", err, HasMovieChanged(movie));
            short second = 0;
            err = AddMovieResource(movie, file, &second, "\psecond");
            printf(" add again %d id %d\n", err, second);
            printf(" close %d", CloseMovieFile(file));
            printf(" current file restored %d\n", CurResFile() == before);
            DisposeMovie(movie);
            state("movie.mov");
            load("movie.mov", 0, "first");
            load("movie.mov", movieInDataForkResID, "data fork");
            load("movie.mov", 128, "128");
            load("movie.mov", 99, "missing");
            OpenMovieFile(&spec, &file, fsRdWrPerm);
            printf(" remove %d", RemoveMovieResource(file, id));
            printf(" again %d\n", RemoveMovieResource(file, id));
            CloseMovieFile(file);
            load("movie.mov", 0, "first");
            printf(" delete %d\n", DeleteMovieFile(&spec));
        }
    }
}

static void other_ways(void)
{
    FSSpec spec, copy;
    spec_of("source.mov", &spec);
    spec_of("copy.mov", &copy);
    short file = 0, id = 0;
    Movie movie = NULL;
    CreateMovieFile(&spec, 'TVOD', smSystemScript, createMovieFileDeleteCurFile, &file, &movie);
    add_frames(movie, 2);
    AddMovieResource(movie, file, &id, NULL);
    CloseMovieFile(file);
    char path[1200];
    snprintf(path, sizeof(path), "%s/source.mov", base);
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(text, kQTNativeDefaultPathStyle, 0, &ref, &type);
    static const short ids[] = {0, 128, movieInDataForkResID, 77};
    for (int k = 0; k < 5; ++k) {
        Movie opened = NULL;
        id = k < 4 ? ids[k] : 0;
        OSErr err = NewMovieFromDataRef(&opened, newMovieActive, k < 4 ? &id : NULL, ref, type);
        printf("data reference %d: %d id %d duration %ld\n", k, err, id, opened ? (long)GetMovieDuration(opened) : -1L);
        if (opened) DisposeMovie(opened);
    }
    short data = 0;
    Movie opened = NULL;
    FSpOpenDF(&spec, fsRdPerm, &data);
    id = 0;
    OSErr err = NewMovieFromFile(&opened, data, &id, NULL, newMovieActive, NULL);
    printf("opened data fork: %d id %d\n", err, id);
    FSClose(data);

    for (int f = 0; f < 2; ++f) {
        for (int how = 0; how < 4; ++how) {
            if (f && how == 1) continue;
            id = how == 1 ? movieInDataForkResID : how == 2 ? 9 : 0;
            FlattenMovie(movie, f ? flattenAddMovieToDataFork : 0, &copy, 'TVOD', smSystemScript,
                         createMovieFileDeleteCurFile, how == 3 ? NULL : &id, "\pflat");
            printf("flatten %d %d: %d id %d\n", f, how, GetMoviesError(), id);
            state("copy.mov");
            load("copy.mov", 0, "first");
            DeleteMovieFile(&copy);
        }
        Movie flat = FlattenMovieData(movie, f ? flattenAddMovieToDataFork : 0, &copy, 'TVOD', smSystemScript,
                                      createMovieFileDeleteCurFile);
        printf("flatten data %d: %d movie %d changed %d\n", f, GetMoviesError(), flat != NULL, flat ? HasMovieChanged(flat) : -1);
        state("copy.mov");
        if (flat) DisposeMovie(flat);
        DeleteMovieFile(&copy);
    }
    printf("no such file: new %d", NewMovieFromFile(&opened, 9999, NULL, NULL, 0, NULL));
    printf(" add %d", AddMovieResource(movie, 9999, NULL, NULL));
    printf(" update %d", UpdateMovieResource(movie, 9999, 128, NULL));
    printf(" remove %d", RemoveMovieResource(9999, 128));
    printf(" close %d\n", CloseMovieFile(9999));
    DisposeMovie(movie);
    printf("delete %d\n", DeleteMovieFile(&spec));
}

static Movie changing;

static void changed(const char *what)
{
    printf(" %s %d", what, HasMovieChanged(changing));
    ClearMovieChanged(changing);
}

static void changes(void)
{
    changing = NewMovie(newMovieActive);
    qt_keep_media_in_memory(changing);
    printf("changed: new %d", HasMovieChanged(changing));
    Track track = add_frames(changing, 2);
    changed("samples");
    changed("cleared");
    MatrixRecord matrix;
    SetIdentityMatrix(&matrix);
    SetMovieMatrix(changing, &matrix);
    changed("same matrix");
    SetTrackMatrix(track, &matrix);
    changed("same track matrix");
    matrix.matrix[2][0] = 3 << 16;
    SetMovieMatrix(changing, &matrix);
    changed("matrix");
    SetTrackMatrix(track, &matrix);
    changed("track matrix");
    Rect box = {5, 5, 9, 9};
    SetMovieBox(changing, &box);
    changed("box");
    RgnHandle region = NewRgn();
    SetRectRgn(region, 0, 0, 2, 2);
    SetMovieDisplayClipRgn(changing, region);
    changed("display clip");
    SetMovieClipRgn(changing, region);
    changed("clip");
    SetTrackClipRgn(track, region);
    changed("track clip");
    printf("\nchanged:");
    SetMovieTimeValue(changing, 30);
    changed("time");
    SetMovieVolume(changing, 20);
    changed("volume");
    SetMovieRate(changing, 0);
    changed("rate");
    SetMovieActive(changing, false);
    changed("active");
    SetMovieActiveSegment(changing, 10, 20);
    changed("segment");
    SetMovieSelection(changing, 10, 20);
    changed("selection");
    SetMoviePreferredVolume(changing, 20);
    changed("preferred volume");
    SetMoviePreferredRate(changing, 0x8000);
    changed("preferred rate");
    SetMoviePosterTime(changing, 0);
    changed("same poster time");
    SetMoviePosterTime(changing, 10);
    changed("poster time");
    SetMoviePreviewTime(changing, 0, 10);
    changed("preview");
    SetMovieTimeScale(changing, 1200);
    changed("time scale");
    printf("\nchanged:");
    SetTrackVolume(track, 20);
    changed("track volume");
    SetTrackVolume(track, 20);
    changed("same volume");
    SetTrackEnabled(track, true);
    changed("same enabled");
    SetTrackLayer(track, 0);
    changed("same layer");
    SetTrackLayer(track, 2);
    changed("layer");
    SetTrackDimensions(track, 9 << 16, 9 << 16);
    changed("dimensions");
    SetTrackOffset(track, 10);
    changed("offset");
    SetTrackUsage(track, trackUsageInMovie);
    changed("usage");
    SetTrackAlternate(track, NULL);
    changed("alternate");
    long value = 0;
    SetUserDataItem(GetMovieUserData(changing), &value, 4, 'abcd', 1);
    changed("user data");
    SetUserDataItem(GetTrackUserData(track), &value, 4, 'abcd', 1);
    changed("track user data");
    SetUserDataItem(GetMediaUserData(GetTrackMedia(track)), &value, 4, 'abcd', 1);
    changed("media user data");
    SetMediaLanguage(GetTrackMedia(track), 5);
    changed("language");
    SetMediaQuality(GetTrackMedia(track), mediaQualityBetter);
    changed("quality");
    ScaleMovieSegment(changing, 0, 100, 200);
    changed("scaled");
    printf("\n");
    DisposeRgn(region);
    DisposeMovie(changing);
}

int main(void)
{
    snprintf(base, sizeof(base), "%s/qt-movie-resources", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdir(base, 0755);
    FSRef ref;
    FSCatalogInfo info;
    FSPathMakeRef((const UInt8 *)base, &ref, NULL);
    FSGetCatalogInfo(&ref, kFSCatInfoNodeID, &info, NULL, NULL, NULL);
    directory = (long)info.nodeID;
    EnterMovies();
    files();
    other_ways();
    changes();
    rmdir(base);
    return 0;
}
