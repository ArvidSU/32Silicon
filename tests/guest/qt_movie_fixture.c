#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "qt_decls.h"

enum { kWidth = 64, kHeight = 48, kFrames = 3, kRate = 22050 };

static void reference(const char *path, Handle *ref, OSType *type)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, ref, type);
    CFRelease(text);
}

int main(int argc, char **argv)
{
    char path[1024], flat[1024];
    if (argc > 1) {
        snprintf(path, sizeof(path), "%s", argv[1]);
    } else {
        const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
        snprintf(path, sizeof(path), "%s/qt-fixture.mov", dir);
    }
    snprintf(flat, sizeof(flat), "%s.flat.mov", path);
    EnterMovies();
    Handle ref = NULL, flat_ref = NULL;
    OSType type = 0, flat_type = 0;
    reference(path, &ref, &type);
    reference(flat, &flat_ref, &flat_type);

    DataHandler storage = NULL;
    Movie movie = NULL;
    OSErr err = CreateMovieStorage(ref, type, 'TVOD', (ScriptCode)-1, createMovieFileDeleteCurFile, &storage, &movie);
    if (err) {
        printf("create failed %d\n", err);
        return 1;
    }

    Track video = NewMovieTrack(movie, kWidth << 16, kHeight << 16, 0);
    Media frames = NewTrackMedia(video, VideoMediaType, 30, ref, type);
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*desc)->idSize = sizeof(ImageDescription);
    (*desc)->cType = 'raw ';
    (*desc)->width = kWidth;
    (*desc)->height = kHeight;
    (*desc)->hRes = (*desc)->vRes = 72 << 16;
    (*desc)->frameCount = 1;
    (*desc)->depth = 32;
    (*desc)->clutID = -1;
    BeginMediaEdits(frames);
    for (int k = 0; k < kFrames; ++k) {
        Handle data = NewHandle(kWidth * kHeight * 4);
        memset(*data, 0x40 * (k + 1), kWidth * kHeight * 4);
        AddMediaSample(frames, data, 0, kWidth * kHeight * 4, 10, (SampleDescriptionHandle)desc, 1, 0, NULL);
        DisposeHandle(data);
    }
    EndMediaEdits(frames);
    InsertMediaIntoTrack(video, 0, 0, GetMediaDuration(frames), 0x10000);

    Track sound = NewMovieTrack(movie, 0, 0, 0x100);
    Media audio = NewTrackMedia(sound, SoundMediaType, kRate, ref, type);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)kRate << 16;
    Handle samples = NewHandleClear(kRate * 2);
    BeginMediaEdits(audio);
    AddMediaSample(audio, samples, 0, kRate * 2, 1, (SampleDescriptionHandle)sd, kRate, 0, NULL);
    EndMediaEdits(audio);
    InsertMediaIntoTrack(sound, 0, 0, kRate, 0x10000);

    err = AddMovieToStorage(movie, storage);
    CloseMovieStorage(storage);
    long before = 1L << 6;
    Movie flattened = FlattenMovieDataToDataRef(movie, flattenAddMovieToDataFork | flattenCompressMovieResource | before,
                                                flat_ref, flat_type, 'TVOD', (ScriptCode)-1, createMovieFileDeleteCurFile);
    Fixed width = 0, height = 0;
    GetTrackDimensions(video, &width, &height);
    printf("save %d flatten %d tracks %ld duration %ld scale %ld size %ld %ld\n", err, flattened != NULL,
           GetMovieTrackCount(movie), (long)GetMovieDuration(movie), (long)GetMovieTimeScale(movie),
           (long)(width >> 16), (long)(height >> 16));
    DisposeMovie(flattened);
    DisposeMovie(movie);
    ExitMovies();
    if (argc <= 1) {
        unlink(path);
        unlink(flat);
    }
    return 0;
}
