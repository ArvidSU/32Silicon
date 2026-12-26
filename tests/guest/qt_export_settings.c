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

static void put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static void put16(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}

static void child(QTAtomContainer c, QTAtom parent, OSType type, long size, void *data)
{
    QTInsertChild(c, parent, type, 1, 0, size, data, NULL);
}

static Movie test_movie(void)
{
    static const unsigned char colours[2][4] = {{0xFF, 0xC0, 0x40, 0x40}, {0xFF, 0x40, 0x40, 0xC0}};
    Movie movie = qt_color_movie(320, 240, colours, 2, 2);
    Track track = NewMovieTrack(movie, 0, 0, 0x100);
    Media media = NewTrackMedia(track, SoundMediaType, 22050, NULL, 0);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)22050 << 16;
    BeginMediaEdits(media);
    AddMediaSample(media, qt_sine_samples(22050, 1), 0, 44100, 1, (SampleDescriptionHandle)sd, 22050, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 22050, 0x10000);
    return movie;
}

static QTAtomContainer compression_settings(OSType video, int width, int height, int fps, OSType sound, int rate, int mpeg4)
{
    QTAtomContainer c = NULL;
    QTNewAtomContainer(&c);
    QTAtom vide = 0, soun = 0;
    QTInsertChild(c, kParentAtomIsContainer, 'vide', 1, 0, 0, NULL, &vide);
    unsigned char sptl[14] = {0}, tprl[12] = {0}, w[4], h[4];
    put32(sptl, video);
    put16(sptl + 8, 24);
    put32(sptl + 10, 0x300);
    put32(tprl, 0x200);
    put32(tprl + 4, (unsigned long)fps << 16);
    put32(tprl + 8, (unsigned long)fps * 2);
    put32(w, (unsigned long)width << 16);
    put32(h, (unsigned long)height << 16);
    child(c, vide, 'sptl', sizeof(sptl), sptl);
    child(c, vide, 'tprl', sizeof(tprl), tprl);
    child(c, vide, 'wdth', 4, w);
    child(c, vide, 'hegt', 4, h);
    QTInsertChild(c, kParentAtomIsContainer, 'soun', 1, 0, 0, NULL, &soun);
    unsigned char ssct[4], ssrt[4], ssss[2], sscc[2];
    put32(ssct, sound);
    put32(ssrt, (unsigned long)rate << 16);
    put16(ssss, 16);
    put16(sscc, 2);
    child(c, soun, 'ssct', 4, ssct);
    child(c, soun, 'ssrt', 4, ssrt);
    child(c, soun, 'ssss', 2, ssss);
    child(c, soun, 'sscc', 2, sscc);
    unsigned char yes = 1, simple[4], aac[4];
    put32(simple, 'pro1');
    put32(aac, 'aac ');
    child(c, kParentAtomIsContainer, 'envi', mpeg4 ? 4 : 1, mpeg4 ? simple : &yes);
    child(c, kParentAtomIsContainer, 'enso', mpeg4 ? 4 : 1, mpeg4 ? aac : &yes);
    if (mpeg4) child(c, kParentAtomIsContainer, 'asrt', 4, ssrt);
    return c;
}

static OSErr export_with(Movie movie, OSType kind, QTAtomContainer settings, const char *path)
{
    MovieExportComponent exporter = NULL;
    OSErr err = OpenADefaultComponent(MovieExportType, kind, &exporter);
    if (err) return err;
    if (settings) MovieExportSetSettingsFromAtomContainer(exporter, settings);
    Handle ref = NULL;
    OSType type = 0;
    close(open(path, O_CREAT | O_RDWR, 0644));
    reference(path, &ref, &type);
    err = (OSErr)MovieExportToDataRef(exporter, ref, type, movie, NULL, 0, GetMovieDuration(movie));
    CloseComponent(exporter);
    return err;
}

static Movie open_movie(const char *path)
{
    Handle ref = NULL;
    OSType type = 0;
    reference(path, &ref, &type);
    Movie movie = NULL;
    NewMovieFromDataRef(&movie, newMovieActive, NULL, ref, type);
    return movie;
}

