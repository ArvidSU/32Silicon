// sdk: 10.6
// Movie import and export components called directly: what they are, what they take and give, procedures that deliver
// samples, handles, files and references; attributes of visual contexts.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static char dir[1024];

static const char *code(OSType t)
{
    static char text[4][5];
    static int n;
    char *out = text[n++ & 3];
    for (int k = 0; k < 4; ++k) {
        char c = (char)(t >> (24 - 8 * k));
        out[k] = c >= 32 && c < 127 ? c : '.';
    }
    return out;
}

static void spec_of(const char *file, FSSpec *spec)
{
    FSRef folder;
    FSSpec at;
    FSCatalogInfo info;
    Str255 text;
    FSPathMakeRef((const UInt8 *)dir, &folder, NULL);
    FSGetCatalogInfo(&folder, kFSCatInfoNodeID | kFSCatInfoVolume, &info, NULL, &at, NULL);
    text[0] = strlen(file);
    memcpy(text + 1, file, text[0]);
    FSMakeFSSpec(info.volume, info.nodeID, text, spec);
}

static ComponentInstance open_it(OSType type, OSType subtype)
{
    ComponentDescription d = {type, subtype, 0, 0, 0};
    Component c = FindNextComponent(NULL, &d);
    return c ? OpenComponent(c) : NULL;
}

static Handle wav(void)
{
    const unsigned char head[44] = {'R', 'I', 'F', 'F', 36 + 0x80, 0x3e, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                                    0x40, 0x1f, 0, 0, 0x80, 0x3e, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 0x80, 0x3e, 0, 0};
    Handle h = NewHandleClear(44 + 16000);
    memcpy(*h, head, 44);
    for (int k = 0; k < 8000; ++k) (*h)[45 + 2 * k] = k & 63;
    return h;
}

static void describe(Movie m)
{
    printf(" tracks %ld duration %ld of %ld", GetMovieTrackCount(m), GetMovieDuration(m), GetMovieTimeScale(m));
    for (int k = 1; k <= GetMovieTrackCount(m); ++k) {
        OSType type = 0;
        Media media = GetTrackMedia(GetMovieIndTrack(m, k));
        GetMediaHandlerDescription(media, &type, NULL, NULL);
        printf(" %s %ld samples %ld of %ld", code(type), GetMediaSampleCount(media), GetMediaDuration(media), GetMediaTimeScale(media));
    }
}

static void about_importer(OSType subtype)
{
    ComponentInstance ci = open_it(MovieImportType, subtype);
    printf("importer %s %d:", code(subtype), ci != NULL);
    if (!ci) {
        printf("\n");
        return;
    }
    QTAtomContainer mime = NULL;
    long err = MovieImportGetMIMETypeList(ci, &mime);
    QTAtom a = mime ? QTFindChildByIndex(mime, kParentAtomIsContainer, kMimeInfoFileExtensionTag, 1, NULL) : 0;
    printf(" mime %ld %d extensions %d\n", err, mime && QTCountChildrenOfType(mime, kParentAtomIsContainer, kMimeInfoMimeTypeTag) > 0, a != 0);
    OSType file = '----', auxiliary = '----', media = '----';
    err = MovieImportGetFileType(ci, &file);
    printf("  also %ld %s", err, code(file));
    err = MovieImportGetAuxiliaryDataType(ci, &auxiliary);
    long e2 = MovieImportGetDestinationMediaType(ci, &media);
    printf(" auxiliary %ld media %ld", err, e2);
    QTAtomContainer settings = NULL;
    err = MovieImportGetSettingsAsAtomContainer(ci, &settings);
    printf(" settings %ld %d", err, settings != NULL);
    long state = -1;
    err = MovieImportGetLoadState(ci, &state);
    Boolean block = 9;
    e2 = MovieImportGetDontBlock(ci, &block);
    TimeValue loaded = -1;
    printf(" state %ld don't block %ld loaded %ld\n", err, e2, (long)MovieImportGetMaxLoadedTime(ci, &loaded));
    CloseComponent(ci);
}

static void set_importer(void)
{
    ComponentInstance ci = open_it(MovieImportType, 'WAVE');
    wide zero = {0, 0};
    long flags = 0;
    printf("set chunk %ld", (long)MovieImportSetChunkSize(ci, 4000));
    printf(" duration %ld", (long)MovieImportSetDuration(ci, 100));
    printf(" progress %ld", (long)MovieImportSetProgressProc(ci, NULL, 0));
    printf(" flags %ld", (long)MovieImportSetNewMovieFlags(ci, newMovieActive));
    printf(" don't block %ld", (long)MovieImportSetDontBlock(ci, true));
    printf(" offset %ld %ld\n", (long)MovieImportSetOffsetAndLimit(ci, 0, 0), (long)MovieImportSetOffsetAndLimit64(ci, &zero, &zero));
    printf("  also sample duration %ld", (long)MovieImportSetSampleDuration(ci, 1, 10));
    printf(" dimensions %ld", (long)MovieImportSetDimensions(ci, 100 << 16, 100 << 16));
    printf(" from scrap %ld", (long)MovieImportSetFromScrap(ci, false));
    printf(" idle %ld\n", (long)MovieImportIdle(ci, 0, &flags));
    CloseComponent(ci);
}

