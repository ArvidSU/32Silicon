// sdk: 10.6
// Graphics exporters for JPEG, PNG and TIFF asked for every setting they have, for each kind of input and output
// they take, and for what they say about both.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static char dir[1024];

static const char *name(OSType t)
{
    static char s[4][5];
    static int n;
    char *p = s[n++ & 3];
    sprintf(p, "%c%c%c%c", (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
    return t ? p : "none";
}

static pascal OSErr progress(short message, Fixed done, long refcon) { return 0; }

static void settings(GraphicsExportComponent ge)
{
    long err;
    OSType a = 0, b = 0;
    err = GraphicsExportGetDefaultFileTypeAndCreator(ge, &a, &b);
    printf("default type %ld %s", err, name(a));
    a = 0;
    err = GraphicsExportGetDefaultFileNameExtension(ge, &a);
    printf(" extension %ld %s\n", err, name(a));
    err = GraphicsExportGetOutputFileTypeAndCreator(ge, &a, &b);
    printf("output type %ld %s", err, name(a));
    err = GraphicsExportSetOutputFileTypeAndCreator(ge, 'abcd', 'efgh');
    a = b = 0;
    GraphicsExportGetOutputFileTypeAndCreator(ge, &a, &b);
    printf(" set %ld %s %s\n", err, name(a), name(b));
    GraphicsExportGetDefaultFileTypeAndCreator(ge, &a, &b);
    CodecQ q = 99;
    err = GraphicsExportGetCompressionQuality(ge, &q);
    printf("quality %ld %lx", err, (unsigned long)q);
    err = GraphicsExportSetCompressionQuality(ge, codecMaxQuality);
    q = 99;
    GraphicsExportGetCompressionQuality(ge, &q);
    printf(" set %ld %lx\n", err, (unsigned long)q);
    long v = 99;
    err = GraphicsExportGetCompressionMethod(ge, &v);
    printf("method %ld %ld", err, v);
    err = GraphicsExportSetCompressionMethod(ge, kQTTIFFCompression_PackBits);
    v = 99;
    GraphicsExportGetCompressionMethod(ge, &v);
    printf(" set %ld %ld\n", err, v);
    unsigned long u = 99;
    err = GraphicsExportGetTargetDataSize(ge, &u);
    printf("target size %ld %lu", err, u);
    err = GraphicsExportSetTargetDataSize(ge, 5000);
    u = 99;
    GraphicsExportGetTargetDataSize(ge, &u);
    printf(" set %ld %lu back %ld\n", err, u, (long)GraphicsExportSetTargetDataSize(ge, 0));
    Fixed h = 99, w = 99;
    err = GraphicsExportGetResolution(ge, &h, &w);
    printf("resolution %ld %lx %lx", err, (long)h, (long)w);
    err = GraphicsExportSetResolution(ge, 144 << 16, 144 << 16);
    h = w = 99;
    GraphicsExportGetResolution(ge, &h, &w);
    printf(" set %ld %lx %lx\n", err, (long)h, (long)w);
    v = 99;
    err = GraphicsExportGetDepth(ge, &v);
    printf("depth %ld %ld", err, v);
    err = GraphicsExportSetDepth(ge, 32);
    v = 99;
    GraphicsExportGetDepth(ge, &v);
    printf(" set %ld %ld\n", err, v);
    if (a == kQTFileTypeTIFF) GraphicsExportSetDepth(ge, 0);
    Boolean yes = 9;
    err = GraphicsExportGetDontRecompress(ge, &yes);
    printf("dont recompress %ld %d", err, yes);
    err = GraphicsExportSetDontRecompress(ge, true);
    yes = 9;
    GraphicsExportGetDontRecompress(ge, &yes);
    printf(" set %ld %d back %ld\n", err, yes, (long)GraphicsExportSetDontRecompress(ge, false));
    u = 99;
    err = GraphicsExportGetInterlaceStyle(ge, &u);
    printf("interlace %ld %lu", err, u);
    err = GraphicsExportSetInterlaceStyle(ge, kQTPNGInterlaceAdam7);
    u = 99;
    GraphicsExportGetInterlaceStyle(ge, &u);
    printf(" set %ld %lu back %ld\n", err, u, (long)GraphicsExportSetInterlaceStyle(ge, 0));
    yes = 9;
    err = GraphicsExportGetExifEnabled(ge, &yes);
    printf("exif %ld %d", err, yes);
    err = GraphicsExportSetExifEnabled(ge, true);
    yes = 9;
    GraphicsExportGetExifEnabled(ge, &yes);
    printf(" set %ld %d back %ld\n", err, yes, (long)GraphicsExportSetExifEnabled(ge, false));
    long tw = 99, th = 99;
    yes = 9;
    err = GraphicsExportGetThumbnailEnabled(ge, &yes, &tw, &th);
    printf("thumbnail %ld %d %ld %ld", err, yes, tw, th);
    err = GraphicsExportSetThumbnailEnabled(ge, true, 50, 60);
    yes = 9;
    tw = th = 99;
    GraphicsExportGetThumbnailEnabled(ge, &yes, &tw, &th);
    printf(" set %ld %d %ld %ld back %ld\n", err, yes, tw, th, (long)GraphicsExportSetThumbnailEnabled(ge, false, 0, 0));
    UInt32 f = 99;
    err = GraphicsExportGetFlags(ge, &f);
    printf("flags %ld %lx", err, (unsigned long)f);
    err = GraphicsExportSetFlags(ge, 1);
    f = 99;
    GraphicsExportGetFlags(ge, &f);
    printf(" set %ld %lx back %ld\n", err, (unsigned long)f, (long)GraphicsExportSetFlags(ge, 0));
    ICMProgressProcRecord pr = {(ICMProgressUPP)progress, 5}, pg = {0};
    err = GraphicsExportSetProgressProc(ge, &pr);
    printf("progress %ld", err);
    err = GraphicsExportGetProgressProc(ge, &pg);
    printf(" %ld %d %ld none %ld\n", err, pg.progressProc == pr.progressProc, pg.progressRefCon, (long)GraphicsExportSetProgressProc(ge, NULL));
    Handle p = (Handle)-1;
    err = GraphicsExportGetColorSyncProfile(ge, &p);
    printf("profile %ld %d set none %ld\n", err, p != NULL && p != (Handle)-1, (long)GraphicsExportSetColorSyncProfile(ge, NULL));
    UserData ud;
    NewUserData(&ud);
    printf("meta data %ld", (long)GraphicsExportSetMetaData(ge, ud));
    printf(" get %ld\n", (long)GraphicsExportGetMetaData(ge, ud));
    DisposeUserData(ud);
    QTAtomContainer c = NULL;
    err = GraphicsExportGetSettingsAsAtomContainer(ge, &c);
    printf("settings %ld %d", err, c && QTCountChildrenOfType(c, kParentAtomIsContainer, 0) > 0);
    if (c) printf(" set %ld", (long)GraphicsExportSetSettingsFromAtomContainer(ge, c));
    Handle text = NULL;
    err = GraphicsExportGetSettingsAsText(ge, &text);
    printf(" as text %ld %d", err, text && GetHandleSize(text) > 0);
    c = NULL;
    err = GraphicsExportGetMIMETypeList(ge, &c);
    printf(" mime types %ld %d\n", err, c && QTCountChildrenOfType(c, kParentAtomIsContainer, 0) > 0);
}

static void input(const char *what, long err, GraphicsExportComponent ge)
{
    printf("%s %ld", what, err);
    GWorldPtr world = (GWorldPtr)-1;
    PixMapHandle pm = (PixMapHandle)-1;
    CGImageRef image = (CGImageRef)-1;
    GraphicsImportComponent gi = (GraphicsImportComponent)-1;
    Handle h = (Handle)-1;
    PicHandle pic = (PicHandle)-1;
    err = GraphicsExportGetInputGWorld(ge, &world);
    printf(" world %ld %s", err, world == (GWorldPtr)-1 ? "left" : world ? "yes" : "no");
    err = GraphicsExportGetInputPixmap(ge, &pm);
    printf(" pixmap %ld %s", err, pm == (PixMapHandle)-1 ? "left" : pm ? "yes" : "no");
    err = GraphicsExportGetInputCGImage(ge, &image);
    printf(" image %ld %s", err, image == (CGImageRef)-1 ? "left" : image ? "yes" : "no");
    err = GraphicsExportGetInputGraphicsImporter(ge, &gi);
    printf(" importer %ld %s", err, gi == (GraphicsImportComponent)-1 ? "left" : gi ? "yes" : "no");
    err = GraphicsExportGetInputHandle(ge, &h);
    printf(" handle %ld %s", err, h == (Handle)-1 ? "left" : h ? "yes" : "no");
    err = GraphicsExportGetInputPicture(ge, &pic);
    printf(" picture %ld %s\n", err, pic == (PicHandle)-1 ? "left" : pic ? "yes" : "no");
    Rect r = {-1, -1, -1, -1};
    long depth = -1;
    err = GraphicsExportGetInputImageDimensions(ge, &r);
    printf("  size %ld %d,%d,%d,%d", err, r.top, r.left, r.bottom, r.right);
    err = GraphicsExportGetInputImageDepth(ge, &depth);
    printf(" depth %ld %ld", err, depth);
    ImageDescriptionHandle d = NULL;
    err = GraphicsExportGetInputImageDescription(ge, &d);
    printf(" description %ld %s", err, d ? name((*d)->cType) : "no");
    unsigned long size = 99;
    err = GraphicsExportGetInputDataSize(ge, &size);
    printf(" data %ld %d", err, size != 99 && size > 0);
    Boolean yes = 9;
    err = GraphicsExportMayExporterReadInputData(ge, &yes);
    printf(" may read %ld %d", err, yes);
    yes = 9;
    err = GraphicsExportCanTranscode(ge, &yes);
    printf(" transcode %ld %d", err, yes);
    yes = 9;
    QTAtomContainer c = NULL;
    err = GraphicsExportCanUseCompressor(ge, &yes, &c);
    printf(" compressor %ld %d\n", err, yes);
}

static long file_size(const char *file)
{
    char path[1100];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", dir, file);
    return stat(path, &st) ? -1 : (long)st.st_size;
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

static void run(OSType type)
{
    GraphicsExportComponent ge = NULL;
    printf("==== %s %d\n", name(type), OpenADefaultComponent(GraphicsExporterComponentType, type, &ge));
    settings(ge);
    GWorldPtr world;
    Rect r = {0, 0, 10, 20};
    QTNewGWorld(&world, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    PixMapHandle pm = GetGWorldPixMap(world);
    LockPixels(pm);
    memset(GetPixBaseAddr(pm), 0xff, GetPixRowBytes(pm) * 10);
    unsigned long wrote = 99;
    printf("nothing in %ld\n", (long)GraphicsExportDoExport(ge, &wrote));
    input("world", GraphicsExportSetInputGWorld(ge, world), ge);
    printf("nowhere %ld\n", (long)GraphicsExportDoExport(ge, &wrote));
    Handle out = NewHandle(0), got = NULL;
    printf("to handle %ld", (long)GraphicsExportSetOutputHandle(ge, out));
    long err = GraphicsExportGetOutputHandle(ge, &got);
    printf(" get %ld %d", err, got == out);
    FSSpec spec, back;
    memset(&back, 0, sizeof back);
    err = GraphicsExportGetOutputFile(ge, &back);
    printf(" file %ld", err);
    Handle ref = NULL;
    OSType ref_type = 0;
    err = GraphicsExportGetOutputDataReference(ge, &ref, &ref_type);
    printf(" reference %ld %s\n", err, name(ref_type));
    err = GraphicsExportDoExport(ge, &wrote);
    printf("export %ld same size %d\n", err, wrote == GetHandleSize(out) && wrote > 0);
    unsigned char head[5] = {0};
    err = GraphicsExportReadOutputData(ge, head, 0, 4);
    printf("read output %ld %d", err, !memcmp(head, *out, 4));
    unsigned long mark = 99, offset = 99, most = 99;
    err = GraphicsExportGetOutputMark(ge, &mark);
    printf(" mark %ld %d", err, mark == wrote);
    err = GraphicsExportSetOutputMark(ge, 4);
    mark = 99;
    GraphicsExportGetOutputMark(ge, &mark);
    printf(" set %ld %lu", err, mark);
    err = GraphicsExportWriteOutputData(ge, "abcd", 4);
    GraphicsExportGetOutputMark(ge, &mark);
    printf(" write %ld %lu %d", err, mark, !memcmp(*out + 4, "abcd", 4));
    Boolean cut = 9;
    err = GraphicsExportGetOutputOffsetAndMaxSize(ge, &offset, &most, &cut);
    printf(" offset %ld %lu %lx %d\n", err, offset, most, cut);
    err = GraphicsExportSetOutputOffsetAndMaxSize(ge, 100, 0xffffffff, false);
    offset = most = 99;
    GraphicsExportGetOutputOffsetAndMaxSize(ge, &offset, &most, &cut);
    printf("offset set %ld %lu %lx %d", err, offset, most, cut);
    SetHandleSize(out, 0);
    err = GraphicsExportDoExport(ge, &wrote);
    printf(" export %ld extra %ld back %ld\n", err, GetHandleSize(out) - (long)wrote, (long)GraphicsExportSetOutputOffsetAndMaxSize(ge, 0, 0xffffffff, true));
    spec_of("out.img", &spec);
    err = GraphicsExportSetOutputFile(ge, &spec);
    printf("to file %ld", err);
    err = GraphicsExportGetOutputFile(ge, &back);
    printf(" get %ld %.*s", err, back.name[0], back.name + 1);
    ref_type = 0;
    err = GraphicsExportGetOutputDataReference(ge, &ref, &ref_type);
    printf(" reference %ld %s", err, name(ref_type));
    err = GraphicsExportDoExport(ge, &wrote);
    printf(" export %ld same size %d", err, file_size("out.img") == (long)wrote);
    FInfo fi = {0};
    FSpGetFInfo(&spec, &fi);
    printf(" type %s %s\n", name(fi.fdType), name(fi.fdCreator));

    SetHandleSize(out, 0);
    GraphicsExportSetOutputHandle(ge, out);
    err = GraphicsExportDoExport(ge, NULL);
    GraphicsImportComponent gi = NULL;
    GetGraphicsImporterForFile(&spec, &gi);
    input("importer", GraphicsExportSetInputGraphicsImporter(ge, gi), ge);
    Handle other = NewHandle(0);
    GraphicsExportSetOutputHandle(ge, other);
    err = GraphicsExportDoExport(ge, &wrote);
    printf("export %ld %d\n", err, GetHandleSize(other) > 0);
    ImageDescriptionHandle d = NULL;
    GraphicsImportGetImageDescription(gi, &d);
    input("handle", GraphicsExportSetInputHandle(ge, out, d), ge);
    err = GraphicsExportSetInputOffsetAndLimit(ge, 0, GetHandleSize(out));
    offset = most = 99;
    printf("limits %ld %ld", err, (long)GraphicsExportGetInputOffsetAndLimit(ge, &offset, &most));
    printf(" %lu %d", offset, most == GetHandleSize(out));
    memset(head, 0, 5);
    err = GraphicsExportReadInputData(ge, head, 0, 4);
    printf(" read %ld %d", err, !memcmp(head, *out, 4));
    SetHandleSize(other, 0);
    err = GraphicsExportDoExport(ge, &wrote);
    printf(" export %ld %d\n", err, GetHandleSize(other) > 0);
    HLock(out);
    err = GraphicsExportSetInputPtr(ge, *out, GetHandleSize(out), d);
    Ptr p = NULL;
    unsigned long n = 0;
    long e2 = GraphicsExportGetInputPtr(ge, &p, &n);
    printf("pointer %ld get %ld %d %d", err, e2, p == *out, n == GetHandleSize(out));
    err = GraphicsExportDoExport(ge, &wrote);
    printf(" export %ld\n", err);
    err = GraphicsExportSetInputFile(ge, &spec, d);
    memset(&back, 0, sizeof back);
    e2 = GraphicsExportGetInputFile(ge, &back);
    printf("file %ld get %ld %.*s", err, e2, back.name[0], back.name + 1);
    ref = NULL;
    ref_type = 0;
    err = GraphicsExportGetInputDataReference(ge, &ref, &ref_type);
    printf(" reference %ld %s", err, name(ref_type));
    err = GraphicsExportSetInputDataReference(ge, ref, ref_type, d);
    printf(" set %ld", err);
    err = GraphicsExportDoExport(ge, &wrote);
    printf(" export %ld\n", err);
    PicHandle pic = NULL;
    GraphicsImportGetAsPicture(gi, &pic);
    input("picture", GraphicsExportSetInputPicture(ge, pic), ge);
    SetHandleSize(other, 0);
    err = GraphicsExportDoExport(ge, &wrote);
    printf("export %ld %d\n", err, GetHandleSize(other) > 0);
    CGImageRef image = NULL;
    GraphicsImportCreateCGImage(gi, &image, 0);
    input("image", GraphicsExportSetInputCGImage(ge, image), ge);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef cg = CGBitmapContextCreate(NULL, 20, 10, 8, 80, rgb, kCGImageAlphaPremultipliedFirst), cg2 = NULL;
    err = GraphicsExportSetInputCGBitmapContext(ge, cg);
    e2 = GraphicsExportGetInputCGBitmapContext(ge, &cg2);
    printf("bitmap context %ld get %ld %d", err, e2, cg2 == cg);
    SetHandleSize(other, 0);
    err = GraphicsExportDoExport(ge, &wrote);
    printf(" export %ld %d\n", err, GetHandleSize(other) > 0);
    GraphicsExportSetInputGWorld(ge, world);
    GWorldPtr canvas;
    Rect half = {0, 0, 5, 10}, whole = {0, 0, 10, 20};
    QTNewGWorld(&canvas, k32ARGBPixelFormat, &whole, NULL, NULL, 0);
    PixMapHandle cm = GetGWorldPixMap(canvas);
    LockPixels(cm);
    memset(GetPixBaseAddr(cm), 0, GetPixRowBytes(cm) * 10);
    err = GraphicsExportDrawInputImage(ge, canvas, NULL, &whole, &half);
    const unsigned char *px = (const unsigned char *)GetPixBaseAddr(cm);
    printf("draw input %ld inside %02x outside %02x\n", err, px[4 * 5 + 1], px[4 * 15 + 1]);
    CloseComponent(gi);
    CloseComponent(ge);
    char path[1100];
    snprintf(path, sizeof path, "%s/out.img", dir);
    unlink(path);
}

int main(void)
{
    EnterMovies();
    char made[1024];
    snprintf(made, sizeof made, "%s/s32-exportXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdtemp(made);
    realpath(made, dir);
    run(kQTFileTypeJPEG);
    run(kQTFileTypePNG);
    run(kQTFileTypeTIFF);
    rmdir(dir);
    return 0;
}
