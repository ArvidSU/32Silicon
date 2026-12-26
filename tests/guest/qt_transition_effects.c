// sdk: 10.6
// The dissolve, wipe and fire effects run on two pictures through a decompression sequence, as programs did for transitions.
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
    printf("  source %ld", (long)CDSequenceNewDataSource(seq, &src, name, 1, (Handle)d, NULL, 0));
    printf(" data %ld\n", (long)CDSequenceSetSourceData(src, GetPixBaseAddr(p), QTGetPixMapHandleRowBytes(p) * H));
}

static void run(const char *what, OSType type, int sources, long wipe)
{
    Component codec = 0;
    ImageDescriptionHandle d = NULL;
    printf("%s: found %ld", what, (long)FindCodec(type, anyCodec, NULL, &codec));
    printf(" %d", codec != 0);
    printf(" description %ld", (long)MakeImageDescriptionForEffect(type, &d));
    if (!d) return;
    printf(" size %d", (*d)->width);
    (*d)->width = W;
    (*d)->height = H;
    printf(" vendor %d depth %d\n", (*d)->vendor != 0, (*d)->depth);
    QTAtomContainer params = parameters(type, sources, wipe);
    HLock(params);
    ImageSequence seq = 0;
    Rect box = {0, 0, H, W};
    MatrixRecord m;
    SetIdentityMatrix(&m);
    printf("  begin %ld\n", (long)DecompressSequenceBeginS(&seq, d, *params, GetHandleSize(params), out, NULL, &box, &m, ditherCopy, NULL, 0, codecNormalQuality, NULL));
    if (sources > 0) source(seq, first, 'srcA');
    if (sources > 1) source(seq, second, 'srcB');
    TimeBase tb = NewTimeBase();
    SetTimeBaseRate(tb, 0);
    printf("  time base %ld\n", (long)CDSequenceSetTimeBase(seq, tb));
    for (int k = 0; k <= 4; ++k) {
        SetTimeBaseValue(tb, k * 100, 400);
        ICMFrameTimeRecord t;
        memset(&t, 0, sizeof t);
        t.recordSize = sizeof t;
        t.value.lo = k * 100;
        t.scale = 400;
        t.duration = 400;
        t.rate = 0;
        t.flags = icmFrameTimeHasVirtualStartTimeAndDuration;
        t.virtualStartTime.lo = 0;
        t.virtualDuration = 400;
        long err = DecompressSequenceFrameWhen(seq, *params, GetHandleSize(params), 0, NULL, NULL, &t);
        if (type == 'fire') {
            int lit = 0;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) lit += pixel(x, y) != 0;
            printf("  frame %d: %ld burning %d\n", k, err, lit > 0);
            continue;
        }
        printf("  frame %d: %ld %06x %06x %06x %06x %06x\n", k, err, pixel(2, 2), pixel(20, 24), pixel(32, 24), pixel(44, 24), pixel(61, 45));
    }
    if (type != 'fire') printf("  without a time %ld", (long)DecompressSequenceFrameS(seq, *params, GetHandleSize(params), 0, NULL, NULL));
    if (type != 'fire') printf(" %06x %06x\n", pixel(2, 2), pixel(61, 45));
    printf("  end %ld\n", (long)CDSequenceEnd(seq));
    DisposeTimeBase(tb);
    QTDisposeAtomContainer(params);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    first = filled(0xffff, 0, 0);
    second = filled(0, 0, 0xffff);
    out = filled(0, 0, 0);
    run("dissolve", kCrossFadeTransitionType, 2, 0);
    run("wipe right", kWipeTransitionType, 2, 1);
    run("wipe down", kWipeTransitionType, 2, 2);
    run("wipe from a corner", kWipeTransitionType, 2, 3);
    run("barn doors", kWipeTransitionType, 2, 21);
    run("diagonal", kWipeTransitionType, 2, 41);
    run("box in a corner", kWipeTransitionType, 2, 5);
    run("level barn doors", kWipeTransitionType, 2, 22);
    run("iris", kIrisTransitionType, 2, 101);
    run("diamond", kIrisTransitionType, 2, 102);
    run("clock", kRadialTransitionType, 2, 201);
    run("rows", kMatrixTransitionType, 2, 301);
    run("four corners", kWipeTransitionType, 2, 7);
    run("box from the top", kWipeTransitionType, 2, 23);
    run("bow tie", kWipeTransitionType, 2, 43);
    run("circle", kIrisTransitionType, 2, 119);
    run("four clocks", kRadialTransitionType, 2, 207);
    run("columns", kMatrixTransitionType, 2, 302);
    run("no such wipe", kWipeTransitionType, 2, 999);
    run("fire", 'fire', 0, 0);
    QTAtomContainer list = NULL;
    printf("effects list %ld\n", (long)QTGetEffectsList(&list, -1, -1, 0));
    static const OSType wanted[] = {kCrossFadeTransitionType, kWipeTransitionType, kIrisTransitionType, kRadialTransitionType, kMatrixTransitionType, 'fire'};
    int count = QTCountChildrenOfType(list, kParentAtomIsContainer, kEffectTypeAtom);
    for (int w = 0; w < 6; ++w) {
        for (int k = 1; k <= count; ++k) {
            OSType t = 0;
            char name[64] = {0};
            long size = 0;
            QTCopyAtomDataToPtr(list, QTFindChildByIndex(list, kParentAtomIsContainer, kEffectTypeAtom, k, NULL), true, sizeof t, &t, &size);
            if (EndianU32_BtoN(t) != wanted[w]) continue;
            QTCopyAtomDataToPtr(list, QTFindChildByIndex(list, kParentAtomIsContainer, kEffectNameAtom, k, NULL), true, sizeof name - 1, name, &size);
            printf("  %d: '%.*s'\n", w, (int)size, name);
        }
    }
    return 0;
}
