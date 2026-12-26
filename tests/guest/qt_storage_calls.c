// sdk: 10.6
// Movies written into and read from data forks, storage and handles, converted to files, opened by a list of
// properties; atom containers taken apart and put together; extensions of sound descriptions.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static char dir[1024];

static Handle memory(void)
{
    Handle h = NewHandleClear(sizeof(Handle));
    *(Handle *)*h = NewHandle(0);
    return h;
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

static Movie sample_movie(void)
{
    Movie m = NewMovie(newMovieActive);
    SetMovieTimeScale(m, 600);
    Track t = NewMovieTrack(m, 16 << 16, 8 << 16, 0);
    Media media = NewTrackMedia(t, VideoMediaType, 600, memory(), HandleDataHandlerSubType);
    Handle h = NewHandleClear(16 * 8 * 4);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = kRawCodecType;
    (*d)->width = 16;
    (*d)->height = 8;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (int k = 0; k < 3; ++k) AddMediaSample(media, h, 0, 512, 100, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(t, 0, 0, 300, fixed1);
    DisposeHandle(h);
    DisposeHandle((Handle)d);
    return m;
}

static void about(const char *what, long err, Movie m)
{
    printf("%s %ld", what, err);
    if (m) {
        printf(" tracks %ld duration %ld of %ld", GetMovieTrackCount(m), GetMovieDuration(m), GetMovieTimeScale(m));
        DisposeMovie(m);
    }
    printf("\n");
}

static Movie from(const char *what, QTNewMoviePropertyElement *p, int count, QTNewMoviePropertyElement *out, int outs)
{
    Movie m = NULL;
    OSStatus err = NewMovieFromProperties(count, p, outs, out, &m);
    printf("%s %ld status", what, (long)err);
    for (int k = 0; k < count; ++k) printf(" %ld", (long)p[k].propStatus);
    for (int k = 0; k < outs; ++k) printf(" out %ld", (long)out[k].propStatus);
    if (m) printf(" tracks %ld duration %ld of %ld active %d", GetMovieTrackCount(m), GetMovieDuration(m), GetMovieTimeScale(m), GetMovieActive(m));
    printf("\n");
    return m;
}

static void properties(void)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/movie.mov", dir);
    CFStringRef cf = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8), hfs = NULL;
    CFStringRef gone = CFSTR("/nowhere/at/all.mov");
    CFURLRef url = CFURLCreateWithFileSystemPath(NULL, cf, kCFURLPOSIXPathStyle, false);
    hfs = CFURLCopyFileSystemPath(url, kCFURLHFSPathStyle);
    Boolean yes = true, no = false, changed = 9;
    QTVisualContextRef context = NULL, none = NULL;
    QTPixelBufferContextCreate(NULL, NULL, &context);
    DataReferenceRecord record = {0};
    QTNewDataReferenceFromCFURL(url, 0, &record.dataRef, &record.dataRefType);
    short id = 0;
    enum { DLOC = kQTPropertyClass_DataLocation, MINS = kQTPropertyClass_MovieInstantiation, MPRP = kQTPropertyClass_NewMovieProperty };
    QTNewMoviePropertyElement p[] = {
        {DLOC, kQTDataLocationPropertyID_CFStringNativePath, sizeof cf, &cf, 7},
        {MPRP, kQTNewMoviePropertyID_Active, 1, &yes, 7},
        {MPRP, kQTNewMoviePropertyID_DontInteractWithUser, 1, &yes, 7},
        {MINS, kQTMovieInstantiationPropertyID_DontResolveDataRefs, 1, &yes, 7},
        {MINS, kQTMovieInstantiationPropertyID_DontAskUnresolvedDataRefs, 1, &yes, 7},
        {MINS, kQTMovieInstantiationPropertyID_DontAutoAlternates, 1, &yes, 7},
        {MINS, kQTMovieInstantiationPropertyID_DontUpdateForeBackPointers, 1, &yes, 7},
        {MINS, kQTMovieInstantiationPropertyID_AsyncOK, 1, &no, 7},
        {MINS, kQTMovieInstantiationPropertyID_IdleImportOK, 1, &no, 7},
        {MINS, kQTMovieInstantiationPropertyID_DontAutoUpdateClock, 1, &yes, 7},
        {MINS, kQTMovieInstantiationPropertyID_AllowMediaOptimization, 1, &no, 7},
        {kQTPropertyClass_Context, kQTContextPropertyID_VisualContext, sizeof context, &context, 7},
        {kQTPropertyClass_MovieResourceLocator, kQTMovieResourceLocatorPropertyID_LegacyResID, sizeof id, &id, 7},
    };
    QTNewMoviePropertyElement results[] = {{MINS, kQTMovieInstantiationPropertyID_ResultDataLocationChanged, 1, &changed, 7}};
    Movie m = from("properties", p, 13, results, 1);
    if (m) {
        QTVisualContextRef now = NULL;
        printf("  context %ld same %d changed %d id %d\n", (long)GetMovieVisualContext(m, &now), now == context, changed, id);
        DisposeMovie(m);
    }
    p[1].propValueAddress = &no;
    p[2].propClass = kQTPropertyClass_Context;
    p[2].propID = kQTContextPropertyID_VisualContext;
    p[2].propValueSize = sizeof none;
    p[2].propValueAddress = &none;
    if ((m = from("no context", p, 3, NULL, 0))) DisposeMovie(m);
    p[2].propID = 'none';
    if ((m = from("unknown id", p, 4, NULL, 0))) DisposeMovie(m);
    p[2].propClass = 'none';
    if ((m = from("unknown class", p, 4, NULL, 0))) DisposeMovie(m);
    p[2] = p[1];
    p[2].propValueSize = 4;
    if ((m = from("wrong size", p, 4, NULL, 0))) DisposeMovie(m);
    if ((m = from("nowhere", p + 1, 1, NULL, 0))) DisposeMovie(m);
    p[0].propValueAddress = &gone;
    if ((m = from("missing file", p, 2, NULL, 0))) DisposeMovie(m);
    p[0] = (QTNewMoviePropertyElement){DLOC, kQTDataLocationPropertyID_CFURL, sizeof url, &url, 7};
    if ((m = from("url", p, 1, NULL, 0))) DisposeMovie(m);
    p[0] = (QTNewMoviePropertyElement){DLOC, kQTDataLocationPropertyID_CFStringPosixPath, sizeof cf, &cf, 7};
    if ((m = from("posix", p, 1, NULL, 0))) DisposeMovie(m);
    p[0] = (QTNewMoviePropertyElement){DLOC, kQTDataLocationPropertyID_CFStringHFSPath, sizeof hfs, &hfs, 7};
    if ((m = from("hfs", p, 1, NULL, 0))) DisposeMovie(m);
    p[0] = (QTNewMoviePropertyElement){DLOC, kQTDataLocationPropertyID_DataReference, sizeof record, &record, 7};
    if ((m = from("reference", p, 1, NULL, 0))) DisposeMovie(m);
    CFRelease(context);
}

