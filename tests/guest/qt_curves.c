// sdk: 10.6
// The curve codec's calls for paths and vector streams: making paths, their points, lengths and nearest points.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static ComponentInstance ci;

static double real(Fixed f) { return f / 65536.0; }

static void dump(const char *what, Handle path)
{
    printf("%s: %ld bytes", what, (long)GetHandleSize(path));
    const UInt32 *p = (const UInt32 *)(void *)*path;
    for (int k = 0; k < GetHandleSize(path) / 4 && k < 32; ++k) printf(" %lx", EndianU32_BtoN(p[k]));
    printf("\n");
}

static void add(Handle path, int contour, int index, double x, double y, Boolean on)
{
    gxPoint p = {(Fixed)(x * 65536), (Fixed)(y * 65536)};
    printf("insert %d %d: %ld\n", contour, index, (long)CurveInsertPointIntoPath(ci, &p, path, contour, index, on));
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    ci = OpenDefaultComponent(decompressorComponentType, kVectorCodecType);
    printf("open %d\n", ci != NULL);
    if (!ci) return 0;
    Handle path = NULL;
    printf("new path %ld\n", (long)CurveNewPath(ci, &path));
    if (!path) return 0;
    dump("empty", path);
    add(path, 0, 0, 0, 0, true);
    add(path, 0, 1, 30, 0, true);
    add(path, 0, 2, 30, 40, true);
    dump("three points", path);
    HLock(path);
    gxPaths *g = (gxPaths *)*path;
    unsigned long count = 99;
    printf("count %ld", (long)CurveCountPointsInPath(ci, g, 0, &count));
    printf(" %lu\n", count);
    gxPoint p = {0, 0};
    Boolean on = 9;
    printf("point 1 %ld", (long)CurveGetPathPoint(ci, g, 0, 1, &p, &on));
    printf(" %.2f %.2f on %d\n", real(p.x), real(p.y), on);
    wide length = {0};
    printf("length %ld", (long)CurveGetLength(ci, g, 0, &length));
    printf(" %.2f\n", ((long long)length.hi << 32 | length.lo) / 65536.0);
    for (int k = 0; k <= 4; ++k) {
        FixedPoint at = {0, 0}, along = {0, 0};
        printf("at %d: %ld", 30 * k, (long)CurveLengthToPoint(ci, g, 0, (Fixed)(30 * k) << 16, &at, &along));
        printf(" %.2f %.2f tangent %.2f %.2f\n", real(at.x), real(at.y), real(along.x), real(along.y));
    }
    FixedPoint near = {28 << 16, 20 << 16};
    Fixed far = 0;
    printf("length to point %ld", (long)CurvePathPointToLength(ci, g, 0, 120 << 16, &near, &far));
    printf(" %.1f\n", real(far));
    p.x = 60 << 16;
    p.y = 0;
    printf("set point %ld", (long)CurveSetPathPoint(ci, g, 0, 1, &p, true));
    CurveGetPathPoint(ci, g, 0, 1, &p, &on);
    printf(" %.2f %.2f\n", real(p.x), real(p.y));
    CurveGetLength(ci, g, 0, &length);
    printf("length then %.2f\n", ((long long)length.hi << 32 | length.lo) / 65536.0);
    HUnlock(path);
    Handle bent = NULL;
    CurveNewPath(ci, &bent);
    add(bent, 0, 0, 0, 0, true);
    add(bent, 0, 1, 50, 100, false);
    add(bent, 0, 2, 100, 0, true);
    dump("bent", bent);
    HLock(bent);
    g = (gxPaths *)*bent;
    CurveGetLength(ci, g, 0, &length);
    printf("bent length %.0f\n", ((long long)length.hi << 32 | length.lo) / 65536.0);
    FixedPoint at = {0, 0}, along = {0, 0};
    printf("half way %ld", (long)CurveLengthToPoint(ci, g, 0, (Fixed)(((long long)length.hi << 32 | length.lo) / 2), &at, &along));
    printf(" %.0f %.0f tangent %.1f %.1f\n", real(at.x), real(at.y), real(along.x), real(along.y));
    HUnlock(bent);

    Handle stream = NULL;
    printf("stream %ld\n", (long)CurveCreateVectorStream(ci, &stream));
    if (stream) {
        dump("stream", stream);
        printf("path atom %ld\n", (long)CurveAddPathAtomToVectorStream(ci, path, stream));
        ARGBColor blue = {0xffff, 0, 0, 0xffff};
        for (int k = 0; k < 4; ++k) ((UInt16 *)&blue)[k] = EndianU16_NtoB(((UInt16 *)&blue)[k]);
        printf("colour atom %ld\n", (long)CurveAddAtomToVectorStream(ci, kCurveARGBColorAtom, sizeof blue, &blue, stream));
        long filled = EndianU32_NtoB(4);
        printf("fill atom %ld\n", (long)CurveAddAtomToVectorStream(ci, kCurveFillTypeAtom, sizeof filled, &filled, stream));
        Fixed pen = EndianU32_NtoB(3 << 16);
        printf("pen atom %ld\n", (long)CurveAddAtomToVectorStream(ci, kCurvePenThicknessAtom, sizeof pen, &pen, stream));
        printf("end %ld\n", (long)CurveAddZeroAtomToVectorStream(ci, stream));
        dump("full stream", stream);
        HLock(stream);
        long size = -1;
        Ptr data = NULL;
        printf("find pen %ld", (long)CurveGetAtomDataFromVectorStream(ci, stream, kCurvePenThicknessAtom, &size, &data));
        printf(" %ld %lx\n", size, data ? EndianU32_BtoN(*(UInt32 *)(void *)data) : 0);
        HUnlock(stream);
        ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
        (**d).idSize = sizeof(ImageDescription);
        (**d).cType = kVectorCodecType;
        (**d).width = 80;
        (**d).height = 60;
        (**d).hRes = (**d).vRes = 72 << 16;
        (**d).frameCount = 1;
        (**d).depth = 32;
        (**d).clutID = -1;
        (**d).dataSize = GetHandleSize(stream);
        Rect box = {0, 0, 60, 80};
        GWorldPtr world;
        QTNewGWorld(&world, k32ARGBPixelFormat, &box, NULL, NULL, 0);
        CGrafPtr port;
        GDHandle device;
        GetGWorld(&port, &device);
        SetGWorld(world, NULL);
        EraseRect(&box);
        SetGWorld(port, device);
        HLock(stream);
        PixMapHandle pm = GetGWorldPixMap(world);
        printf("draw %d", DecompressImage(*stream, d, pm, &box, &box, srcCopy, NULL));
        UInt32 *row = (UInt32 *)(void *)(GetPixBaseAddr(pm) + 10 * QTGetPixMapHandleRowBytes(pm));
        int inked = 0;
        for (int x = 0; x < 80; ++x) inked += (EndianU32_BtoN(row[x]) & 0xffffff) != 0xffffff;
        printf(" ink across row 10: %s\n", inked > 25 ? "filled" : inked ? "a line" : "none");
        fprintf(stderr, "inked %d first %08lx\n", inked, EndianU32_BtoN(row[30]));
    }
    CloseComponent(ci);
    return 0;
}
