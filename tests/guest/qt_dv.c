#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "qt_decls.h"

enum { NTSC_FRAME = 120000, PAL_FRAME = 144000 };

static unsigned char *at(PixMapHandle pm, int row, int column)
{
    return (unsigned char *)GetPixBaseAddr(pm) + row * GetPixRowBytes(pm) + column * 4;
}

static GWorldPtr world(int width, int height)
{
    Rect r = {0, 0, (short)height, (short)width};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static void fill(GWorldPtr gw, int width, int height)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned char *p = at(pm, y, x);
            p[0] = 0xFF;
            p[1] = x < width / 2 ? 0xC0 : 0x40;
            p[2] = 0x40;
            p[3] = x < width / 2 ? 0x40 : 0xC0;
        }
    }
}

static const char *colour(const unsigned char *p)
{
    if (p[1] > 150 && p[2] < 100 && p[3] < 100) return "red";
    if (p[3] > 150 && p[1] < 100 && p[2] < 100) return "blue";
    return "other";
}

static void reference(const char *path, Handle *ref, OSType *type)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, ref, type);
    CFRelease(text);
}

static unsigned char *slurp(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    *size = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *data = malloc(*size ? *size : 1);
    *size = (long)fread(data, 1, *size, f);
    fclose(f);
    return data;
}

static void describe_stream(const char *label, const char *path, long frame)
{
    long size = 0;
    unsigned char *d = slurp(path, &size);
    int headers = size > 0 && size % frame == 0;
    for (long k = 0; headers && k < size / frame; ++k) {
        const unsigned char *f = d + k * frame;
        headers = f[0] == 0x1F && f[1] == 0x07 && f[2] == 0x00;
    }
    printf("%s: %ld bytes, %ld frames, headers %d, pal %d\n", label, size, frame ? size / frame : 0, headers,
           size ? (d[3] & 0x80) != 0 : -1);
    for (int k = 0; k < 2 && size >= (k + 1) * frame; ++k) {
        const unsigned char *pack = d + k * frame + 54 * 80 + 3;
        printf("  %s frame %d source pack %02x %02x %02x %02x %02x\n", label, k, pack[0], pack[1], pack[2], pack[3], pack[4]);
    }
    free(d);
}

static int vaux_display(const char *path)
{
    long size = 0;
    unsigned char *d = slurp(path, &size);
    int mode = -1;
    for (int block = 3; block <= 5 && mode < 0 && size >= 6 * 80; ++block) {
        for (int pack = 0; pack < 15; ++pack) {
            const unsigned char *p = d + block * 80 + 3 + pack * 5;
            if (p[0] == 0x61) {
                mode = p[2] & 7;
                break;
            }
        }
    }
    free(d);
    return mode;
}

