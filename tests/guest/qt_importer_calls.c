// sdk: 10.6
// Graphics importers asked for everything they keep: data source, bounds, matrix, clip, source and destination
// rectangles, transfer mode, flags, quality, progress, profiles, meta data, pictures and image files made from them.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

enum { WIDTH = 8, HEIGHT = 6 };
static char dir[1024];

static const char *name(OSType t)
{
    static char s[4][5];
    static int n;
    char *p = s[n++ & 3];
    sprintf(p, "%c%c%c%c", (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
    return t ? p : "none";
}

static void rect(const char *what, long err, const Rect *r) { printf("%s %ld %d,%d,%d,%d\n", what, err, r->top, r->left, r->bottom, r->right); }

static void matrix(const char *what, long err, const MatrixRecord *m)
{
    printf("%s %ld %.3f %.3f %.3f %.3f at %.2f %.2f\n", what, err, m->matrix[0][0] / 65536.0, m->matrix[0][1] / 65536.0, m->matrix[1][0] / 65536.0, m->matrix[1][1] / 65536.0,
           m->matrix[2][0] / 65536.0, m->matrix[2][1] / 65536.0);
}

static Handle bitmap(void)
{
    int row = (WIDTH * 3 + 3) & ~3, size = 54 + row * HEIGHT;
    Handle h = NewHandleClear(size);
    unsigned char *p = (unsigned char *)*h;
    p[0] = 'B', p[1] = 'M', p[2] = size & 255, p[3] = size >> 8, p[10] = 54, p[14] = 40, p[18] = WIDTH, p[22] = HEIGHT, p[26] = 1, p[28] = 24;
    p[38] = 0x13, p[39] = 0x0b, p[42] = 0x13, p[43] = 0x0b;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            unsigned char *q = p + 54 + (HEIGHT - 1 - y) * row + x * 3;
            q[0] = x < 4 ? 255 : 0;
            q[1] = y < 3 ? 255 : 0;
            q[2] = x < 4 ? 0 : 255;
        }
    return h;
}

static void clear(GWorldPtr world)
{
    PixMapHandle pm = GetGWorldPixMap(world);
    LockPixels(pm);
    memset(GetPixBaseAddr(pm), 0x80, GetPixRowBytes(pm) * 16);
}

static void picture(const char *what, long err, GWorldPtr world)
{
    PixMapHandle pm = GetGWorldPixMap(world);
    const char *base = GetPixBaseAddr(pm);
    printf("%s %ld\n", what, err);
    for (int y = 0; y < 14; y += 2) {
        printf("  ");
        for (int x = 0; x < 14; ++x) {
            const unsigned char *q = (const unsigned char *)base + y * GetPixRowBytes(pm) + 4 * x;
            int v = 0, odd = 0;
            for (int k = 1; k < 4; ++k) {
                v = v << 1 | (q[k] > 0xb0);
                odd += q[k] > 0x50 && q[k] <= 0xb0;
            }
            printf("%c", odd == 3 ? '.' : odd ? '?' : "0bgcrmyw"[v]);
        }
        printf("\n");
    }
}

static int calls;

static pascal OSErr progress(short message, Fixed done, long refcon)
{
    ++calls;
    return 0;
}

static Handle file_ref(const char *file, OSType *type, FSSpec *spec)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/%s", dir, file);
    CFStringRef s = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    Handle ref = NULL;
    QTNewDataReferenceFromFullPathCFString(s, kQTPOSIXPathStyle, 0, &ref, type);
    CFRelease(s);
    if (spec) {
        FSRef folder;
        FSSpec at;
        FSPathMakeRef((const UInt8 *)dir, &folder, NULL);
        FSCatalogInfo info;
        FSGetCatalogInfo(&folder, kFSCatInfoNodeID | kFSCatInfoVolume, &info, NULL, &at, NULL);
        Str255 text;
        text[0] = strlen(file);
        memcpy(text + 1, file, text[0]);
        FSMakeFSSpec(info.volume, info.nodeID, text, spec);
    }
    return ref;
}

