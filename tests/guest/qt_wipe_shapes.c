// sdk: 10.6
// The shapes of the SMPTE wipes: which picture shows where, a quarter and a half of the way through each.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

enum { W = 64, H = 48 };
static GWorldPtr first, second, out;

static GWorldPtr filled(unsigned short r, unsigned short g, unsigned short b)
{
    Rect box = {0, 0, H, W};
    GWorldPtr w = NULL;
    QTNewGWorld(&w, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    SetGWorld(w, NULL);
    RGBColor c = {r, g, b};
    RGBForeColor(&c);
    PaintRect(&box);
    c.red = c.green = c.blue = 0;
    RGBForeColor(&c);
    SetGWorld(port, device);
    return w;
}

static unsigned pixel(int x, int y)
{
    PixMapHandle p = GetGWorldPixMap(out);
    return EndianU32_BtoN(*(UInt32 *)(void *)(GetPixBaseAddr(p) + y * QTGetPixMapHandleRowBytes(p) + 4 * x)) & 0xffffff;
}

static QTAtomContainer parameters(OSType type, int sources, long wipe)
{
    QTAtomContainer c = NULL;
    QTNewAtomContainer(&c);
    OSType t = EndianU32_NtoB(type);
    QTInsertChild(c, kParentAtomIsContainer, kParameterWhatName, kParameterWhatID, 0, sizeof t, &t, NULL);
    for (int k = 0; k < sources; ++k) {
        t = EndianU32_NtoB(k ? 'srcB' : 'srcA');
        QTInsertChild(c, kParentAtomIsContainer, k ? kEffectSourceName + 0 : kEffectSourceName, k + 1, 0, sizeof t, &t, NULL);
    }
    if (type != 'fire') {
        QTAtom tween = 0;
        long v = EndianS32_NtoB(kTweenTypeFixed);
        QTInsertChild(c, kParentAtomIsContainer, 'pcnt', 1, 0, 0, NULL, &tween);
        QTInsertChild(c, tween, kTweenType, 1, 0, sizeof v, &v, NULL);
        Fixed ends[2] = {0, EndianS32_NtoB(fixed1)};
        QTInsertChild(c, tween, kTweenData, 1, 0, sizeof ends, ends, NULL);
    }
    if (type == kWipeTransitionType || type == kIrisTransitionType || type == kRadialTransitionType || type == kMatrixTransitionType) {
        wipe = EndianS32_NtoB(wipe);
        QTInsertChild(c, kParentAtomIsContainer, 'wpID', 1, 0, sizeof wipe, &wipe, NULL);
    }
    return c;
}

static void source(ImageSequence seq, GWorldPtr world, OSType name)
{
    ImageDescriptionHandle d = NULL;
    ImageSequenceDataSource src = 0;
    PixMapHandle p = GetGWorldPixMap(world);
    MakeImageDescriptionForPixMap(p, &d);
    CDSequenceNewDataSource(seq, &src, name, 1, (Handle)d, NULL, 0);
    CDSequenceSetSourceData(src, GetPixBaseAddr(p), QTGetPixMapHandleRowBytes(p) * H);
}

static void run(OSType type, long wipe)
{
    ImageDescriptionHandle d = NULL;
    if (MakeImageDescriptionForEffect(type, &d) || !d) return;
    (*d)->width = W;
    (*d)->height = H;
    QTAtomContainer params = parameters(type, 2, wipe);
    HLock(params);
    ImageSequence seq = 0;
    Rect box = {0, 0, H, W};
    MatrixRecord m;
    SetIdentityMatrix(&m);
    long err = DecompressSequenceBeginS(&seq, d, *params, GetHandleSize(params), out, NULL, &box, &m, srcCopy, NULL, 0, codecNormalQuality, NULL);
    source(seq, first, 'srcA');
    source(seq, second, 'srcB');
    TimeBase tb = NewTimeBase();
    SetTimeBaseRate(tb, 0);
    CDSequenceSetTimeBase(seq, tb);
    printf("%ld:", wipe);
    if (err) printf(" begin %ld", err);
    for (int k = 1; k <= 2 && !err; ++k) {
        SetTimeBaseValue(tb, k * 100, 400);
        ICMFrameTimeRecord t;
        memset(&t, 0, sizeof t);
        t.recordSize = sizeof t;
        t.value.lo = k * 100;
        t.scale = 400;
        t.duration = 400;
        t.flags = icmFrameTimeHasVirtualStartTimeAndDuration;
        t.virtualDuration = 400;
        err = DecompressSequenceFrameWhen(seq, *params, GetHandleSize(params), 0, NULL, NULL, &t);
        printf(" ");
        if (err) printf("%ld", err);
        for (int y = 0; y < 6 && !err; ++y) {
            int row = 0;
            for (int x = 0; x < 8; ++x) row = row << 1 | ((pixel(8 * x + 3, 8 * y + 4) & 0xff) > 127);
            printf("%02x", row);
        }
    }
    printf("\n");
    CDSequenceEnd(seq);
    DisposeTimeBase(tb);
    DisposeHandle((Handle)d);
    QTDisposeAtomContainer(params);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    first = filled(0xffff, 0, 0);
    second = filled(0, 0, 0xffff);
    out = filled(0, 0xffff, 0);
    static const short shapes[] = {1, 2, 3, 4, 5, 6, 7, 8, 21, 22, 23, 24, 25, 26, 41, 42, 43, 44, 45, 46, 47, 61, 62, 63, 64, 65, 66, 67, 68, 71,
                                   101, 102, 103, 105, 120, 201, 202, 203, 204, 212, 214, 221, 222, 223, 225, 227, 230, 301, 302, 318, 349};
    static const OSType types[] = {kWipeTransitionType, kIrisTransitionType, kRadialTransitionType, kMatrixTransitionType};
    for (unsigned k = 0; k < sizeof shapes / sizeof shapes[0]; ++k) run(types[shapes[k] / 100], shapes[k]);
    return 0;
}
