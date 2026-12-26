// sdk: 10.6
// A MIDI file opened as a movie: from a file, from a reference to memory and by its importer, with a sound that is not
// silent.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static const unsigned char song[] = {
    'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96, 'M', 'T', 'r', 'k', 0, 0, 0, 46,
    0, 0xff, 0x51, 3, 0x07, 0xa1, 0x20, 0, 0xc0, 0, 0, 0x90, 60, 100, 96, 0x80, 60, 0, 0, 0x90, 64, 100, 96, 0x80, 64, 0,
    0, 0x90, 67, 100, 96, 0x80, 67, 0, 0, 0x90, 72, 100, 96, 0x80, 72, 0, 0, 0xff, 0x2f, 0};

static void about(const char *what, long err, Movie m)
{
    printf("%s %ld", what, err);
    if (!m) {
        printf("\n");
        return;
    }
    OSType type = 0;
    Track t = GetMovieIndTrack(m, 1);
    GetMediaHandlerDescription(GetTrackMedia(t), &type, NULL, NULL);
    double seconds = (double)GetMovieDuration(m) / GetMovieTimeScale(m);
    printf(" tracks %ld plays %d lasts two seconds %d volume %x\n", GetMovieTrackCount(m), type == SoundMediaType || type == MusicMediaType,
           seconds > 1.9 && seconds < 2.6, GetTrackVolume(t));
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    char dir[1024], path[1100];
    snprintf(dir, sizeof dir, "%s/s32-midiXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdtemp(dir);
    snprintf(path, sizeof path, "%s/song.mid", dir);
    FILE *f = fopen(path, "wb");
    fwrite(song, 1, sizeof song, f);
    fclose(f);
    CFStringRef cf = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(cf, kQTNativeDefaultPathStyle, 0, &ref, &type);
    Movie m = NULL;
    short id = 0;
    long err = NewMovieFromDataRef(&m, newMovieActive, &id, ref, type);
    about("from file", err, m);
    if (m) {
        ComponentDescription d = {MovieExportType, 'WAVE', 0, 0, 0};
        ComponentInstance ci = OpenComponent(FindNextComponent(NULL, &d));
        char out[1100];
        snprintf(out, sizeof out, "%s/song.wav", dir);
        fclose(fopen(out, "wb"));
        CFStringRef to = CFStringCreateWithCString(NULL, out, kCFStringEncodingUTF8);
        Handle out_ref = NULL;
        OSType out_type = 0;
        QTNewDataReferenceFromFullPathCFString(to, kQTNativeDefaultPathStyle, 0, &out_ref, &out_type);
        err = MovieExportToDataRef(ci, out_ref, out_type, m, NULL, 0, GetMovieDuration(m));
        int loud = 0;
        long size = 0;
        if ((f = fopen(out, "rb"))) {
            short s;
            fseek(f, 44, SEEK_SET);
            while (fread(&s, 2, 1, f) == 1) {
                if (s > 500 || s < -500) loud = 1;
                size += 2;
            }
            fclose(f);
        }
        printf("exported %ld big %d heard %d\n", err, size > 40000, loud);
        CloseComponent(ci);
        unlink(out);
        DisposeMovie(m);
    }
    Handle data = NewHandle(sizeof song), pointer = NewHandle(4);
    memcpy(*data, song, sizeof song);
    *(Handle *)*pointer = data;
    m = NULL;
    id = 0;
    err = NewMovieFromDataRef(&m, newMovieActive, &id, pointer, HandleDataHandlerSubType);
    about("from memory", err, m);
    if (m) DisposeMovie(m);
    ComponentDescription d = {MovieImportType, 'Midi', 0, 0, 0};
    ComponentInstance ci = OpenComponent(FindNextComponent(NULL, &d));
    m = NewMovie(newMovieActive);
    Track used = NULL;
    TimeValue added = 0;
    long flags = 0;
    err = MovieImportDataRef(ci, ref, type, m, NULL, &used, 0, &added, 0, &flags);
    printf("used a track %d added %d ", used != NULL, added > 1140 && added < 1560);
    about("importer", err, m);
    CloseComponent(ci);
    Component found = NULL;
    err = GetMovieImporterForDataRef(type, ref, 0, &found);
    printf("importer for the file %ld %d\n", err, found != NULL);
    unlink(path);
    rmdir(dir);
    return 0;
}