static Movie imports(void)
{
    Handle h = wav();
    Movie m = NewMovie(newMovieActive);
    ComponentInstance ci = open_it(MovieImportType, 'WAVE');
    Track used = NULL;
    TimeValue added = -1;
    long out = 0;
    Boolean valid = 9;
    long err = MovieImportValidate(ci, NULL, h, &valid);
    printf("  also validate %ld", err);
    err = MovieImportHandle(ci, h, m, NULL, &used, 0, &added, 0, &out);
    printf(" handle %ld", err);
    describe(m);
    DisposeMovie(m);
    FSSpec spec;
    char path[1100];
    snprintf(path, sizeof path, "%s/sound.wav", dir);
    FILE *f = fopen(path, "wb");
    fwrite(*h, 1, GetHandleSize(h), f);
    fclose(f);
    spec_of("sound.wav", &spec);
    Movie n = NewMovie(newMovieActive);
    used = NULL;
    added = -1;
    out = 0;
    err = MovieImportFile(ci, &spec, n, NULL, &used, 0, &added, 0, &out);
    printf("\nfile %ld used %d added %ld", err, used != NULL, added);
    describe(n);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFSSpec(&spec, 0, &ref, &type);
    UInt8 how = 0;
    err = MovieImportValidateDataRef(ci, ref, type, &how);
    printf("\n  also validate reference %ld %d\n", err, how);
    added = -1;
    out = 0;
    err = MovieImportDataRef(ci, ref, type, n, used, &used, 0, &added, movieImportMustUseTrack, &out);
    printf("reference into the track %ld added %ld tracks %ld duration %ld", err, added, GetMovieTrackCount(n), GetMovieDuration(n));
    CloseComponent(ci);
    ci = open_it(MovieImportType, 'WAVE');
    used = NULL;
    added = -1;
    err = MovieImportDataRef(ci, ref, type, n, NULL, &used, 300, &added, 0, &out);
    printf("\nreference at 300 %ld offset %ld added %ld", err, GetTrackOffset(used), added);
    printf(" tracks %ld duration %ld\n", GetMovieTrackCount(n), GetMovieDuration(n));
    CloseComponent(ci);
    DisposeHandle(h);
    return n;
}

static void about_exporter(OSType subtype, Movie m)
{
    ComponentInstance ci = open_it(MovieExportType, subtype);
    printf("exporter %s %d:", code(subtype), ci != NULL);
    if (!ci) {
        printf("\n");
        return;
    }
    OSType t = '----';
    long err = MovieExportGetFileNameExtension(ci, &t);
    printf(" extension %ld %s", err, code(t));
    Str255 name = {0};
    err = MovieExportGetShortFileTypeString(ci, name);
    printf(" short %ld %.*s", err, name[0], name + 1);
    Boolean valid = 9;
    err = MovieExportValidate(ci, m, NULL, &valid);
    printf(" valid %ld %d", err, valid);
    char path[1100];
    snprintf(path, sizeof path, "%s/exported", dir);
    FSSpec spec;
    spec_of("exported", &spec);
    err = MovieExportToFile(ci, &spec, m, NULL, 0, 300);
    printf("\n  also file %ld %d", err, access(path, F_OK) == 0);
    unlink(path);
    Handle h = NewHandle(0);
    err = MovieExportToHandle(ci, h, m, NULL, 0, 300);
    printf(" handle %ld", err);
    OSType creator = 0, source = 0;
    err = MovieExportGetCreatorType(ci, &creator);
    printf(" creator %ld source %ld\n", err, (long)MovieExportGetSourceMediaType(ci, &source));
    CloseComponent(ci);
}

static int asked, given;
static SoundDescriptionHandle sound_desc;
static short samples[1000];

static pascal OSErr give_property(void *refcon, long track, OSType type, void *value)
{
    ++asked;
    if (type == movieExportDuration) {
        TimeRecord *t = value;
        memset(t, 0, sizeof *t);
        t->value.lo = 4000;
        t->scale = 8000;
        return noErr;
    }
    return paramErr;
}

static pascal OSErr give_data(void *refcon, MovieExportGetDataParams *p)
{
    ++given;
    if (p->requestedTime >= 4000) return eofErr;
    p->actualTime = p->requestedTime / 1000 * 1000;
    p->dataPtr = (Ptr)samples;
    p->dataSize = sizeof samples;
    p->desc = (SampleDescriptionHandle)sound_desc;
    p->descType = SoundMediaType;
    p->descSeed = 1;
    p->actualSampleCount = 1000;
    p->durationPerSample = 1;
    p->sampleFlags = 0;
    return noErr;
}

