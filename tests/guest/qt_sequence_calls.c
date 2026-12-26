// sdk: 10.6
// Animation and raw sequences compressed and decompressed with every setting a sequence takes, compression through data
// and flush procedures, and pictures compressed in memory and in files.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static const char *name(OSType t)
{
    static char s[4][5];
    static int n;
    char *p = s[n++ & 3];
    sprintf(p, "%c%c%c%c", (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
    return t ? p : "none";
}

static GWorldPtr world(int w, int h)
{
    Rect r = {0, 0, h, w};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static void paint(GWorldPtr gw, int l, int t, int r, int b, UInt32 argb)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    for (int y = t; y < b; ++y)
        for (int x = l; x < r; ++x) {
            UInt8 *p = (UInt8 *)GetPixBaseAddr(pm) + y * QTGetPixMapHandleRowBytes(pm) + 4 * x;
            p[0] = argb >> 24, p[1] = argb >> 16, p[2] = argb >> 8, p[3] = argb;
        }
}

static UInt32 at(GWorldPtr gw, int x, int y)
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    const UInt8 *p = (const UInt8 *)GetPixBaseAddr(pm) + y * QTGetPixMapHandleRowBytes(pm) + 4 * x;
    return p[1] << 16 | p[2] << 8 | p[3];
}

static int differ(GWorldPtr a, GWorldPtr b, int w, int h)
{
    int n = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) n += at(a, x, y) != at(b, x, y);
    return n;
}

static pascal OSErr progress(short message, Fixed done, long refcon) { return noErr; }