static Movie test_movie(void)
{
    static const unsigned char colours[2][4] = {{0xFF, 0xC0, 0x40, 0x40}, {0xFF, 0x40, 0x40, 0xC0}};
    Movie movie = qt_color_movie(160, 120, colours, 2, 2);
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

static OSErr export_dv(Movie movie, const char *path, QTAtomContainer settings, int wide)
{
    MovieExportComponent exporter = NULL;
    OSErr err = OpenADefaultComponent(MovieExportType, kQTFileTypeDVC, &exporter);
    if (err) return err;
    if (settings) MovieExportSetSettingsFromAtomContainer(exporter, settings);
    if (wide) {
        Boolean yes = 1;
        printf("16x9 property %ld\n", (long)QTSetComponentProperty(exporter, kQTPropertyClass_DVCompressor,
                                                                    kDVCompressorPropertyID_AspectRatio16x9, sizeof(yes), &yes));
        printf("hrau property %ld\n", (long)QTSetComponentProperty(exporter, kQTPropertyClass_MovieExporter,
                                                                    kQTMovieExporterPropertyID_EnableHighResolutionAudioFeatures,
                                                                    sizeof(yes), &yes));
    }
    Handle ref = NULL;
    OSType type = 0;
    reference(path, &ref, &type);
    err = (OSErr)MovieExportToDataRef(exporter, ref, type, movie, NULL, 0, GetMovieDuration(movie));
    CloseComponent(exporter);
    return err;
}

static void check_sound(Movie movie, const char *path)
{
    char wave[1024];
    snprintf(wave, sizeof(wave), "%s.wav", path);
    close(open(wave, O_CREAT | O_RDWR, 0644));
    Handle ref = NULL;
    OSType type = 0;
    reference(wave, &ref, &type);
    MovieExportComponent exporter = NULL;
    OpenADefaultComponent(MovieExportType, kQTFileTypeWave, &exporter);
    MovieExportToDataRef(exporter, ref, type, movie, NULL, 0, GetMovieDuration(movie));
    CloseComponent(exporter);
    long size = 0, crossings = 0, mismatch = 0;
    unsigned char *d = slurp(wave, &size);
    unlink(wave);
    int channels = size > 44 ? d[22] : 0, rate = size > 44 ? d[24] | d[25] << 8 : 0;
    double energy = 0;
    const short *s = (const short *)(d + 44) + rate / 4 * 2;
    int have = channels == 2 && size >= 44 + 3L * rate;
    for (int k = 0; have && k < rate / 2; ++k) {
        if (k && (s[2 * k] >= 0) != (s[2 * k - 2] >= 0)) crossings++;
        if (abs(s[2 * k] - s[2 * k + 1]) > 2) mismatch++;
        energy += (double)s[2 * k] * s[2 * k];
    }
    double rms = have ? __builtin_sqrt(energy / (rate / 2)) : 0;
    printf("  sound: read %d, 440 Hz %d, level %d, channels match %d\n", have, crossings >= 430 && crossings <= 450,
           rms > 3700 && rms < 4500, mismatch == 0);
    free(d);
}

static void check_reopened(const char *path)
{
    Handle ref = NULL;
    OSType type = 0;
    reference(path, &ref, &type);
    Movie movie = NULL;
    OSErr err = NewMovieFromDataRef(&movie, newMovieActive, NULL, ref, type);
    Track video = movie ? GetMovieIndTrackType(movie, 1, VideoMediaType, movieTrackMediaType) : NULL;
    Track sound = movie ? GetMovieIndTrackType(movie, 1, SoundMediaType, movieTrackMediaType) : NULL;
    printf("reopened %d video %d sound %d\n", err, video != NULL, sound != NULL);
    if (video) {
        Media media = GetTrackMedia(video);
        ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
        Handle data = NewHandle(0);
        const char *seen[2];
        for (int k = 0; k < 2; ++k) {
            long size = 0;
            GetMediaSample(media, data, 0, &size, GetMediaTimeScale(media) / 4 + k * GetMediaTimeScale(media) / 2, NULL, NULL,
                           (SampleDescriptionHandle)desc, NULL, 1, NULL, NULL);
            GWorldPtr out = world(720, 480);
            Rect r = {0, 0, 480, 720};
            HLock(data);
            SetGWorld(out, NULL);
            DecompressImage(*data, desc, GetGWorldPixMap(out), &r, &r, srcCopy, NULL);
            seen[k] = colour(at(GetGWorldPixMap(out), 240, 360));
        }
        qt_print_type("  video codec", (*desc)->cType);
        printf("  video %dx%d, first %s, second %s\n", (*desc)->width, (*desc)->height, seen[0], seen[1]);
    }
    if (sound) {
        Media media = GetTrackMedia(sound);
        SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandle(0);
        GetMediaSampleDescription(media, 1, (SampleDescriptionHandle)sd);
        printf("  sound %lu Hz, %d channels, %d bits\n", (unsigned long)((*sd)->sampleRate >> 16), (*sd)->numChannels,
               (*sd)->sampleSize);
        check_sound(movie, path);
    }
    if (movie) DisposeMovie(movie);
}

static int progress_messages[64], progress_count, progress_ops_ok = 1, progress_monotonic = 1;
static Fixed progress_last;

static OSErr progress(Movie movie, short message, short operation, Fixed percent, long refcon)
{
    if (progress_count < 64) progress_messages[progress_count] = message;
    progress_count++;
    if (operation != progressOpExportMovie) progress_ops_ok = 0;
    if (message == movieProgressUpdatePercent) {
        if (percent < progress_last) progress_monotonic = 0;
        progress_last = percent;
    }
    return noErr;
}

int main(void)
{
    EnterMovies();
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char ntsc[1024], pal[1024], wide[1024], converted[1024];
    snprintf(ntsc, sizeof(ntsc), "%s/qt-dv-ntsc.dv", dir);
    snprintf(pal, sizeof(pal), "%s/qt-dv-pal.dv", dir);
    snprintf(wide, sizeof(wide), "%s/qt-dv-wide.dv", dir);
    snprintf(converted, sizeof(converted), "%s/qt-dv-converted.dv", dir);

    CompressorComponent compressor = NULL;
    DecompressorComponent decompressor = NULL;
    OSErr err = FindCodec('dvc ', anyCodec, &compressor, &decompressor);
    printf("find dvc %d compressor %d decompressor %d\n", err, compressor != NULL, decompressor != NULL);
    GWorldPtr src = world(720, 480);
    fill(src, 720, 480);
    Rect r = {0, 0, 480, 720};
    long max = 0;
    GetMaxCompressionSize(GetGWorldPixMap(src), &r, 0, codecNormalQuality, 'dvc ', anyCodec, &max);
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
    Ptr data = NewPtr(max > NTSC_FRAME ? max : NTSC_FRAME);
    err = CompressImage(GetGWorldPixMap(src), &r, codecNormalQuality, 'dvc ', desc, data);
    printf("dvc compress %d size %ld %dx%d\n", err, (long)(*desc)->dataSize, (*desc)->width, (*desc)->height);
    GWorldPtr back = world(720, 480);
    SetGWorld(back, NULL);
    err = err ? err : DecompressImage(data, desc, GetGWorldPixMap(back), &r, &r, srcCopy, NULL);
    printf("dvc decompress %d left %s right %s\n", err, colour(at(GetGWorldPixMap(back), 240, 180)),
           colour(at(GetGWorldPixMap(back), 240, 540)));

    GWorldPtr pal_src = world(720, 576);
    fill(pal_src, 720, 576);
    Rect pr = {0, 0, 576, 720};
    ImageDescriptionHandle pal_desc = (ImageDescriptionHandle)NewHandle(0);
    Ptr pal_data = NewPtr(PAL_FRAME * 2);
    err = CompressImage(GetGWorldPixMap(pal_src), &pr, codecNormalQuality, 'dvcp', pal_desc, pal_data);
    printf("dvcp compress %d size %ld %dx%d\n", err, (long)(*pal_desc)->dataSize, (*pal_desc)->width, (*pal_desc)->height);

    Movie movie = test_movie();
    QTAtomContainer full = NULL;
    QTNewAtomContainer(&full);
    Boolean yes = 1;
    unsigned char rate[4] = {48000 >> 8, 48000 & 0xFF, 0, 0};
    QTInsertChild(full, kParentAtomIsContainer, kQTSettingsDVExportNTSC, 1, 0, sizeof(yes), &yes, NULL);
    QTInsertChild(full, kParentAtomIsContainer, 'lock', 1, 0, sizeof(yes), &yes, NULL);
    QTInsertChild(full, kParentAtomIsContainer, 'ssrt', 1, 0, sizeof(rate), rate, NULL);
    printf("ntsc export %d\n", export_dv(movie, ntsc, full, 0));
    describe_stream("ntsc", ntsc, NTSC_FRAME);
    printf("ntsc display mode %d\n", vaux_display(ntsc));
    check_reopened(ntsc);

    QTAtomContainer settings = NULL;
    QTNewAtomContainer(&settings);
    Boolean no = 0;
    QTInsertChild(settings, kParentAtomIsContainer, kQTSettingsDVExportNTSC, 1, 0, sizeof(no), &no, NULL);
    QTInsertChild(settings, kParentAtomIsContainer, 'lock', 1, 0, sizeof(yes), &yes, NULL);
    QTInsertChild(settings, kParentAtomIsContainer, 'ssrt', 1, 0, sizeof(rate), rate, NULL);
    printf("pal export %d\n", export_dv(movie, pal, settings, 0));
    describe_stream("pal", pal, PAL_FRAME);

    MovieExportComponent exporter = NULL;
    OpenADefaultComponent(MovieExportType, kQTFileTypeDVC, &exporter);
    MovieExportSetSettingsFromAtomContainer(exporter, settings);
    QTAtomContainer saved = NULL;
    err = (OSErr)MovieExportGetSettingsAsAtomContainer(exporter, &saved);
    QTAtom atom = saved ? QTFindChildByIndex(saved, kParentAtomIsContainer, kQTSettingsDVExportNTSC, 1, NULL) : 0;
    long length = 0;
    Ptr value = NULL;
    if (atom) QTGetAtomDataPtr(saved, atom, &length, &value);
    printf("settings %d ntsc atom %d value %d\n", err, atom != 0, value && length >= 1 ? value[0] : -1);
    CloseComponent(exporter);

    printf("wide export %d\n", export_dv(movie, wide, full, 1));
    printf("wide display mode %d\n", vaux_display(wide));

    SetMovieProgressProc(movie, NewMovieProgressUPP(progress), 0);
    Handle ref = NULL;
    OSType type = 0;
    reference(converted, &ref, &type);
    err = ConvertMovieToDataRef(movie, NULL, ref, type, kQTFileTypeDVC, 'TVOD', 0, NULL);
    printf("convert %d\n", err);
    describe_stream("converted", converted, NTSC_FRAME);
    int updates = 0;
    for (int k = 0; k < progress_count && k < 64; ++k) updates += progress_messages[k] == movieProgressUpdatePercent;
    printf("progress open first %d close last %d updates %d monotonic %d complete %d op %d\n",
           progress_count > 0 && progress_messages[0] == movieProgressOpen,
           progress_count > 1 && progress_count <= 64 && progress_messages[progress_count - 1] == movieProgressClose,
           updates > 0, progress_monotonic, progress_last > 0xF000, progress_ops_ok);

    unlink(ntsc);
    unlink(pal);
    unlink(wide);
    unlink(converted);
    ExitMovies();
    return 0;
}