static void procedures(OSType subtype)
{
    ComponentInstance ci = open_it(MovieExportType, subtype);
    sound_desc = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sound_desc)->descSize = sizeof(SoundDescription);
    (*sound_desc)->dataFormat = k16BitBigEndianFormat;
    (*sound_desc)->numChannels = 1;
    (*sound_desc)->sampleSize = 16;
    (*sound_desc)->sampleRate = 8000 << 16;
    long id = -1;
    asked = given = 0;
    long err = MovieExportAddDataSource(ci, SoundMediaType, 8000, &id, NewMovieExportGetPropertyUPP(give_property),
                                        NewMovieExportGetDataUPP(give_data), NULL);
    printf("%s source %ld id %ld", code(subtype), err, id);
    char path[1100];
    snprintf(path, sizeof path, "%s/made.out", dir);
    CFStringRef cf = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    OSType type = 0;
    QTNewDataReferenceFromFullPathCFString(cf, kQTNativeDefaultPathStyle, 0, &ref, &type);
    err = MovieExportFromProceduresToDataRef(ci, ref, type);
    printf(" export %ld asked %d given %d", err, asked > 0, given > 0);
    Movie m = NULL;
    short res = 0;
    err = NewMovieFromDataRef(&m, newMovieActive, &res, ref, type);
    printf(" read %ld", err);
    if (m) {
        describe(m);
        DisposeMovie(m);
    }
    printf("\n");
    CloseComponent(ci);
    unlink(path);
}

static void contexts(void)
{
    CFMutableDictionaryRef size = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef options = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int w = 64, h = 48;
    CFDictionarySetValue(size, kQTVisualContextTargetDimensions_WidthKey, CFNumberCreate(NULL, kCFNumberIntType, &w));
    CFDictionarySetValue(size, kQTVisualContextTargetDimensions_HeightKey, CFNumberCreate(NULL, kCFNumberIntType, &h));
    CFDictionarySetValue(options, kQTVisualContextTargetDimensionsKey, size);
    QTVisualContextRef context = NULL;
    long err = QTPixelBufferContextCreate(NULL, options, &context);
    printf("context %ld type %d", err, CFGetTypeID(context) == QTVisualContextGetTypeID());
    CFTypeRef value = NULL;
    err = QTVisualContextGetAttribute(context, kQTVisualContextTypeKey, &value);
    printf(" kind %ld", err);
    value = NULL;
    err = QTVisualContextGetAttribute(context, kQTVisualContextTargetDimensionsKey, &value);
    printf(" dimensions %ld %d", err, value && CFEqual(value, size));
    value = NULL;
    err = QTVisualContextGetAttribute(context, kQTVisualContextExpectedReadAheadKey, &value);
    printf(" read ahead %ld %d", err, value != NULL);
    double ahead = 0.25;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &ahead);
    err = QTVisualContextSetAttribute(context, kQTVisualContextExpectedReadAheadKey, n);
    long e2 = QTVisualContextGetAttribute(context, kQTVisualContextExpectedReadAheadKey, &value);
    printf(" set %ld %ld %d", err, e2, value && CFEqual(value, n));
    err = QTVisualContextSetAttribute(context, CFSTR("mine"), n);
    value = NULL;
    e2 = QTVisualContextGetAttribute(context, CFSTR("mine"), &value);
    printf(" own %ld %ld %d", err, e2, value && CFEqual(value, n));
    value = n;
    err = QTVisualContextSetAttribute(context, CFSTR("mine"), NULL);
    e2 = QTVisualContextGetAttribute(context, CFSTR("mine"), &value);
    printf(" removed %ld %ld\n", err, e2);
    printf("retain %d", QTVisualContextRetain(context) == context);
    QTVisualContextRelease(context);
    printf(" callback %ld", (long)QTVisualContextSetImageAvailableCallback(context, NULL, NULL));
    printf(" new image %d", QTVisualContextIsNewImageAvailable(context, NULL));
    err = QTOpenGLTextureContextCreate(NULL, NULL, NULL, NULL, &context);
    printf(" texture context of nothing %ld\n", err);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    char made[1024];
    snprintf(made, sizeof made, "%s/s32-importXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdtemp(made);
    realpath(made, dir);
    about_importer('WAVE');
    about_importer('AIFF');
    about_importer('MPEG');
    set_importer();
    Movie m = imports();
    about_exporter('WAVE', m);
    about_exporter(MovieFileType, m);
    procedures(MovieFileType);
    DisposeMovie(m);
    char sound[1100];
    snprintf(sound, sizeof sound, "%s/sound.wav", dir);
    unlink(sound);
    contexts();
    rmdir(dir);
    return 0;
}
