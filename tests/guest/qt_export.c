#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "qt_decls.h"

static void reference(const char *path, Handle *ref, OSType *type)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, ref, type);
    CFRelease(text);
}

static int file_bytes(const char *path, long offset, const char *expect, size_t count)
{
    char buffer[16] = {0};
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, offset, SEEK_SET);
    size_t n = fread(buffer, 1, count, f);
    fclose(f);
    return n == count && !memcmp(buffer, expect, count);
}

static OSErr export_to(Movie movie, OSType kind, const char *path)
{
    MovieExportComponent exporter = NULL;
    OSErr err = OpenADefaultComponent(MovieExportType, kind, &exporter);
    if (err) return err;
    Handle ref = NULL;
    OSType type = 0;
    close(open(path, O_CREAT | O_RDWR, 0644));
    reference(path, &ref, &type);
    err = (OSErr)MovieExportToDataRef(exporter, ref, type, movie, NULL, 0, GetMovieDuration(movie));
    CloseComponent(exporter);
    return err;
}

int main(void)
{
    EnterMovies();
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char aiff[1024], wave[1024], mp4[1024];
    snprintf(aiff, sizeof(aiff), "%s/qt-export.aiff", dir);
    snprintf(wave, sizeof(wave), "%s/qt-export.wav", dir);
    snprintf(mp4, sizeof(mp4), "%s/qt-export.mp4", dir);

    Movie sound = qt_sine_movie();
    printf("aiff %d form %d type %d\n", export_to(sound, kQTFileTypeAIFF, aiff), file_bytes(aiff, 0, "FORM", 4),
           file_bytes(aiff, 8, "AIFF", 4));
    printf("wave %d riff %d type %d\n", export_to(sound, kQTFileTypeWave, wave), file_bytes(wave, 0, "RIFF", 4),
           file_bytes(wave, 8, "WAVE", 4));

    static const unsigned char colors[2][4] = {{0xFF, 0xFF, 0x80, 0}, {0xFF, 0, 0x80, 0xFF}};
    Movie video = qt_color_movie(64, 48, colors, 2, 10);
    TimeValue duration = GetMovieDuration(video);
    printf("mpeg-4 %d ftyp %d\n", export_to(video, kQTFileTypeMP4, mp4), file_bytes(mp4, 4, "ftyp", 4));
    Handle ref = NULL;
    OSType type = 0;
    reference(mp4, &ref, &type);
    Movie reread = NULL;
    OSErr err = NewMovieFromDataRef(&reread, newMovieActive, NULL, ref, type);
    double ratio = reread ? (double)GetMovieDuration(reread) / GetMovieTimeScale(reread) * GetMovieTimeScale(video) / duration : 0;
    printf("mpeg-4 reopens %d video track %d duration close %d\n", err,
           reread && GetMovieIndTrackType(reread, 1, VideoMediaType, movieTrackMediaType) != NULL, ratio > 0.9 && ratio < 1.1);

    MovieExportComponent exporter = NULL;
    OpenADefaultComponent(MovieExportType, kQTFileTypeAIFF, &exporter);
    QTAtomContainer settings = NULL;
    OSErr got = (OSErr)MovieExportGetSettingsAsAtomContainer(exporter, &settings);
    OSErr set = settings ? (OSErr)MovieExportSetSettingsFromAtomContainer(exporter, settings) : -1;
    printf("export settings %d %d %d\n", got, settings != NULL, set);
    CloseComponent(exporter);

    ComponentInstance first = NULL, second = NULL;
    OpenADefaultComponent(StandardCompressionType, StandardCompressionSubType, &first);
    OpenADefaultComponent(StandardCompressionType, StandardCompressionSubType, &second);
    SCSpatialSettings spatial = {'jpeg', anyCodec, 32, codecHighQuality}, back;
    memset(&back, 0, sizeof(back));
    OSErr info = (OSErr)SCSetInfo(first, scSpatialSettingsType, &spatial);
    QTAtomContainer compression = NULL;
    OSErr saved = (OSErr)SCGetSettingsAsAtomContainer(first, &compression);
    OSErr loaded = (OSErr)SCSetSettingsFromAtomContainer(second, compression);
    SCGetInfo(second, scSpatialSettingsType, &back);
    printf("standard compression %d %d %d carried %d\n", info, saved, loaded,
           back.codecType == 'jpeg' && back.spatialQuality == codecHighQuality && back.depth == 32);
    CloseComponent(first);
    CloseComponent(second);
    unlink(aiff);
    unlink(wave);
    unlink(mp4);
    ExitMovies();
    return 0;
}
