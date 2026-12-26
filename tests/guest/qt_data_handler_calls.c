// sdk: 10.6
// Data handlers for files and for handles, asked through their calls: opening, reading, writing, sizes, names,
// types, data references and what they say they can do; and data references made from paths, urls and folders.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <QuickTime/QuickTime.h>

static char dir[1024];

static wide far_at(unsigned long lo)
{
    wide w;
    w.hi = 0;
    w.lo = lo;
    return w;
}

static const char *name(OSType t)
{
    static char s[4][5];
    static int n;
    char *p = s[n++ & 3];
    sprintf(p, "%c%c%c%c", (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
    return t ? p : "none";
}

static CFStringRef path_string(const char *file)
{
    return CFStringCreateWithFormat(NULL, NULL, CFSTR("%s/%s"), dir, file);
}

static void text(const char *what, CFStringRef s)
{
    char buffer[2048] = "none";
    if (s) CFStringGetCString(s, buffer, sizeof buffer, kCFStringEncodingUTF8);
    char *found = strstr(buffer, "/qtdh/") ? strstr(buffer, "/qtdh/") : strstr(buffer, "/qtdh");
    printf(" %s %s%s", what, found ? "..." : "", found ? found : buffer);
}

static void show(const char *bytes, int count)
{
    for (int k = 0; k < count; ++k) printf("%c", bytes[k] >= ' ' ? bytes[k] : '.');
    printf("'");
}

static void handler(const char *what, Handle ref, OSType type, int file)
{
    printf("== %s\n", what);
    Component c = GetDataHandler(ref, type, kDataHCanRead | kDataHCanWrite);
    ComponentDescription cd = {0};
    GetComponentInfo(c, &cd, NULL, NULL, NULL);
    printf("component %s %s %s\n", name(cd.componentType), name(cd.componentSubType), name(cd.componentManufacturer));
    DataHandler dh = OpenComponent(c);
    long flags = 0, size = -1, n = -1;
    ComponentResult err = DataHCanUseDataRef(dh, ref, &flags);
    printf("can use %ld read %d write %d\n", (long)err, (flags & kDataHCanRead) != 0, (flags & kDataHCanWrite) != 0);
    Handle got = NULL;
    err = DataHGetDataRef(dh, &got);
    printf("ref before setting %ld %d\n", (long)err, got != NULL);
    if (got) DisposeHandle(got);
    printf("read closed %ld", (long)DataHOpenForRead(dh));
    printf(" set ref %ld", (long)DataHSetDataRef(dh, ref));
    err = DataHGetDataRef(dh, &got);
    printf(" get ref %ld %d", (long)err, got != NULL);
    Boolean equal = 9;
    err = DataHCompareDataRef(dh, ref, &equal);
    printf(" same %ld %d\n", (long)err, equal);
    if (got) DisposeHandle(got);
    if (file) {
        printf("create %ld", (long)DataHCreateFile(dh, 'TVOD', false));
        printf(" again %ld", (long)DataHCreateFile(dh, 'TVOD', false));
        printf(" replacing %ld\n", (long)DataHCreateFile(dh, 'TVOD', true));
    }
    printf("write closed %ld", (long)DataHPutData(dh, ref, 0, &n, 4));
    printf(" open %ld", (long)DataHOpenForWrite(dh));
    printf(" again %ld\n", (long)DataHOpenForWrite(dh));
    Handle data;
    PtrToHand("0123456789abcdefghij", &data, 20);
    err = DataHPutData(dh, data, 0, &n, 20);
    long base = n;
    printf("put %ld", (long)err);
    err = DataHPutData(dh, data, 10, &n, 5);
    printf(" then %ld at %ld", (long)err, n - base);
    printf(" write %ld", (long)DataHWrite(dh, (Ptr) "XY", base + 3, 2, NULL, 0));
    wide at = far_at(base + 5), big = far_at(99);
    if (file) {
        printf(" write64 %ld", (long)DataHWrite64(dh, (Ptr) "Z", &at, 1, NULL, 0));
        at = far_at(0);
        err = DataHAppend64(dh, "end", &at, 3);
        printf(" append %ld at %ld", (long)err, (long)at.lo - base);
        err = DataHGetFileSize64(dh, &big);
        printf(" size %ld %ld:%ld", (long)err, (long)big.hi, (long)big.lo - base);
    }
    printf(" flush %ld finish %ld\n", (long)DataHFlushData(dh), (long)DataHFinishData(dh, NULL, false));
    err = DataHGetFileSize(dh, &size);
    printf("size %ld %ld\n", (long)err, size - base);
    unsigned long room = 0;
    wide more = far_at(1000), added = far_at(99);
    err = DataHPreextend(dh, 1000, &room);
    printf("preextend %ld %lu", (long)err, room);
    err = DataHPreextend64(dh, &more, &added);
    printf(" 64 %ld %lu", (long)err, (unsigned long)added.lo);
    DataHGetFileSize(dh, &size);
    printf(" size %ld\n", size - base);
    printf("cut %ld", (long)DataHSetFileSize(dh, base + 26));
    big = far_at(base + 24);
    if (file) printf(" 64 %ld", (long)DataHSetFileSize64(dh, &big));
    err = DataHCloseForWrite(dh);
    printf(" close %ld again %ld", (long)err, (long)DataHCloseForWrite(dh));
    DataHGetFileSize(dh, &size);
    printf(" size %ld\n", size - base);
    printf("read open %ld again %ld", (long)DataHOpenForRead(dh), (long)DataHOpenForRead(dh));
    Handle into = NewHandleClear(40);
    err = DataHGetData(dh, into, 2, base + 1, 12);
    printf(" get %ld '", (long)err);
    show(*into + 2, 12);
    printf(" past the end %ld", (long)DataHGetData(dh, into, 0, base + 20, 10));
    printf(" behind it %ld", (long)DataHGetData(dh, into, 0, base + 200, 10));
    char buffer[41] = {0};
    err = DataHScheduleData(dh, buffer, base, 24, 0, NULL, NULL);
    printf(" schedule %ld '", (long)err);
    show(buffer, 24);
    at = far_at(base + 10);
    memset(buffer, 0, sizeof buffer);
    if (file) {
        err = DataHScheduleData64(dh, buffer, &at, 6, 0, NULL, NULL);
        printf(" 64 %ld '", (long)err);
        show(buffer, 6);
    }
    printf("\n");
    Boolean reads = 9, writes = 9;
    err = DataHDoesBuffer(dh, &reads, &writes);
    printf("buffers %ld %d %d\n", (long)err, reads, writes);
    long missing = -1, length = -1;
    err = DataHGetDataAvailability(dh, 0, 24, &missing, &length);
    printf("availability %ld %ld %ld", (long)err, missing, length);
    at.lo = 0;
    err = DataHGetDataAvailability64(dh, &at, 24, &big, &length);
    printf(" 64 %ld", (long)err);
    length = -1;
    err = DataHGetDataInBuffer(dh, 0, &length);
    printf(" in buffer %ld", (long)err);
    err = DataHGetScheduleAheadTime(dh, &length);
    printf(" ahead %ld", (long)err);
    UInt32 info = 0x55;
    err = DataHGetInfoFlags(dh, &info);
    printf(" info %ld %lx\n", (long)err, (unsigned long)info);
    Str255 s = "\pnone";
    err = DataHGetFileName(dh, s);
    printf("name %ld %.*s", (long)err, s[0], s + 1);
    OSType file_type = 0;
    err = DataHGetMacOSFileType(dh, &file_type);
    printf(" type %ld %s", (long)err, name(file_type));
    s[0] = 0;
    err = DataHGetMIMEType(dh, s);
    printf(" mime %ld '%.*s'", (long)err, s[0], s + 1);
    DataHFileTypeOrderingHandle order = NULL;
    err = DataHGetFileTypeOrdering(dh, &order);
    printf(" ordering %ld", (long)err);
    for (int k = 0; order && k < GetHandleSize((Handle)order) / 4; ++k) printf(" %s", name((*order)[k]));
    printf("\n");
    CFStringRef target = NULL, full = NULL;
    err = QTGetDataHandlerTargetNameCFString(dh, &target);
    printf("target %ld", (long)err);
    text("is", target);
    err = QTGetDataHandlerFullPathCFString(dh, kQTPOSIXPathStyle, &full);
    printf(" path %ld", (long)err);
    text("is", full);
    Handle folder = NULL;
    OSType folder_type = 0;
    err = QTGetDataHandlerDirectoryDataReference(dh, 0, &folder, &folder_type);
    printf(" folder %ld %s", (long)err, name(folder_type));
    if (folder) {
        CFStringRef p = NULL;
        QTGetDataReferenceFullPathCFString(folder, folder_type, kQTPOSIXPathStyle, &p);
        text("is", p);
        DisposeHandle(folder);
    }
    printf("\n");
    got = NULL;
    err = DataHGetDataRefAsType(dh, type, &got);
    if (file) printf("as own type %ld %d", (long)err, got != NULL);
    got = NULL;
    err = DataHGetDataRefAsType(dh, 'url ', &got);
    printf(" as url %ld %.7s\n", (long)err, got ? *got : "none");
    long device = -1;
    err = DataHGetDeviceIndex(dh, &device);
    printf("device %ld", (long)err);
    Size cache = -1;
    err = DataHGetCacheSizeLimit(dh, &cache);
    printf(" cache %ld set %ld", (long)err, (long)DataHSetCacheSizeLimit(dh, 65536));
    long caps = -1;
    err = DataHGetTemporaryDataRefCapabilities(dh, &caps);
    printf(" temporary %ld %lx\n", (long)err, caps);
    TimeBase tb = NewTimeBase();
    printf("task %ld flush cache %ld time base %ld hints %ld 64 %ld time hints %ld usage %ld\n", (long)DataHTask(dh), (long)DataHFlushCache(dh), (long)DataHSetTimeBase(dh, tb),
           (long)DataHPlaybackHints(dh, 0, 0, 24, 1000), (long)DataHPlaybackHints64(dh, 0, &at, &at, 1000), (long)DataHSetTimeHints(dh, 0, 0, 600, 0, 600),
           (long)DataHSetMovieUsageFlags(dh, 0));
    DisposeTimeBase(tb);
    if (file) {
        printf("type set %ld", (long)DataHSetMacOSFileType(dh, 'abcd'));
        file_type = 0;
        DataHGetMacOSFileType(dh, &file_type);
        printf(" %s", name(file_type));
        Handle other;
        OSType other_type;
        CFStringRef p = path_string("renamed");
        QTNewDataReferenceFromFullPathCFString(p, kQTPOSIXPathStyle, 0, &other, &other_type);
        printf(" rename %ld", (long)DataHRenameFile(dh, other));
        char where[1100];
        CFStringGetCString(p, where, sizeof where, kCFStringEncodingUTF8);
        printf(" there %d", access(where, F_OK) == 0);
        DisposeHandle(other);
        CFRelease(p);
        DataHCloseForRead(dh);
        printf(" delete %ld", (long)DataHDeleteFile(dh));
        printf(" there %d again %ld\n", access(where, F_OK) == 0, (long)DataHDeleteFile(dh));
        unlink(where);
    }
    unsigned long free_size = 0;
    Boolean streaming = 9;
    long block = -1;
    err = DataHGetFreeSpace(dh, &free_size);
    printf("free %ld %d", (long)err, free_size > 1000000);
    err = DataHGetFreeSpace64(dh, &big);
    printf(" 64 %ld", (long)err);
    err = DataHIsStreamingDataHandler(dh, &streaming);
    printf(" streaming %ld %d", (long)err, streaming);
    err = DataHGetPreferredBlockSize(dh, &block);
    printf(" block %ld", (long)err);
    err = DataHGetAvailableFileSize(dh, &size);
    printf(" available %ld", (long)err);
    err = DataHGetAvailableFileSize64(dh, &big);
    printf(" 64 %ld\n", (long)err);
    printf("close %ld", (long)DataHCloseForRead(dh));
    printf(" %d\n", CloseComponent(dh));
    DisposeHandle(data);
    DisposeHandle(into);
}

static void reference(const char *what, OSErr err, Handle ref, OSType type)
{
    printf("%s %d %s", what, err, name(type));
    CFStringRef s = NULL;
    if (ref) {
        OSErr e = QTGetDataReferenceTargetNameCFString(ref, type, &s);
        printf(" name %d", e);
        text("is", s);
        s = NULL;
        e = QTGetDataReferenceFullPathCFString(ref, type, kQTPOSIXPathStyle, &s);
        printf(" path %d", e);
        text("is", s);
        Handle folder = NULL;
        OSType folder_type = 0;
        e = QTGetDataReferenceDirectoryDataReference(ref, type, 0, &folder, &folder_type);
        printf(" folder %d %s", e, name(folder_type));
        s = NULL;
        if (folder) QTGetDataReferenceFullPathCFString(folder, folder_type, kQTPOSIXPathStyle, &s);
        text("is", s);
        DisposeHandle(ref);
    }
    printf("\n");
}

static void references(void)
{
    printf("== references\n");
    char file[1100];
    snprintf(file, sizeof file, "%s/file.mov", dir);
    FILE *f = fopen(file, "w");
    fputs("hello", f);
    fclose(f);
    Handle ref = NULL;
    OSType type = 0;
    CFStringRef path = path_string("file.mov");
    CFURLRef url = CFURLCreateWithFileSystemPath(NULL, path, kCFURLPOSIXPathStyle, false);
    OSErr err = QTNewDataReferenceFromCFURL(url, 0, &ref, &type);
    reference("file url", err, ref, type);
    ref = NULL, type = 0;
    err = QTNewDataReferenceFromURLCFString(CFURLGetString(url), 0, &ref, &type);
    reference("file url string", err, ref, type);
    ref = NULL, type = 0;
    err = QTNewDataReferenceFromURLCFString(CFSTR("http://www.example.com/movies/a%20b.mov"), 0, &ref, &type);
    reference("web url", err, ref, type);
    FSRef folder, item;
    FSPathMakeRef((const UInt8 *)dir, &folder, NULL);
    FSPathMakeRef((const UInt8 *)file, &item, NULL);
    ref = NULL, type = 0;
    err = QTNewDataReferenceFromFSRefCFString(&folder, CFSTR("new file.mov"), 0, &ref, &type);
    reference("folder and name", err, ref, type);
    FSSpec spec;
    FSGetCatalogInfo(&item, kFSCatInfoNone, NULL, NULL, &spec, NULL);
    ref = NULL, type = 0;
    err = QTNewDataReferenceFromFSSpec(&spec, 0, &ref, &type);
    reference("file spec", err, ref, type);
    Handle base = NULL;
    OSType base_type = 0;
    CFStringRef d = CFStringCreateWithCString(NULL, dir, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(d, kQTPOSIXPathStyle, 0, &base, &base_type);
    ref = NULL, type = 0;
    err = QTNewDataReferenceWithDirectoryCFString(base, base_type, CFSTR("inside.mov"), 0, &ref, &type);
    reference("inside a folder", err, ref, type);
    Boolean draws = 9, plays = 9, prefers = 9;
    err = QTNewDataReferenceFromCFURL(url, 0, &ref, &type);
    err = CanQuickTimeOpenDataRef(ref, type, &draws, &plays, &prefers, 0);
    printf("can open a text %d %d %d %d", err, draws, plays, prefers);
    draws = plays = prefers = 9;
    err = CanQuickTimeOpenFile(&spec, 0, 0, &draws, &plays, &prefers, 0);
    printf(" file %d %d %d %d", err, draws, plays, prefers);
    draws = plays = prefers = 9;
    err = CanQuickTimeOpenFile(NULL, 'MooV', 0, &draws, &plays, &prefers, kQTDontUseDataToFindImporter);
    printf(" type MooV %d %d %d %d", err, draws, plays, prefers);
    draws = plays = prefers = 9;
    err = CanQuickTimeOpenFile(NULL, 0, 'png ', &draws, &plays, &prefers, 0);
    printf(" extension png %d %d %d %d\n", err, draws, plays, prefers);
    unlink(file);
    CFRelease(d);
    CFRelease(url);
    CFRelease(path);
}

int main(void)
{
    EnterMovies();
    const char *tmp = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char made[1024], real[1024];
    snprintf(made, sizeof made, "%s/s32-data-XXXXXX", tmp);
    mkdtemp(made);
    realpath(made, real);
    snprintf(dir, sizeof dir, "%s/qtdh", real);
    mkdir(dir, 0755);
    Handle ref = NULL;
    OSType type = 0;
    static const char *const files[] = {"made.dat", "made.aif"};
    for (int k = 0; k < 2; ++k) {
        CFStringRef path = path_string(files[k]);
        OSErr err = QTNewDataReferenceFromFullPathCFString(path, kQTPOSIXPathStyle, 0, &ref, &type);
        printf("file ref %d %s\n", err, name(type));
        handler(files[k], ref, type, 1);
        DisposeHandle(ref);
        CFRelease(path);
    }
    Handle bytes = NewHandle(0);
    PtrToHand(&bytes, &ref, sizeof bytes);
    handler("a handle", ref, HandleDataHandlerSubType, 0);
    DisposeHandle(ref);
    DisposeHandle(bytes);
    references();
    rmdir(dir);
    rmdir(real);
    return 0;
}
