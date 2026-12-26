#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "qt_decls.h"

static void put32(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }
static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }

int main(void)
{
    EnterMovies();
    char path[1024];
    snprintf(path, sizeof(path), "%s/qt-import.wav", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    Handle samples = qt_sine_samples(22050, 0);
    unsigned char header[44];
    memcpy(header, "RIFF", 4);
    put32(header + 4, 36 + 44100);
    memcpy(header + 8, "WAVEfmt ", 8);
    put32(header + 16, 16);
    put16(header + 20, 1);
    put16(header + 22, 1);
    put32(header + 24, 22050);
    put32(header + 28, 44100);
    put16(header + 32, 2);
    put16(header + 34, 16);
    memcpy(header + 36, "data", 4);
    put32(header + 40, 44100);
    FILE *f = fopen(path, "wb");
    fwrite(header, 1, 44, f);
    fwrite(*samples, 1, 44100, f);
    fclose(f);

    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, &ref, &type);
    Component importer = NULL;
    OSErr err = GetMovieImporterForDataRef(type, ref, 0, &importer);
    printf("importer %d found %d\n", err, importer != NULL);
    ComponentDescription wave = {MovieImportType, 'WAVE', 0, 0, 0};
    printf("wave importer registered %d\n", FindNextComponent(NULL, &wave) != NULL);

    Movie movie = NULL;
    err = NewMovieFromDataRef(&movie, newMovieActive, NULL, ref, type);
    Track track = movie ? GetMovieIndTrackType(movie, 1, SoundMediaType, movieTrackMediaType) : NULL;
    double seconds = movie ? (double)GetMovieDuration(movie) / GetMovieTimeScale(movie) : 0;
    printf("opened %d tracks %ld sound %d one second %d\n", err, movie ? GetMovieTrackCount(movie) : 0L, track != NULL,
           seconds > 0.99 && seconds < 1.01);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandle(0);
    if (track) GetMediaSampleDescription(GetTrackMedia(track), 1, (SampleDescriptionHandle)sd);
    printf("description channels %d bits %d rate %lu\n", (*sd)->numChannels, (*sd)->sampleSize,
           (unsigned long)((*sd)->sampleRate >> 16));
    if (movie) DisposeMovie(movie);
    unlink(path);
    ExitMovies();
    return 0;
}
