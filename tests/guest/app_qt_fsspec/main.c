#pragma clang diagnostic ignored "-Wpointer-sign"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../qt_decls.h"

static void add_frames(Media media)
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
    Handle data = NewHandleClear(32);
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, 32, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
    AddMediaSample(media, data, 0, 32, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
}

int main(void)
{
    char base[1024], path[1024];
    snprintf(base, sizeof(base), "%s/qt-fsspec", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdir(base, 0755);
    FSRef dir_ref;
    FSCatalogInfo info;
    FSPathMakeRef((const UInt8 *)base, &dir_ref, NULL);
    FSGetCatalogInfo(&dir_ref, kFSCatInfoNodeID, &info, NULL, NULL, NULL);
    long dir_id = (long)info.nodeID;
    EnterMovies();

    FSSpec spec;
    printf("spec %d\n", FSMakeFSSpec(-100, dir_id, "\011movie.mov", &spec));
    short ref = 0;
    Movie movie = NULL;
    OSErr err = CreateMovieFile(&spec, 'TVOD', smSystemScript, createMovieFileDeleteCurFile, &ref, &movie);
    printf("create %d movie %d\n", err, movie != NULL);
    Track track = NewMovieTrack(movie, 4 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 30, NULL, 0);
    add_frames(media);
    InsertMediaIntoTrack(track, 0, 0, 2, 0x10000);
    short res_id = 0;
    err = AddMovieResource(movie, ref, &res_id, NULL);
    printf("add resource %d id %d\n", err, res_id);
    printf("close %d\n", CloseMovieFile(ref));
    DisposeMovie(movie);
    printf("file exists %d\n", FSMakeFSSpec(-100, dir_id, "\011movie.mov", &spec));

    printf("open %d\n", OpenMovieFile(&spec, &ref, fsRdPerm));
    Movie reopened = NULL;
    res_id = 0;
    err = NewMovieFromFile(&reopened, ref, &res_id, NULL, newMovieActive, NULL);
    printf("from file %d id %d duration %ld samples %ld\n", err, res_id, reopened ? (long)GetMovieDuration(reopened) : 0L,
           reopened ? GetMediaSampleCount(GetTrackMedia(GetMovieIndTrack(reopened, 1))) : 0L);
    CloseMovieFile(ref);
    DisposeMovie(reopened);

    snprintf(path, sizeof(path), "%s/movie.mov", base);
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle data_ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, &data_ref, &type);
    FSRef resolved;
    Boolean changed = false;
    err = FSResolveAlias(NULL, (AliasHandle)data_ref, &resolved, &changed);
    char out[1024] = {0};
    FSRefMakePath(&resolved, (UInt8 *)out, sizeof(out));
    printf("alias data reference resolves %d to %s\n", err, strrchr(out, '/') ? strrchr(out, '/') + 1 : out);

    printf("delete %d gone %d\n", DeleteMovieFile(&spec), FSMakeFSSpec(-100, dir_id, "\011movie.mov", &spec));
    ExitMovies();
    rmdir(base);
    return 0;
}