static void storage(void)
{
    Movie m = sample_movie(), back = NULL;
    FSSpec spec;
    short fork = 0, id = 0;
    Boolean changed = 9;
    spec_of("fork.dat", &spec);
    FSpCreate(&spec, 'TVOD', 'MooV', 0);
    FSpOpenDF(&spec, fsRdWrPerm, &fork);
    long n = 100;
    char zeros[100] = {0};
    FSWrite(fork, &n, zeros);
    OSErr err = PutMovieIntoDataFork(m, fork, 100, 0);
    long eof = 0;
    GetEOF(fork, &eof);
    printf("into data fork %d grew %d\n", err, eof > 300);
    err = NewMovieFromDataFork(&back, fork, 100, newMovieActive, &changed);
    about("from data fork", err, back);
    wide at = {.lo = 100, .hi = 0};
    err = PutMovieIntoDataFork64(m, fork, &at, 5000);
    back = NULL;
    OSErr e2 = NewMovieFromDataFork64(&back, fork, &at, newMovieActive, &changed);
    printf("64 %d ", err);
    about("and", e2, back);
    err = PutMovieIntoDataFork(m, fork, 100, 20);
    printf("no room %d\n", err);
    FSClose(fork);

    Handle ref = NULL, h = NewHandle(0);
    OSType type = 0;
    FSSpec movie_file;
    spec_of("movie.mov", &movie_file);
    QTNewDataReferenceFromFSSpec(&spec, 0, &ref, &type);
    err = PutMovieForDataRefIntoHandle(m, ref, type, h);
    back = NULL;
    e2 = NewMovieForDataRefFromHandle(&back, h, newMovieActive, &changed, ref, type);
    printf("for a reference into handle %d %d ", err, GetHandleSize(h) > 100);
    about("from handle", e2, back);

    Handle mref = NULL;
    OSType mtype = 0;
    FSSpec made;
    spec_of("store.mov", &made);
    char path[1100];
    snprintf(path, sizeof path, "%s/store.mov", dir);
    CFStringRef cf = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(cf, kQTNativeDefaultPathStyle, 0, &mref, &mtype);
    DataHandler dh = NULL;
    Movie fresh = NULL;
    err = CreateMovieStorage(mref, mtype, 'TVOD', smSystemScript, createMovieFileDeleteCurFile, &dh, &fresh);
    printf("create storage %d %d %d", err, dh != NULL, fresh != NULL);
    err = AddMovieToStorage(m, dh);
    printf(" add %d", err);
    SetMovieTimeScale(m, 1200);
    err = UpdateMovieInStorage(m, dh);
    printf(" update %d close %d\n", err, CloseMovieStorage(dh));
    dh = NULL;
    err = OpenMovieStorage(mref, mtype, kDataHCanRead | kDataHCanWrite, &dh);
    back = NULL;
    printf("open storage %d\n", err);
    long long size = 0;
    DataHGetFileSize64(dh, (wide *)&size);
    at.lo = 4000;
    err = PutMovieIntoStorage(m, dh, &at, 0);
    back = NULL;
    e2 = NewMovieFromStorageOffset(&back, dh, &at, newMovieActive, &changed);
    printf("into storage %d ", err);
    about("from offset", e2, back);
    CloseMovieStorage(dh);
    err = DeleteMovieStorage(mref, mtype);
    printf("delete storage %d gone %d\n", err, access(path, F_OK) != 0);
    if (fresh) DisposeMovie(fresh);

    SetMovieTimeScale(m, 600);
    err = ConvertMovieToFile(m, NULL, &movie_file, 'MooV', 'TVOD', smSystemScript, &id, createMovieFileDeleteCurFile, NULL);
    short res = 0;
    back = NULL;
    e2 = OpenMovieFile(&movie_file, &res, fsRdPerm);
    if (!e2) {
        id = 0;
        e2 = NewMovieFromFile(&back, res, &id, NULL, newMovieActive, &changed);
        CloseMovieFile(res);
    }
    printf("convert to file %d ", err);
    about("read", e2, back);
    Handle in = NULL, out = NULL;
    OSType in_type, out_type;
    FSSpec second;
    spec_of("second.mov", &second);
    QTNewDataReferenceFromFSSpec(&movie_file, 0, &in, &in_type);
    QTNewDataReferenceFromFSSpec(&second, 0, &out, &out_type);
    snprintf(path, sizeof path, "%s/second.mov", dir);
    if (!out) {
        cf = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
        QTNewDataReferenceFromFullPathCFString(cf, kQTNativeDefaultPathStyle, 0, &out, &out_type);
    }
    FILE *f;
    snprintf(path, sizeof path, "%s/sound.wav", dir);
    f = fopen(path, "wb");
    const unsigned char head[44] = {'R', 'I', 'F', 'F', 36 + 0x80, 0x3e, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                                    0x40, 0x1f, 0, 0, 0x80, 0x3e, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 0x80, 0x3e, 0, 0};
    fwrite(head, 1, 44, f);
    for (int k = 0; k < 16000; ++k) fputc(k & 1 ? 0 : k & 63, f);
    fclose(f);
    FSSpec sound;
    spec_of("sound.wav", &sound);
    QTNewDataReferenceFromFSSpec(&sound, 0, &in, &in_type);
    err = ConvertDataRefToMovieDataRef(in, in_type, out, out_type, 'TVOD', createMovieFileDeleteCurFile, NULL, NULL, 0);
    back = NULL;
    id = 0;
    e2 = NewMovieFromDataRef(&back, newMovieActive, &id, out, out_type);
    printf("convert reference %d ", err);
    about("read", e2, back);
    DisposeMovie(m);
    properties();
    const char *files[] = {"fork.dat", "movie.mov", "second.mov", "store.mov", "sound.wav"};
    for (int k = 0; k < 5; ++k) {
        snprintf(path, sizeof path, "%s/%s", dir, files[k]);
        unlink(path);
    }
}