static void sequence(CodecType type, short depth)
{
    GWorldPtr src = world(32, 16), out = world(32, 16);
    Rect r = {0, 0, 16, 32};
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    ImageSequence cs = 0, ds = 0;
    paint(src, 0, 0, 32, 16, 0xff3060ff);
    OSErr err = CompressSequenceBegin(&cs, GetGWorldPixMap(src), NULL, &r, NULL, depth, type, anyCodec, codecNormalQuality, codecNormalQuality, 10, NULL,
                                      codecFlagUpdatePreviousComp, d);
    printf("==== %s %d begin %d %s %dx%d depth %d clut %d\n", name(type), depth, err, name((*d)->cType), (*d)->width, (*d)->height, (*d)->depth, (*d)->clutID);
    long rate = 99;
    err = GetCSequenceKeyFrameRate(cs, &rate);
    printf("key frame rate %d %ld", err, rate);
    err = SetCSequenceKeyFrameRate(cs, 4);
    GetCSequenceKeyFrameRate(cs, &rate);
    printf(" set %d %ld", err, rate);
    GWorldPtr prev = (GWorldPtr)-1;
    err = GetCSequencePrevBuffer(cs, &prev);
    printf(" previous %d %s", err, prev == (GWorldPtr)-1 ? "left" : prev ? "yes" : "no");
    ICMProgressProcRecord pr = {(ICMProgressUPP)progress, 0};
    printf(" quality %d frame number %d packet %d progress %d flush %d\n", SetCSequenceQuality(cs, codecHighQuality, codecHighQuality), SetCSequenceFrameNumber(cs, 0),
           SetCSequencePreferredPacketSize(cs, 1400), SetSequenceProgressProc(cs, &pr), SetCSequenceFlushProc(cs, NULL, 0));
    long most = 0;
    GetMaxCompressionSize(GetGWorldPixMap(src), &r, depth, codecNormalQuality, type, anyCodec, &most);
    Handle data = NewHandle(most + 1000);
    HLock(data);
    SetGWorld(out, NULL);
    for (int k = 0; k < 6; ++k) {
        if (k == 1) paint(src, 8, 4, 16, 8, 0xffff0000);
        if (k == 3) paint(src, 20, 2, 22, 14, 0xff00ff00);
        if (k == 5) for (int x = 0; x < 32; ++x) paint(src, x, 0, x + 1, 16, 0xff000000 | x * 0x070401);
        long size = 0;
        UInt8 similarity = 99;
        err = CompressSequenceFrame(cs, GetGWorldPixMap(src), &r, codecFlagUpdatePrevious | codecFlagUpdatePreviousComp, *data, &size, &similarity, NULL);
        long told = 0;
        OSErr e2 = GetCompressedImageSize(d, *data, size, NULL, &told);
        printf("frame %d %d similarity %s size %s told %d %d", k, err, !similarity ? "none" : similarity == 255 ? "same" : "some",
               size < 200 ? "small" : "large", e2, told == size);
        if (!ds) {
            err = DecompressSequenceBegin(&ds, d, out, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, anyCodec);
            printf(" begin %d", err);
        }
        CodecFlags flags = 0;
        err = DecompressSequenceFrameS(ds, *data, size, 0, &flags, NULL);
        printf(" draw %d differ %d\n", err, differ(src, out, 32, 16));
    }
    Boolean same = 9, can = 9;
    err = CDSequenceEquivalentImageDescription(ds, d, &same);
    printf("same description %d %d", err, same);
    err = CDSequenceEquivalentImageDescriptionS(ds, d, &same, &can);
    printf(" s %d %d %d", err, same, can);
    printf(" busy %d flush %d time base %d", CDSequenceBusy(ds), CDSequenceFlush(ds), CDSequenceSetTimeBase(ds, NULL));
    prev = (GWorldPtr)-1;
    err = GetDSequenceImageBuffer(ds, &prev);
    printf(" image buffer %d", err);
    prev = (GWorldPtr)-1;
    err = GetDSequenceScreenBuffer(ds, &prev);
    printf(" screen buffer %d\n", err);
    Rect half = {0, 0, 16, 16};
    MatrixRecord m;
    long size = 0;
    UInt8 similarity;
    CompressSequenceFrame(cs, GetGWorldPixMap(src), &r, codecFlagForceKeyFrame, *data, &size, &similarity, NULL);
    printf("source rect %d", SetDSequenceSrcRect(ds, &half));
    paint(out, 0, 0, 32, 16, 0xffffffff);
    err = DecompressSequenceFrameS(ds, *data, size, 0, NULL, NULL);
    printf(" draw %d left %d right %d", err, at(out, 4, 8) == at(src, 4, 8), at(out, 24, 8) == 0xffffff);
    SetDSequenceSrcRect(ds, NULL);
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 16 << 16, 0);
    err = SetDSequenceMatrix(ds, &m);
    paint(out, 0, 0, 32, 16, 0xffffffff);
    DecompressSequenceFrameS(ds, *data, size, 0, NULL, NULL);
    printf(" matrix %d %d %d\n", err, at(out, 4, 8) == 0xffffff, at(out, 20, 8) == at(src, 4, 8));
    SetDSequenceMatrix(ds, NULL);
    RgnHandle mask = NewRgn();
    SetRectRgn(mask, 0, 0, 32, 8);
    err = SetDSequenceMask(ds, mask);
    paint(out, 0, 0, 32, 16, 0xffffffff);
    DecompressSequenceFrameS(ds, *data, size, 0, NULL, NULL);
    printf("mask %d %d %d", err, at(out, 4, 4) == at(src, 4, 4), at(out, 4, 12) == 0xffffff);
    SetDSequenceMask(ds, NULL);
    RGBColor gray = {0x8000, 0x8000, 0x8000};
    err = SetDSequenceTransferMode(ds, blend, &gray);
    paint(out, 0, 0, 32, 16, 0xffffffff);
    DecompressSequenceFrameS(ds, *data, size, 0, NULL, NULL);
    UInt32 b = at(out, 0, 8) & 255;
    printf(" blend %d %d", err, b >= 126 && b <= 129);
    SetDSequenceTransferMode(ds, srcCopy, NULL);
    GWorldPtr matte = NULL;
    QTNewGWorld(&matte, k8IndexedGrayPixelFormat, &r, NULL, NULL, 0);
    PixMapHandle mm = GetGWorldPixMap(matte);
    LockPixels(mm);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 32; ++x) ((UInt8 *)GetPixBaseAddr(mm))[y * QTGetPixMapHandleRowBytes(mm) + x] = x < 10 ? 0 : x < 20 ? 0x80 : 0xff;
    ImageSequence other = 0;
    DecompressSequenceBegin(&other, d, out, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, anyCodec);
    err = SetDSequenceMatte(other, GetGWorldPixMap(matte), &r);
    paint(out, 0, 0, 32, 16, 0xffffffff);
    DecompressSequenceFrameS(other, *data, size, 0, NULL, NULL);
    b = at(out, 15, 8) & 255;
    printf(" matte %d %d %d %d", err, at(out, 4, 8) == 0xffffff, b >= 134 && b <= 137, at(out, 24, 8) == at(src, 24, 8));
    CDSequenceEnd(other);
    printf(" accuracy %d flags %d data proc %d time code %d\n", SetDSequenceAccuracy(ds, codecHighQuality), SetDSequenceFlags(ds, codecDSequenceSingleField, codecDSequenceSingleField),
           SetDSequenceDataProc(ds, NULL, 0), SetDSequenceTimeCode(ds, NULL, NULL));
    ICMFrameTimeRecord when = {0};
    when.recordSize = sizeof when;
    when.rate = fixed1;
    when.scale = 600;
    when.duration = 100;
    err = DecompressSequenceFrameWhen(ds, *data, size, 0, NULL, NULL, &when);
    printf("when %d invalidate %d", err, CDSequenceInvalidate(ds, mask));
    long hit = 99;
    Point p = {8, 8};
    err = HitTestDSequenceData(ds, *data, size, p, &hit, 0);
    printf(" hit %d", err);
    printf(" previous %d end %d %d again %d\n", SetCSequencePrev(cs, GetGWorldPixMap(out), &r), CDSequenceEnd(ds), CDSequenceEnd(cs), CDSequenceEnd(cs) != noErr);
    DisposeRgn(mask);
    DisposeHandle(data);
    DisposeHandle((Handle)d);
    SetGWorld(NULL, GetMainDevice());
    DisposeGWorld(matte);
    DisposeGWorld(src);
    DisposeGWorld(out);
}

