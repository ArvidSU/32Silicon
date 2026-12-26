#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "qt_decls.h"

static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static unsigned char *slurp(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *bytes = malloc((size_t)*size);
    fread(bytes, 1, (size_t)*size, f);
    fclose(f);
    return bytes;
}

static const unsigned char *find_atom(const unsigned char *start, long length, const char *type)
{
    long at = 0;
    while (at + 8 <= length) {
        unsigned long size = be32(start + at);
        if (size < 8 || at + (long)size > length) return NULL;
        if (!memcmp(start + at + 4, type, 4)) return start + at;
        at += (long)size;
    }
    return NULL;
}

static void reference(const char *path, Handle *ref, OSType *type)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    OSErr err = QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, ref, type);
    if (err) printf("data reference for %s failed %d\n", path, err);
    CFRelease(text);
}

static int sample_byte(Movie movie, TimeValue time)
{
    Media media = GetTrackMedia(GetMovieIndTrack(movie, 1));
    Handle out = NewHandle(0);
    long size = 0;
    OSErr err = GetMediaSample(media, out, 0, &size, time, NULL, NULL, NULL, NULL, 1, NULL, NULL);
    int value = err || size != 32 ? -1 : (*out)[0];
    DisposeHandle(out);
    return value;
}

static void add_frame(Media media, int value)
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
    Handle data = NewHandle(32);
    memset(*data, value, 32);
    AddMediaSample(media, data, 0, 32, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
}

int main(void)
{
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/";
    char path[1024], flat[1024], packed[1024];
    snprintf(path, sizeof(path), "%s/qt-file-test.mov", dir);
    snprintf(flat, sizeof(flat), "%s/qt-file-flat.mov", dir);
    snprintf(packed, sizeof(packed), "%s/qt-file-packed.mov", dir);
    EnterMovies();

    Handle ref = NULL, flat_ref = NULL, packed_ref = NULL;
    OSType type = 0, flat_type = 0, packed_type = 0;
    reference(path, &ref, &type);
    reference(flat, &flat_ref, &flat_type);
    reference(packed, &packed_ref, &packed_type);
    qt_print_type("reference type", type);

    DataHandler storage = NULL;
    Movie movie = NULL;
    OSErr err = CreateMovieStorage(ref, type, 'TVOD', (ScriptCode)-1, createMovieFileDeleteCurFile, &storage, &movie);
    printf("create %d movie %d\n", err, movie != NULL);
    Track track = NewMovieTrack(movie, 4 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 30, ref, type);
    BeginMediaEdits(media);
    add_frame(media, 0x11);
    add_frame(media, 0x22);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 2, 0x10000);
    printf("add to storage %d\n", AddMovieToStorage(movie, storage));
    printf("close storage %d\n", CloseMovieStorage(storage));
    DisposeMovie(movie);

    long size = 0;
    unsigned char *bytes = slurp(path, &size);
    const unsigned char *moov = bytes ? find_atom(bytes, size, "moov") : NULL;
    const unsigned char *mdat = bytes ? find_atom(bytes, size, "mdat") : NULL;
    printf("file has moov %d mdat %d\n", moov != NULL, mdat != NULL);
    const unsigned char *mvhd = moov ? find_atom(moov + 8, (long)be32(moov) - 8, "mvhd") : NULL;
    printf("mvhd scale %lu duration %lu\n", mvhd ? be32(mvhd + 20) : 0, mvhd ? be32(mvhd + 24) : 0);
    free(bytes);

    Movie reopened = NULL;
    err = NewMovieFromDataRef(&reopened, newMovieActive, NULL, ref, type);
    printf("reopen %d tracks %ld duration %ld\n", err, reopened ? GetMovieTrackCount(reopened) : 0L,
           reopened ? (long)GetMovieDuration(reopened) : 0L);
    Media reread = GetTrackMedia(GetMovieIndTrack(reopened, 1));
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
    long count = 0;
    Handle out = NewHandle(0);
    GetMediaSample(reread, out, 0, &size, 1, NULL, NULL, (SampleDescriptionHandle)desc, NULL, 1, &count, NULL);
    printf("media scale %ld samples %ld\n", (long)GetMediaTimeScale(reread), GetMediaSampleCount(reread));
    qt_print_type("codec", (*desc)->cType);
    printf("description %d x %d depth %d, bytes %02x %02x\n", (*desc)->width, (*desc)->height, (*desc)->depth,
           sample_byte(reopened, 0), sample_byte(reopened, 1));

    Handle public_movie = NewHandle(0);
    err = PutMovieIntoHandle(reopened, public_movie);
    unsigned char *h = (unsigned char *)*public_movie;
    printf("into handle %d moov %d size matches %d\n", err, !memcmp(h + 4, "moov", 4),
           (long)be32(h) == (long)GetHandleSize(public_movie));
    Movie from_handle = NULL;
    Boolean changed = false;
    err = NewMovieFromHandle(&from_handle, public_movie, newMovieActive, &changed);
    printf("from handle %d duration %ld byte %02x\n", err, (long)GetMovieDuration(from_handle), sample_byte(from_handle, 0));

    Movie flattened = FlattenMovieDataToDataRef(reopened, flattenAddMovieToDataFork, flat_ref, flat_type, 'TVOD',
                                                (ScriptCode)-1, createMovieFileDeleteCurFile);
    printf("flatten %d err %d\n", flattened != NULL, GetMoviesError());
    Movie compressed = FlattenMovieDataToDataRef(reopened, flattenAddMovieToDataFork | flattenCompressMovieResource,
                                                 packed_ref, packed_type, 'TVOD', (ScriptCode)-1,
                                                 createMovieFileDeleteCurFile);
    printf("compressed flatten %d err %d\n", compressed != NULL, GetMoviesError());
    DisposeMovie(flattened);
    DisposeMovie(compressed);
    DisposeMovie(from_handle);
    DisposeMovie(reopened);

    bytes = slurp(packed, &size);
    moov = bytes ? find_atom(bytes, size, "moov") : NULL;
    printf("packed has cmov %d\n", moov && find_atom(moov + 8, (long)be32(moov) - 8, "cmov") != NULL);
    free(bytes);

    unlink(path);
    Movie standalone = NULL, unpacked = NULL;
    err = NewMovieFromDataRef(&standalone, newMovieActive, NULL, flat_ref, flat_type);
    printf("flat reopen %d duration %ld bytes %02x %02x\n", err, (long)GetMovieDuration(standalone),
           sample_byte(standalone, 0), sample_byte(standalone, 1));
    err = NewMovieFromDataRef(&unpacked, newMovieActive, NULL, packed_ref, packed_type);
    printf("packed reopen %d duration %ld bytes %02x %02x\n", err, (long)GetMovieDuration(unpacked),
           sample_byte(unpacked, 0), sample_byte(unpacked, 1));
    DisposeMovie(standalone);
    DisposeMovie(unpacked);
    unlink(flat);
    unlink(packed);
    ExitMovies();
    printf("done\n");
    return 0;
}