static void tree(const char *what, long err, QTAtomContainer c)
{
    printf("%s %ld:", what, err);
    QTAtom a = 0;
    while (c && !QTNextChildAnyType(c, kParentAtomIsContainer, a, &a) && a) {
        QTAtomType type = 0;
        QTAtomID id = 0;
        QTGetAtomTypeAndID(c, a, &type, &id);
        printf(" %c%c%c%c %ld", (char)(type >> 24), (char)(type >> 16), (char)(type >> 8), (char)type, id);
        int children = QTCountChildrenOfType(c, a, 0);
        if (children) printf(" (%d)", children);
        else {
            long size = 0;
            Ptr p = NULL;
            QTGetAtomDataPtr(c, a, &size, &p);
            printf(" \"%.*s\"", (int)size, p);
        }
    }
    printf("\n");
}

static void atoms(void)
{
    QTAtomContainer c = NULL, other = NULL, copy = NULL;
    QTAtom a = 0, b = 0, p = 0, x = 0;
    QTNewAtomContainer(&c);
    QTNewAtomContainer(&other);
    QTInsertChild(c, kParentAtomIsContainer, 'aaaa', 1, 1, 3, "one", &a);
    QTInsertChild(c, kParentAtomIsContainer, 'bbbb', 1, 1, 3, "two", &b);
    QTInsertChild(c, kParentAtomIsContainer, 'pppp', 1, 1, 0, NULL, &p);
    QTInsertChild(c, p, 'kidd', 1, 1, 1, "k", NULL);
    QTInsertChild(c, p, 'kidd', 2, 2, 1, "l", NULL);
    p = QTFindChildByID(c, kParentAtomIsContainer, 'pppp', 1, NULL);
    x = QTFindChildByID(c, p, 'kidd', 2, NULL);
    printf("parent %d top %ld\n", QTGetAtomParent(c, x) == p, (long)QTGetAtomParent(c, p));
    QTAtomType t = 0;
    printf("types");
    for (int k = 0; k < 4; ++k) {
        t = QTGetNextChildType(c, kParentAtomIsContainer, t);
        printf(" %c%c%c%c", t ? (char)(t >> 24) : '-', t ? (char)(t >> 16) : '-', t ? (char)(t >> 8) : '-', t ? (char)t : '-');
        if (!t) break;
    }
    Handle h = NewHandle(0);
    a = QTFindChildByID(c, kParentAtomIsContainer, 'aaaa', 1, NULL);
    long err = QTCopyAtomDataToHandle(c, a, h);
    printf("\ndata %ld %.*s", err, (int)GetHandleSize(h), *h);
    printf(" of a parent %d\n", QTCopyAtomDataToHandle(c, p, h));
    err = QTCopyAtom(c, p, &copy);
    tree("copy", err, copy);
    b = QTFindChildByID(c, kParentAtomIsContainer, 'bbbb', 1, NULL);
    err = QTSwapAtoms(c, a, b);
    tree("other type", err, c);
    a = QTFindChildByID(c, p, 'kidd', 1, NULL);
    b = QTFindChildByID(c, p, 'kidd', 2, NULL);
    err = QTSwapAtoms(c, a, b);
    p = QTFindChildByID(c, kParentAtomIsContainer, 'pppp', 1, NULL);
    a = QTFindChildByIndex(c, p, 'kidd', 1, NULL);
    QTAtomID first = 0;
    QTGetAtomTypeAndID(c, a, NULL, &first);
    h = NewHandle(0);
    QTCopyAtomDataToHandle(c, a, h);
    printf("swapped %ld first is %ld %.*s\n", err, first, (int)GetHandleSize(h), *h);
    a = QTFindChildByID(c, kParentAtomIsContainer, 'aaaa', 1, NULL);
    err = QTSetAtomID(c, a, 9);
    tree("new id", err, c);
    QTInsertChild(c, kParentAtomIsContainer, 'aaaa', 3, 2, 1, "z", NULL);
    a = QTFindChildByID(c, kParentAtomIsContainer, 'aaaa', 9, NULL);
    err = QTSetAtomID(c, a, 3);
    tree("id in use", err, c);
    QTInsertChild(other, kParentAtomIsContainer, 'cccc', 5, 1, 5, "other", NULL);
    QTInsertChild(other, kParentAtomIsContainer, 'dddd', 6, 1, 4, "last", NULL);
    b = QTFindChildByID(c, kParentAtomIsContainer, 'bbbb', 1, NULL);
    x = QTFindChildByID(other, kParentAtomIsContainer, 'cccc', 5, NULL);
    err = QTReplaceAtom(c, b, other, x);
    tree("other type", err, c);
    QTInsertChild(other, kParentAtomIsContainer, 'bbbb', 7, 1, 5, "third", &x);
    b = QTFindChildByID(c, kParentAtomIsContainer, 'bbbb', 1, NULL);
    err = QTReplaceAtom(c, b, other, x);
    tree("replaced", err, c);
    err = QTInsertChildren(c, kParentAtomIsContainer, other);
    tree("inserted", err, c);
    p = QTFindChildByID(c, kParentAtomIsContainer, 'pppp', 1, NULL);
    err = QTRemoveChildren(c, p);
    tree("children removed", err, c);
    err = QTRemoveChildren(c, kParentAtomIsContainer);
    tree("all removed", err, c);
    QTDisposeAtomContainer(c);
    QTDisposeAtomContainer(other);
    QTDisposeAtomContainer(copy);
}