static long file_size(const char *file)
{
    char path[1100];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", dir, file);
    return stat(path, &st) ? -1 : (long)st.st_size;
}

int main(void)
{
    EnterMovies();
    char made[1024];
    snprintf(made, sizeof made, "%s/s32-importXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdtemp(made);
    realpath(made, dir);
    Handle data = bitmap(), ref = NULL;
    char path[1100];
    snprintf(path, sizeof path, "%s/image.bmp", dir);
    FILE *f = fopen(path, "w");
    fwrite(*data, 1, GetHandleSize(data), f);
    fclose(f);
    FSSpec spec, other;
    OSType type = 0;
    ref = file_ref("image.bmp", &type, &spec);

    GraphicsImportComponent gi = NULL;
    long err = GetGraphicsImporterForFile(&spec, &gi);
    printf("for file %ld %d", err, gi != NULL);
    if (gi) CloseComponent(gi);
    gi = NULL;
    err = GetGraphicsImporterForFileWithFlags(&spec, &gi, kDontUseValidateToFindGraphicsImporter);
    printf(" with flags %ld %d", err, gi != NULL);
    if (gi) CloseComponent(gi);
    gi = NULL;
    err = GetGraphicsImporterForDataRefWithFlags(ref, type, &gi, 0);
    printf(" data ref %ld %d\n", err, gi != NULL);

    FSSpec got;
    memset(&got, 0, sizeof got);
    err = GraphicsImportGetDataFile(gi, &got);
    printf("data file %ld %.*s set %ld\n", err, got.name[0], got.name + 1, (long)GraphicsImportSetDataFile(gi, &spec));
    Handle back = NULL;
    OSType back_type = 0;
    err = GraphicsImportGetDataReference(gi, &back, &back_type);
    printf("data reference %ld %s", err, name(back_type));
    printf("\n");
    unsigned long offset = 99, size = 99;
    err = GraphicsImportGetDataOffsetAndSize(gi, &offset, &size);
    printf("offset and size %ld %lu %lu", err, offset, size);
    wide offset64, size64;
    offset64.hi = size64.hi = 0;
    offset64.lo = size64.lo = 99;
    err = GraphicsImportGetDataOffsetAndSize64(gi, &offset64, &size64);
    printf(" 64 %ld %lu %lu", err, (unsigned long)offset64.lo, (unsigned long)size64.lo);
    err = GraphicsImportGetBaseDataOffsetAndSize64(gi, &offset64, &size64);
    printf(" base %ld %lu %lu\n", err, (unsigned long)offset64.lo, (unsigned long)size64.lo);
    err = GraphicsImportGetDataReferenceOffsetAndLimit(gi, &offset, &size);
    printf("offset and limit %ld %lu %lx", err, offset, size);
    err = GraphicsImportGetDataReferenceOffsetAndLimit64(gi, &offset64, &size64);
    printf(" 64 %ld %lu %lx:%lx", err, (unsigned long)offset64.lo, (unsigned long)size64.hi, (unsigned long)size64.lo);
    printf(" set %ld", (long)GraphicsImportSetDataReferenceOffsetAndLimit(gi, 0, GetHandleSize(data)));
    err = GraphicsImportGetDataReferenceOffsetAndLimit(gi, &offset, &size);
    printf(" then %ld %lu %lu", err, offset, size);
    offset64.hi = 0, offset64.lo = 0, size64.hi = 0, size64.lo = 1000;
    printf(" set 64 %ld", (long)GraphicsImportSetDataReferenceOffsetAndLimit64(gi, &offset64, &size64));
    err = GraphicsImportGetDataReferenceOffsetAndLimit(gi, &offset, &size);
    printf(" then %ld %lu %lu\n", err, offset, size);
    char bytes[9] = {0};
    err = GraphicsImportReadData(gi, bytes, 0, 2);
    printf("read %ld %s", err, bytes);
    offset64.lo = 0;
    memset(bytes, 0, 9);
    err = GraphicsImportReadData64(gi, bytes, &offset64, 2);
    printf(" 64 %ld %s validate", err, bytes);
    Boolean valid = 9;
    err = GraphicsImportValidate(gi, &valid);
    printf(" %ld %d\n", err, valid);

    Rect r;
    err = GraphicsImportGetNaturalBounds(gi, &r);
    rect("natural bounds", err, &r);
    err = GraphicsImportGetBoundsRect(gi, &r);
    rect("bounds", err, &r);
    err = GraphicsImportGetSourceRect(gi, &r);
    rect("source rect", err, &r);
    err = GraphicsImportGetDestRect(gi, &r);
    rect("destination rect", err, &r);
    MatrixRecord m;
    err = GraphicsImportGetMatrix(gi, &m);
    matrix("matrix", err, &m);
    RgnHandle rgn = NULL;
    err = GraphicsImportGetClip(gi, &rgn);
    printf("clip %ld %d", err, rgn != NULL);
    printf("\n");
    long mode = 99;
    RGBColor color = {1, 2, 3};
    err = GraphicsImportGetGraphicsMode(gi, &mode, &color);
    printf("mode %ld %ld %x", err, mode, color.red);
    CodecQ quality = 99;
    err = GraphicsImportGetQuality(gi, &quality);
    printf(" quality %ld %lx", err, (unsigned long)quality);
    long flags = 99;
    err = GraphicsImportGetFlags(gi, &flags);
    printf(" flags %ld %lx set %ld", err, flags, (long)GraphicsImportSetFlags(gi, kGraphicsImporterDontDoGammaCorrection));
    err = GraphicsImportGetFlags(gi, &flags);
    printf(" then %ld %lx back %ld\n", err, flags, (long)GraphicsImportSetFlags(gi, 0));
    long all = -1;
    unsigned long count = 99, index = 99;
    err = GraphicsImportGetImageCount(gi, &count);
    printf("images %ld %lu", err, count);
    err = GraphicsImportGetImageIndex(gi, &index);
    printf(" index %ld %lu", err, index);
    printf(" set %ld", (long)GraphicsImportSetImageIndex(gi, 1));
    printf(" too far %ld zero %ld", (long)GraphicsImportSetImageIndex(gi, 2), (long)GraphicsImportSetImageIndex(gi, 0));
    GraphicsImportSetImageIndex(gi, 1);
    printf(" thumbnail %ld\n", (long)GraphicsImportSetImageIndexToThumbnail(gi));
    ICMProgressProcRecord pr = {(ICMProgressUPP)progress, 5}, pg = {0};
    printf("progress %ld", (long)GraphicsImportSetProgressProc(gi, &pr));
    err = GraphicsImportGetProgressProc(gi, &pg);
    printf(" %ld %d %ld", err, pg.progressProc == pr.progressProc, pg.progressRefCon);
    printf("\n");
    ImageDescriptionHandle d = NULL;
    err = GraphicsImportGetImageDescription(gi, &d);
    printf("description %ld %s depth %d size %ld %dx%d clut %d\n", err, name((*d)->cType), (*d)->depth, (long)(*d)->dataSize, (*d)->width, (*d)->height, (*d)->clutID);
    Boolean generic = 9, matching = 9;
    err = GraphicsImportGetReturnGenericColorSyncProfile(gi, &generic);
    printf("generic %ld %d set %ld", err, generic, (long)GraphicsImportSetReturnGenericColorSyncProfile(gi, true));
    err = GraphicsImportGetReturnGenericColorSyncProfile(gi, &generic);
    printf(" %ld %d\n", err, generic);
    GraphicsImportSetReturnGenericColorSyncProfile(gi, false);

    GWorldPtr world = NULL;
    SetRect(&r, 0, 0, 16, 16);
    QTNewGWorld(&world, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    printf("world %ld", (long)GraphicsImportSetGWorld(gi, world, NULL));
    CGrafPtr port = NULL;
    GDHandle gd = NULL;
    err = GraphicsImportGetGWorld(gi, &port, &gd);
    printf(" %ld %d\n", err, port == world);
    err = GraphicsImportWillUseColorMatching(gi, &matching);
    clear(world);
    err = GraphicsImportDraw(gi);
    picture("drawn", err, world);
    printf("progress called %d", calls > 0);
    printf(" none %ld\n", (long)GraphicsImportSetProgressProc(gi, NULL));
    SetRect(&r, 2, 2, 10, 8);
    err = GraphicsImportSetBoundsRect(gi, &r);
    clear(world);
    GraphicsImportDraw(gi);
    picture("moved", err, world);
    SetRect(&r, 4, 0, 8, 6);
    err = GraphicsImportSetSourceRect(gi, &r);
    clear(world);
    GraphicsImportDraw(gi);
    picture("right half", err, world);
    err = GraphicsImportGetBoundsRect(gi, &r);
    rect("bounds then", err, &r);
    err = GraphicsImportGetDestRect(gi, &r);
    rect("destination then", err, &r);
    err = GraphicsImportGetMatrix(gi, &m);
    matrix("matrix then", err, &m);
    SetRect(&r, 0, 0, 12, 12);
    err = GraphicsImportSetDestRect(gi, &r);
    printf("destination set %ld\n", err);
    err = GraphicsImportGetMatrix(gi, &m);
    matrix("matrix then", err, &m);
    err = GraphicsImportGetBoundsRect(gi, &r);
    rect("bounds then", err, &r);
    printf("source rect gone %ld\n", (long)GraphicsImportSetSourceRect(gi, NULL));
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, 2 << 16, 2 << 16, 0, 0);
    err = GraphicsImportSetMatrix(gi, &m);
    rgn = NewRgn();
    SetRectRgn(rgn, 0, 0, 6, 12);
    printf("set clip %ld\n", (long)GraphicsImportSetClip(gi, rgn));
    clear(world);
    GraphicsImportDraw(gi);
    picture("doubled and clipped", err, world);
    RgnHandle clip = NULL;
    err = GraphicsImportGetClip(gi, &clip);
    Rect cr = {-1, -1, -1, -1};
    if (clip) GetRegionBounds(clip, &cr);
    rect("clip then", err, &cr);
    printf("no clip %ld\n", (long)GraphicsImportSetClip(gi, NULL));

    back = NULL;
    printf("defaults: aliased %ld", (long)GraphicsImportGetAliasedDataReference(gi, &back, &back_type));
    printf(" source rect %ld", (long)GraphicsImportGetDefaultSourceRect(gi, &r));
    printf(" matrix %ld", (long)GraphicsImportGetDefaultMatrix(gi, &m));
    printf(" clip %ld", (long)GraphicsImportGetDefaultClip(gi, &rgn));
    printf(" mode %ld", (long)GraphicsImportGetDefaultGraphicsMode(gi, &mode, &color));
    printf(" all pixels %ld", (long)GraphicsImportDoesDrawAllPixels(gi, (short *)&all));
    UserData ud = NULL;
    NewUserData(&ud);
    printf(" meta data %ld", (long)GraphicsImportGetMetaData(gi, ud));
    DisposeUserData(ud);
    Handle profile = NULL;
    printf(" profile %ld\n", (long)GraphicsImportGetColorSyncProfile(gi, &profile));
    CGImageRef image = NULL;
    err = GraphicsImportCreateCGImage(gi, &image, 0);
    printf("image %ld", err);
    if (image) printf(" %dx%d", (int)CGImageGetWidth(image), (int)CGImageGetHeight(image));
    PicHandle pic = NULL;
    err = GraphicsImportGetAsPicture(gi, &pic);
    printf(" picture %ld", err);
    if (pic) QDGetPictureBounds(pic, &cr);
    rect("", pic != NULL, &cr);
    file_ref("saved.pict", &type, &other);
    err = GraphicsImportSaveAsPicture(gi, &other, smSystemScript);
    printf("save picture %ld file %d", err, file_size("saved.pict") > 600);
    OpenCPicParams header;
    memset(&header, 0, sizeof header);
    short refnum = 0;
    FSpOpenDF(&other, fsRdPerm, &refnum);
    Rect frame = {-1, -1, -1, -1};
    err = GetPictureFileHeader(refnum, &frame, &header);
    printf(" header %ld version %d", err, header.version);
    rect(" frame", 0, &frame);
    SetGWorld(world, NULL);
    clear(world);
    SetRect(&r, 0, 0, 16, 12);
    err = DrawPictureFile(refnum, &r, NULL);
    printf("picture file %ld\n", err);
    PicHandle thumb = (PicHandle)NewHandle(0);
    err = MakeThumbnailFromPictureFile(refnum, 0, thumb, NULL);
    printf("thumbnail %ld %d\n", err, GetHandleSize((Handle)thumb) > 0);
    FSClose(refnum);
    file_ref("saved.qtif", &type, &other);
    err = GraphicsImportSaveAsQuickTimeImageFile(gi, &other, smSystemScript);
    printf("save image %ld file %d", err, file_size("saved.qtif") > 0);
    Handle out = file_ref("saved2.qtif", &type, NULL);
    err = GraphicsImportSaveAsQuickTimeImageFileToDataRef(gi, out, type);
    printf(" to data ref %ld file %d", err, file_size("saved2.qtif") > 0);
    out = file_ref("saved2.pict", &type, NULL);
    err = GraphicsImportSaveAsPictureToDataRef(gi, out, type);
    printf(" picture %ld file %d", err, file_size("saved2.pict") > 600);
    out = file_ref("saved.png", &type, &other);
    err = GraphicsImportExportImageFile(gi, kQTFileTypePNG, 0, &other, smSystemScript);
    printf(" export %ld file %d", err, file_size("saved.png") > 0);
    out = file_ref("saved.tif", &type, NULL);
    err = GraphicsImportExportImageFileToDataRef(gi, kQTFileTypeTIFF, 0, out, type);
    printf(" to data ref %ld file %d\n", err, file_size("saved.tif") > 0);
    QTAtomContainer list = NULL;
    err = GraphicsImportGetExportImageTypeList(gi, &list);
    printf("export types %ld %d", err, list && QTCountChildrenOfType(list, kParentAtomIsContainer, kGraphicsExportGroup) > 5);
    list = NULL;
    err = GraphicsImportGetMIMETypeList(gi, &list);
    printf(" mime types %ld %d\n", err, list && QTCountChildrenOfType(list, kParentAtomIsContainer, kMimeInfoGroupTag ) > 0);
    CloseComponent(gi);

    err = OpenADefaultComponent(GraphicsImporterComponentType, kQTFileTypeBMP, &gi);
    printf("own importer %ld", err);
    printf(" data handle %ld", (long)GraphicsImportSetDataHandle(gi, data));
    back = NULL;
    err = GraphicsImportGetDataHandle(gi, &back);
    printf(" %ld %d", err, back == data);
    err = GraphicsImportGetNaturalBounds(gi, &r);
    rect(" bounds", err, &r);
    err = GraphicsImportGetDataFile(gi, &got);
    printf("no file %ld", err);
    back = NULL;
    back_type = 0;
    err = GraphicsImportGetDataReference(gi, &back, &back_type);
    printf(" reference %ld %s", err, name(back_type));
    printf(" set reference %ld", (long)GraphicsImportSetDataReference(gi, ref, rAliasType));
    err = GraphicsImportGetDataHandle(gi, &back);
    printf(" handle then %ld\n", err);
    CloseComponent(gi);
    static const char *const files[] = {"image.bmp", "saved.pict", "saved.qtif", "saved2.qtif", "saved2.pict", "saved.png", "saved.tif"};
    for (int k = 0; k < 7; ++k) {
        snprintf(path, sizeof path, "%s/%s", dir, files[k]);
        unlink(path);
    }
    rmdir(dir);
    return 0;
}
