// sdk: 10.6
// Descriptions of pixel maps whose rows are longer than their pixels: their row bytes, and drawing them back.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static void run(OSType format, int bytes, int width, int row)
{
    enum { H = 6 };
    static UInt8 pixels[H * 256];
    Rect box = {0, 0, H, width};
    GWorldPtr world = NULL, out = NULL;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < row; ++x) pixels[y * row + x] = x < width * bytes ? (UInt8)(16 * y + x / bytes) : 0xee;
    printf("%.4s %d in %d: %d", (char *)&(OSType){EndianU32_NtoB(format)}, width, row, QTNewGWorldFromPtr(&world, format, &box, NULL, NULL, 0, pixels, row));
    if (!world) {
        printf("\n");
        return;
    }
    PixMapHandle p = GetGWorldPixMap(world);
    ImageDescriptionHandle d = NULL;
    printf(" description %d", MakeImageDescriptionForPixMap(p, &d));
    printf(" '%.4s' %dx%d depth %d data %ld size %ld", (char *)&(OSType){EndianU32_NtoB((**d).cType)}, (**d).width, (**d).height, (**d).depth, (**d).dataSize, GetHandleSize((Handle)d));
    SInt32 told = -1;
    ByteCount used = 0;
    printf(" row bytes %ld", (long)ICMImageDescriptionGetProperty(d, kQTPropertyClass_ImageDescription, kICMImageDescriptionPropertyID_RowBytes, sizeof told, &told, &used));
    printf(" %ld", told);
    printf("\n");
    QTNewGWorld(&out, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    PixMapHandle to = GetGWorldPixMap(out);
    ImageSequence seq = 0;
    printf("  begin %d", DecompressSequenceBeginS(&seq, d, (Ptr)pixels, H * row, out, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, NULL));
    printf(" drawn %d", DecompressSequenceFrameS(seq, (Ptr)pixels, H * row, 0, NULL, NULL));
    CDSequenceEnd(seq);
    for (int y = 0; y < H; y += 5) printf(" %06lx", EndianU32_BtoN(((UInt32 *)(void *)(GetPixBaseAddr(to) + y * QTGetPixMapHandleRowBytes(to)))[1]) & 0xffffff);
    printf("\n");
    DisposeGWorld(out);
    DisposeGWorld(world);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    run(k32ARGBPixelFormat, 4, 16, 64);
    run(k32ARGBPixelFormat, 4, 16, 80);
    run(k32ARGBPixelFormat, 4, 15, 80);
    run(k24RGBPixelFormat, 3, 16, 64);
    run(k32BGRAPixelFormat, 4, 16, 96);
    run(k16BE555PixelFormat, 2, 16, 48);
    return 0;
}