static const char *colour_at(Movie movie, double seconds, int width, int height)
{
    Rect r = {0, 0, (short)height, (short)width};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    SetMovieGWorld(movie, gw, NULL);
    SetMovieBox(movie, &r);
    SetMovieTimeValue(movie, (TimeValue)(seconds * GetMovieTimeScale(movie)));
    UpdateMovie(movie);
    MoviesTask(movie, 0);
    PixMapHandle pm = GetGWorldPixMap(gw);
    const unsigned char *p = (const unsigned char *)GetPixBaseAddr(pm) + (height / 2) * GetPixRowBytes(pm) + (width / 2) * 4;
    const char *name = p[1] > 150 && p[2] < 100 && p[3] < 100 ? "red" : p[3] > 150 && p[1] < 100 && p[2] < 100 ? "blue" : "other";
    SetMovieGWorld(movie, NULL, NULL);
    DisposeGWorld(gw);
    return name;
}

static void describe(const char *label, Movie movie, int width, int height)
{
    Track video = movie ? GetMovieIndTrackType(movie, 1, VideoMediaType, movieTrackMediaType) : NULL;
    Track sound = movie ? GetMovieIndTrackType(movie, 1, SoundMediaType, movieTrackMediaType) : NULL;
    printf("%s: video %d sound %d\n", label, video != NULL, sound != NULL);
    if (video) {
        Media media = GetTrackMedia(video);
        ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandle(0);
        GetMediaSampleDescription(media, 1, (SampleDescriptionHandle)d);
        double seconds = (double)GetMediaDuration(media) / GetMediaTimeScale(media);
        long frames = GetMediaSampleCount(media);
        printf("  %s", label);
        qt_print_type(" video codec", (*d)->cType);
        printf("  video %dx%d, %ld frames, %.1f seconds, first %s, second %s\n", (*d)->width, (*d)->height, frames, seconds, colour_at(movie, 0.25, width, height),
               colour_at(movie, 0.75, width, height));
    }
    if (sound) {
        SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandle(0);
        GetMediaSampleDescription(GetTrackMedia(sound), 1, (SampleDescriptionHandle)sd);
        qt_print_type("  sound format", (OSType)(*sd)->dataFormat);
        printf("  sound %lu Hz, %d channels\n", (unsigned long)((*sd)->sampleRate >> 16), (*sd)->numChannels);
    }
}

static void check_tone(const char *label, const char *wave)
{
    FILE *f = fopen(wave, "rb");
    unsigned char header[44];
    long crossings = 0, count = 0;
    double energy = 0;
    if (f && fread(header, 1, 44, f) == 44) {
        int channels = header[22], previous = 0;
        short frame[8];
        while (fread(frame, 2, (size_t)channels, f) == (size_t)channels) {
            if (count && (frame[0] >= 0) != (previous >= 0)) crossings++;
            energy += (double)frame[0] * frame[0];
            previous = frame[0];
            count++;
        }
        unsigned rate = header[24] | header[25] << 8 | header[26] << 16 | (unsigned)header[27] << 24;
        double seconds = rate ? (double)count / rate : 0, hz = seconds ? crossings / 2.0 / seconds : 0;
        double rms = count ? __builtin_sqrt(energy / count) : 0;
        printf("%s: 440 Hz %d, level %d\n", label, hz > 420 && hz < 460, rms > 4000 && rms < 7500);
    } else {
        printf("%s: no wave file\n", label);
    }
    if (f) fclose(f);
}