static Handle flushed;

static pascal OSErr flush(Ptr data, long bytes, long refcon) { return PtrAndHand(data, flushed, bytes); }

static void single(void)
{
    GWorldPtr src = world(40, 30), out = world(40, 30);
    Rect r = {0, 0, 30, 40};
    for (int y = 0; y < 30; ++y) paint(src, 0, y, 40, y + 1, 0xff000000 | y * 0x080301);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    long most = 0;
    GetMaxCompressionSize(GetGWorldPixMap(src), &r, 24, codecNormalQuality, kRawCodecType, anyCodec, &most);
    Ptr data = NewPtr(most + 1024), room = NewPtr(codecMinimumDataSize);
    ICMFlushProcRecord fp = {(ICMFlushUPP)flush, 0};
    flushed = NewHandle(0);
    OSErr err = FCompressImage(GetGWorldPixMap(src), &r, 24, codecNormalQuality, kRawCodecType, anyCodec, NULL, 0, most, NULL, NULL, d, data);
    printf("compress %d size %ld depth %d", err, (*d)->dataSize, (*d)->depth);
    err = FCompressImage(GetGWorldPixMap(src), &r, 24, codecNormalQuality, kRawCodecType, anyCodec, NULL, 0, codecMinimumDataSize, &fp, NULL, d, room);
    printf(" through a procedure %d %ld\n", err, GetHandleSize(flushed));
    SetGWorld(out, NULL);
    err = FDecompressImage(data, d, GetGWorldPixMap(out), &r, NULL, srcCopy, NULL, NULL, NULL, codecNormalQuality, anyCodec, (*d)->dataSize, NULL, NULL);
    printf("decompress %d differ %d\n", err, differ(src, out, 40, 30));
    unsigned long time = 99;
    CodecQ s = codecNormalQuality, t = codecNormalQuality;
    err = GetCompressionTime(GetGWorldPixMap(src), &r, 24, kRawCodecType, anyCodec, &s, &t, &time);
    printf("compression time %d quality %lx %lx\n", err, (unsigned long)s, (unsigned long)t);
    CTabHandle grays = GetCTable(40), back = NULL;
    err = SetImageDescriptionCTable(d, grays);
    printf("set colour table %d clut %d", err, (*d)->clutID);
    err = GetImageDescriptionCTable(d, &back);
    printf(" get %d entries %d\n", err, back ? (*back)->ctSize : -1);
    Handle ext = NewHandleClear(4);
    AddImageDescriptionExtension(d, ext, 'abcd');
    AddImageDescriptionExtension(d, ext, 'efgh');
    AddImageDescriptionExtension(d, ext, 'abcd');
    long count = 0, kind = 0;
    CountImageDescriptionExtensionType(d, 'abcd', &count);
    printf("extensions abcd %ld", count);
    for (int k = 0; k < 4; ++k) {
        err = GetNextImageDescriptionExtensionType(d, &kind);
        printf(" %d %s", err, name(kind));
        if (!kind) break;
    }
    err = SetImageDescriptionCTable(d, NULL);
    printf(" no table %d clut %d", err, (*d)->clutID);
    CountImageDescriptionExtensionType(d, 'efgh', &count);
    printf(" efgh %ld\n", count);

    CodecNameSpecListPtr list = NULL;
    err = GetCodecNameList(&list, 0);
    int found = 0;
    for (int k = 0; list && k < list->count; ++k) found += list->list[k].cType == kJPEGCodecType || list->list[k].cType == kAnimationCodecType || list->list[k].cType == kRawCodecType;
    printf("codec names %d jpeg, animation and raw %d dispose %d\n", err, found >= 3, DisposeCodecNameList(list));
    static const OSType formats[] = {k1MonochromePixelFormat, k8IndexedPixelFormat, k8IndexedGrayPixelFormat, k16BE555PixelFormat, k16LE565PixelFormat, k24RGBPixelFormat,
                                     k32ARGBPixelFormat, k32BGRAPixelFormat, k2vuyPixelFormat, kYUVSPixelFormat, 'v210', 'y420', 'zzzz'};
    printf("pixel sizes");
    for (int k = 0; k < 13; ++k) printf(" %d", QTGetPixelSize(formats[k]));
    PixMapHandle pm = NewPixMap();
    err = QTSetPixMapHandleRowBytes(pm, 20000);
    printf("\nrow bytes %d %ld", err, QTGetPixMapHandleRowBytes(pm));
    err = QTSetPixMapPtrRowBytes(*pm, 128);
    printf(" %d %ld %x\n", err, QTGetPixMapPtrRowBytes(*pm), (*pm)->rowBytes & 0xffff);
    DisposePixMap(pm);

    OpenCPicParams op = {r, 72 << 16, 72 << 16, -2, 0, 0};
    PicHandle pic = OpenCPicture(&op);
    ClipRect(&r);
    CopyBits(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(out), &r, &r, srcCopy, NULL);
    ClosePicture();
    PicHandle small = (PicHandle)NewHandle(0);
    err = CompressPicture(pic, small, codecNormalQuality, kJPEGCodecType);
    printf("compressed picture %d smaller %d", err, GetHandleSize((Handle)small) < GetHandleSize((Handle)pic));
    paint(out, 0, 0, 40, 30, 0xffffffff);
    DrawPicture(small, &r);
    printf(" drawn %d", at(out, 5, 5) != 0xffffff);
    SetHandleSize((Handle)small, 0);
    err = FCompressPicture(pic, small, 32, NULL, codecNormalQuality, 0, 0, NULL, kAnimationCodecType, anyCodec);
    paint(out, 0, 0, 40, 30, 0xffffffff);
    DrawPicture(small, &r);
    printf(" with animation %d differ %d\n", err, differ(src, out, 40, 30));

    char dir[1024], path[1100];
    snprintf(dir, sizeof dir, "%s/s32-sequenceXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    mkdtemp(dir);
    FSRef folder;
    FSSpec at_folder, spec, spec2;
    FSCatalogInfo info;
    FSPathMakeRef((const UInt8 *)dir, &folder, NULL);
    FSGetCatalogInfo(&folder, kFSCatInfoNodeID | kFSCatInfoVolume, &info, NULL, &at_folder, NULL);
    FSMakeFSSpec(info.volume, info.nodeID, (ConstStr255Param)"\006a.pict", &spec);
    FSMakeFSSpec(info.volume, info.nodeID, (ConstStr255Param)"\006b.pict", &spec2);
    FSpCreate(&spec, 'ttxt', 'PICT', 0);
    FSpCreate(&spec2, 'ttxt', 'PICT', 0);
    short a = 0, c = 0;
    FSpOpenDF(&spec, fsRdWrPerm, &a);
    FSpOpenDF(&spec2, fsRdWrPerm, &c);
    long n = 512;
    char zero[512] = {0};
    FSWrite(a, &n, zero);
    n = GetHandleSize((Handle)pic);
    HLock((Handle)pic);
    FSWrite(a, &n, *pic);
    Rect frame = {0};
    OpenCPicParams head = {{0}};
    err = GetPictureFileHeader(a, &frame, &head);
    printf("file header %d %d,%d,%d,%d version %d resolution %lx", err, frame.top, frame.left, frame.bottom, frame.right, head.version, (long)head.hRes);
    paint(out, 0, 0, 40, 30, 0xffffffff);
    err = DrawPictureFile(a, &r, NULL);
    printf(" drawn %d %d", err, at(out, 5, 5) != 0xffffff);
    err = CompressPictureFile(a, c, codecNormalQuality, kJPEGCodecType);
    long eof = 0, first = 0;
    GetEOF(a, &first);
    GetEOF(c, &eof);
    printf(" compressed %d %d", err, eof > 512 && eof < first);
    SetEOF(c, 0);
    err = FCompressPictureFile(a, c, 32, NULL, codecNormalQuality, 0, 0, NULL, kAnimationCodecType, anyCodec);
    GetEOF(c, &eof);
    paint(out, 0, 0, 40, 30, 0xffffffff);
    OSErr e2 = DrawPictureFile(c, &r, NULL);
    printf(" with animation %d %d drawn %d %d\n", err, eof > 512, e2, at(out, 5, 5) != 0xffffff);
    PicHandle thumb = (PicHandle)NewHandle(0);
    err = MakeThumbnailFromPictureFile(a, 32, thumb, NULL);
    Rect tr;
    QDGetPictureBounds(thumb, &tr);
    printf("thumbnail %d %dx%d", err, tr.right - tr.left, tr.bottom - tr.top);
    RgnHandle trim = NewRgn();
    SetRectRgn(trim, 0, 0, 40, 15);
    paint(out, 0, 0, 40, 30, 0xffffffff);
    err = DrawTrimmedPictureFile(a, &r, trim, 0, NULL);
    printf(" trimmed %d %d %d\n", err, at(out, 5, 5) != 0xffffff, at(out, 5, 25) == 0xffffff);
    FSClose(a);
    FSClose(c);
    snprintf(path, sizeof path, "%s/a.pict", dir);
    unlink(path);
    snprintf(path, sizeof path, "%s/b.pict", dir);
    unlink(path);
    rmdir(dir);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    sequence(kAnimationCodecType, 24);
    sequence(kAnimationCodecType, 32);
    single();
    return 0;
}