static void sounds(void)
{
    SoundDescriptionV1Handle d = (SoundDescriptionV1Handle)NewHandleClear(sizeof(SoundDescription));
    SoundDescriptionHandle s = (SoundDescriptionHandle)d;
    (*s)->descSize = sizeof(SoundDescription);
    (*s)->dataFormat = k16BitBigEndianFormat;
    (*s)->numChannels = 2;
    (*s)->sampleSize = 16;
    (*s)->sampleRate = 44100u << 16;
    Handle ext = NewHandle(6), got = NULL;
    memcpy(*ext, "hello!", 6);
    long err = AddSoundDescriptionExtension(s, ext, siDecompressionParams);
    printf("sound extension %ld version %d size %ld of %ld", err, (*s)->version, (long)GetHandleSize((Handle)s), (long)(*s)->descSize);
    if ((*s)->version == 1)
        printf(" packet %lu %lu %lu %lu", (*d)->samplesPerPacket, (*d)->bytesPerPacket, (*d)->bytesPerFrame, (*d)->bytesPerSample);
    err = GetSoundDescriptionExtension(s, &got, siDecompressionParams);
    printf(" get %ld %.*s", err, got ? (int)GetHandleSize(got) : 0, got ? *got : "");
    err = RemoveSoundDescriptionExtension(s, siDecompressionParams);
    got = NULL;
    long e2 = GetSoundDescriptionExtension(s, &got, siDecompressionParams);
    printf(" remove %ld get %ld %d size %ld version %d\n", err, e2, got != NULL, (long)GetHandleSize((Handle)s), (*s)->version);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    char made[1024];
    snprintf(made, sizeof made, "%s/s32-storageXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdtemp(made);
    realpath(made, dir);
    storage();
    atoms();
    sounds();
    rmdir(dir);
    return 0;
}