int main(void)
{
    EnterMovies();
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char mov[1024], wav[1024], mp4[1024], pal[1024], ntsc[1024];
    snprintf(mov, sizeof(mov), "%s/qt-settings.mov", dir);
    snprintf(wav, sizeof(wav), "%s/qt-settings.wav", dir);
    snprintf(mp4, sizeof(mp4), "%s/qt-settings.mp4", dir);
    snprintf(pal, sizeof(pal), "%s/qt-settings-pal.dv", dir);
    snprintf(ntsc, sizeof(ntsc), "%s/qt-settings-ntsc.dv", dir);
    Movie movie = test_movie();

    QTAtomContainer web = compression_settings('avc1', 160, 120, 15, 'mp4a', 32000, 0);
    printf("quicktime export %d\n", export_with(movie, 'MooV', web, mov));
    Movie exported = open_movie(mov);
    describe("quicktime movie", exported, 160, 120);
    printf("aac to wave %d\n", exported ? export_with(exported, kQTFileTypeWave, NULL, wav) : -1);
    check_tone("decoded aac", wav);
    if (exported) DisposeMovie(exported);

    QTAtomContainer mpeg4 = compression_settings('mp4v', 160, 120, 15, 'mp4a', 48000, 1);
    printf("mpeg-4 export %d\n", export_with(movie, kQTFileTypeMP4, mpeg4, mp4));
    Movie reread = open_movie(mp4);
    describe("mpeg-4 movie", reread, 160, 120);
    if (reread) DisposeMovie(reread);

    QTAtomContainer dv = NULL;
    QTNewAtomContainer(&dv);
    unsigned char no = 0, yes = 1, dvcf[4], ssrt[4];
    put32(dvcf, 'dvp ');
    put32(ssrt, 48000UL << 16);
    child(dv, kParentAtomIsContainer, kQTSettingsDVExportNTSC, 1, &no);
    child(dv, kParentAtomIsContainer, 'lock', 1, &yes);
    child(dv, kParentAtomIsContainer, 'dvcf', 4, dvcf);
    child(dv, kParentAtomIsContainer, 'ssrt', 4, ssrt);
    printf("dvcpro pal export %d\n", export_with(movie, kQTFileTypeDVC, dv, pal));
    Movie dvpro = open_movie(pal);
    Track dvtrack = dvpro ? GetMovieIndTrackType(dvpro, 1, VideoMediaType, movieTrackMediaType) : NULL;
    ImageDescriptionHandle dd = (ImageDescriptionHandle)NewHandle(0);
    if (dvtrack) GetMediaSampleDescription(GetTrackMedia(dvtrack), 1, (SampleDescriptionHandle)dd);
    qt_print_type("  dvcpro codec", dvtrack ? (*dd)->cType : 0);
    QTAtomContainer dvn = NULL;
    QTNewAtomContainer(&dvn);
    child(dvn, kParentAtomIsContainer, kQTSettingsDVExportNTSC, 1, &yes);
    child(dvn, kParentAtomIsContainer, 'dvcf', 4, dvcf);
    child(dvn, kParentAtomIsContainer, 'ssrt', 4, ssrt);
    printf("dvcpro ntsc export %d\n", export_with(movie, kQTFileTypeDVC, dvn, ntsc));
    FILE *f = fopen(ntsc, "rb");
    long size = 0;
    if (f) {
        fseek(f, 0, SEEK_END);
        size = ftell(f);
        fclose(f);
    }
    printf("  ntsc frames %ld\n", size % 120000 ? -1L : size / 120000);

    Rect r = {0, 0, 480, 720};
    GWorldPtr src = NULL, dst = NULL;
    QTNewGWorld(&src, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    QTNewGWorld(&dst, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(src));
    LockPixels(GetGWorldPixMap(dst));
    PixMapHandle spm = GetGWorldPixMap(src);
    for (int y = 0; y < 480; ++y) {
        for (int x = 0; x < 720; ++x) {
            unsigned char *p = (unsigned char *)GetPixBaseAddr(spm) + y * GetPixRowBytes(spm) + x * 4;
            p[0] = 0xFF;
            p[1] = 0xC0;
            p[2] = 0x40;
            p[3] = 0x40;
        }
    }
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
    Ptr data = NewPtr(120000);
    OSErr err = CompressImage(spm, &r, codecNormalQuality, 'dvc ', desc, data);
    (*desc)->dataSize = 0;
    ImageSequence seq = 0;
    OSErr begun = err ? err : DecompressSequenceBegin(&seq, desc, dst, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, anyCodec);
    OSErr frame = begun ? begun : DecompressSequenceFrame(seq, data, 0, NULL, NULL);
    const unsigned char *q = (const unsigned char *)GetPixBaseAddr(GetGWorldPixMap(dst)) + 240 * GetPixRowBytes(GetGWorldPixMap(dst)) + 360 * 4;
    printf("dv frame without data size %d, red %d\n", frame, q[1] > 150 && q[2] < 100 && q[3] < 100);
    if (!begun) CDSequenceEnd(seq);

    unlink(mov);
    unlink(wav);
    unlink(mp4);
    unlink(pal);
    unlink(ntsc);
    ExitMovies();
    return 0;
}
