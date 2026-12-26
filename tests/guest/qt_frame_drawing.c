// sdk: 10.6
// How pictures, sequences and movies reach the pixels of a graphics world: the way they are enlarged, the graphics modes
// (blending, transparent colours and alpha), and what a movie leaves alone. Expected results are those of
// Mac OS X 10.7.5.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static const RGBColor quarter = {0x4000, 0x8000, 0xc000}, white = {0xffff, 0xffff, 0xffff}, red = {0xffff, 0, 0};

static GWorldPtr new_world(int width, int height)
{
    Rect r = {0, 0, height, width};
    GWorldPtr world = NULL;
    QTNewGWorld(&world, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(world));
    return world;
}

static UInt32 *pixel(GWorldPtr world, int x, int y)
{
    PixMapHandle map = GetGWorldPixMap(world);
    return (UInt32 *)(GetPixBaseAddr(map) + y * GetPixRowBytes(map) + 4 * x);
}

static void fill(GWorldPtr world, UInt32 colour)
{
    Rect r;
    GetPortBounds(world, &r);
    for (int y = 0; y < r.bottom; ++y)
        for (int x = 0; x < r.right; ++x) *pixel(world, x, y) = CFSwapInt32HostToBig(colour);
}

static ImageDescriptionHandle raw_description(int width, int height)
{
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = kRawCodecType;
    (*d)->width = width;
    (*d)->height = height;
    (*d)->hRes = (*d)->vRes = 72 << 16;
    (*d)->frameCount = 1;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    return d;
}

static Movie movie_of(const void *frame, int width, int height, int tracks, int apart, long mode, const RGBColor *colour)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    for (int k = 0; k < tracks; ++k) {
        Track track = NewMovieTrack(movie, FixRatio(width, 1), FixRatio(height, 1), kNoVolume);
        MatrixRecord m;
        SetIdentityMatrix(&m);
        TranslateMatrix(&m, FixRatio(k * apart, 1), 0);
        SetTrackMatrix(track, &m);
        Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
        Handle data = NULL;
        PtrToHand(frame, &data, width * height * 4);
        BeginMediaEdits(media);
        AddMediaSample(media, data, 0, width * height * 4, 600, (SampleDescriptionHandle)raw_description(width, height), 1, 0,
                       NULL);
        EndMediaEdits(media);
        InsertMediaIntoTrack(track, 0, 0, k ? 300 : 600, fixed1);
        if (mode >= 0) MediaSetGraphicsMode(GetMediaHandler(media), mode, colour);
    }
    return movie;
}

static void play(Movie movie, GWorldPtr world, long time)
{
    SetMovieGWorld(movie, world, NULL);
    SetMovieTimeValue(movie, time);
    UpdateMovie(movie);
    MoviesTask(movie, 0);
}

static GraphicsImportComponent importer_of(GWorldPtr world)
{
    GraphicsExportComponent out = NULL;
    GraphicsImportComponent in = NULL;
    Handle png = NewHandle(0), ref = NULL;
    OpenADefaultComponent(GraphicsExporterComponentType, kQTFileTypePNG, &out);
    GraphicsExportSetInputPixmap(out, GetGWorldPixMap(world));
    GraphicsExportSetDepth(out, 32);
    GraphicsExportSetOutputHandle(out, png);
    GraphicsExportDoExport(out, NULL);
    CloseComponent(out);
    PtrToHand(&png, &ref, sizeof(png));
    PtrAndHand("\5a.png", ref, 6);
    GetGraphicsImporterForDataRef(ref, HandleDataHandlerSubType, &in);
    return in;
}

static void lines(const char *label, GWorldPtr world)
{
    printf("  %s:", label);
    for (int x = 0; x < 16; ++x) printf(" %lu", CFSwapInt32BigToHost(*pixel(world, x, 8)) >> 16 & 255);
    printf(", down");
    for (int y = 0; y < 12; ++y) printf(" %lu", CFSwapInt32BigToHost(*pixel(world, 0, y)) >> 8 & 255);
    printf("\n");
}

static void enlarging(void)
{
    enum { W = 32, H = 24 };
    static const int sizes[][2] = {{64, 48}, {48, 36}, {64, 36}, {96, 72}, {32, 24}};
    static unsigned char frame[W * H * 4];
    for (int k = 0; k < W * H; ++k) {
        unsigned char p[4] = {255, (unsigned char)(k % W % 4 * 60), (unsigned char)(k / W % 4 * 60), 200};
        memcpy(frame + 4 * k, p, 4);
    }
    GWorldPtr source = new_world(W, H), world = new_world(96, 72);
    for (int y = 0; y < H; ++y) memcpy(pixel(source, 0, y), frame + y * W * 4, W * 4);
    GraphicsImportComponent importer = importer_of(source);
    CodecQ quality = 0;
    long mode = 0;
    RGBColor colour;
    GraphicsImportGetQuality(importer, &quality);
    GraphicsImportGetGraphicsMode(importer, &mode, &colour);
    printf("importer: quality %lx mode %ld colour %x\n", (long)quality, mode, colour.red);
    SetGWorld(world, NULL);
    GraphicsImportSetGWorld(importer, world, NULL);
    for (int k = 0; k < 5; ++k) {
        Rect from = {0, 0, H, W}, to = {0, 0, sizes[k][1], sizes[k][0]};
        MatrixRecord m;
        RectMatrix(&m, &from, &to);
        printf("to %d x %d\n", to.right, to.bottom);
        fill(world, 0);
        DecompressImage((Ptr)frame, raw_description(W, H), GetGWorldPixMap(world), &from, &to, srcCopy, NULL);
        lines("image", world);
        fill(world, 0);
        FDecompressImage((Ptr)frame, raw_description(W, H), GetGWorldPixMap(world), &from, &m, srcCopy, NULL, NULL, NULL,
                         codecHighQuality, anyCodec, 0, NULL, NULL);
        lines("image, high quality", world);
        for (int high = 0; high < 2; ++high) {
            ImageSequence id = 0;
            CodecFlags out = 0;
            DecompressSequenceBegin(&id, raw_description(W, H), world, NULL, NULL, &m, srcCopy, NULL, 0,
                                    high ? codecHighQuality : codecNormalQuality, anyCodec);
            fill(world, 0);
            DecompressSequenceFrameS(id, (Ptr)frame, sizeof(frame), 0, &out, NULL);
            lines(high ? "sequence, high quality" : "sequence", world);
            CDSequenceEnd(id);
        }
        Movie movie = movie_of(frame, W, H, 1, 0, -1, NULL);
        SetMovieBox(movie, &to);
        fill(world, 0);
        play(movie, world, 0);
        lines("movie", world);
        DisposeMovie(movie);
        GraphicsImportSetBoundsRect(importer, &to);
        fill(world, 0);
        GraphicsImportDraw(importer);
        lines("importer", world);
    }
    CloseComponent(importer);
}

static void row(const char *label, long mode, GWorldPtr world)
{
    printf("  %s %ld:", label, mode);
    for (int x = 0; x < 8; ++x) printf(" %06lx", CFSwapInt32BigToHost(*pixel(world, x, 2)) & 0xffffff);
    printf("\n");
}

static void modes(void)
{
    enum { W = 8, H = 8 };
    static const long every[] = {srcCopy, srcOr, srcXor, srcBic, blend, addPin, addOver, subPin, transparent, adMax, subOver,
                                 adMin, ditherCopy, graphicsModeStraightAlpha, graphicsModePreBlackAlpha,
                                 graphicsModeComposition, graphicsModeStraightAlphaBlend};
    static const UInt32 straight[W] = {0xffc86432, 0x80c86432, 0x40c86432, 0x00c86432, 0xffffffff, 0x80000000, 0x404080c0,
                                       0x00ff0000};
    static const UInt32 premultiplied[W] = {0xffc86432, 0x80643219, 0x4032190c, 0, 0xffffffff, 0x80000000, 0x40102030, 0};
    UInt32 frame[W * H];
    GWorldPtr source = new_world(W, H), world = new_world(W, H);
    for (int k = 0; k < W * H; ++k) *pixel(source, k % W, k / W) = CFSwapInt32HostToBig(straight[k % W]);
    GraphicsImportComponent importer = importer_of(source);
    SetGWorld(world, NULL);
    GraphicsImportSetGWorld(importer, world, NULL);
    for (unsigned k = 0; k < sizeof(every) / sizeof(every[0]); ++k) {
        const UInt32 *colours = every[k] == graphicsModePreBlackAlpha ? premultiplied : straight;
        for (int i = 0; i < W * H; ++i) frame[i] = CFSwapInt32HostToBig(colours[i % W]);
        ImageSequence id = 0;
        CodecFlags out = 0;
        DecompressSequenceBegin(&id, raw_description(W, H), world, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality,
                                anyCodec);
        int err = SetDSequenceTransferMode(id, every[k], &quarter);
        fill(world, 0xff204060);
        DecompressSequenceFrameS(id, (Ptr)frame, sizeof(frame), 0, &out, NULL);
        CDSequenceEnd(id);
        row(err ? "sequence failed" : "sequence", every[k], world);
        if (colours == premultiplied) continue;
        GraphicsImportSetGraphicsMode(importer, every[k], &quarter);
        fill(world, 0xff204060);
        GraphicsImportDraw(importer);
        row("importer", every[k], world);
    }
    CloseComponent(importer);
    for (int i = 0; i < W * H; ++i) frame[i] = CFSwapInt32HostToBig(straight[i % W]);
    Rect r = {0, 0, H, W};
    for (int k = 0; k < 6; ++k) {
        long mode = k % 3 == 0 ? blend : k % 3 == 1 ? transparent : graphicsModeStraightAlphaBlend;
        if (k == 3) {
            OpColor(&quarter);
            RGBBackColor(&red);
        }
        fill(world, 0xff204060);
        DecompressImage((Ptr)frame, raw_description(W, H), GetGWorldPixMap(world), &r, &r, mode, NULL);
        row(k < 3 ? "image" : "image with the port's colours", mode, world);
    }
    for (unsigned k = 0; k < sizeof(every) / sizeof(every[0]); ++k) {
        if (every[k] != ditherCopy && every[k] != blend && every[k] != transparent && every[k] < graphicsModeStraightAlpha)
            continue;
        if (every[k] == graphicsModePreBlackAlpha) continue;
        Movie movie = movie_of(frame, W, H, 1, 0, every[k], &quarter), reopened = NULL;
        fill(world, 0xff204060);
        play(movie, world, 0);
        row("movie over red", every[k], world);
        Handle saved = NewHandle(0);
        PutMovieIntoHandle(movie, saved);
        NewMovieFromHandle(&reopened, saved, newMovieActive, NULL);
        long mode = 0;
        RGBColor colour = {0};
        int err = MediaGetGraphicsMode(GetMediaHandler(GetTrackMedia(GetMovieIndTrack(reopened, 1))), &mode, &colour);
        printf("    reopened: %d mode %ld colour %x %x %x\n", err, mode, colour.red, colour.green, colour.blue);
        DisposeMovie(reopened);
        DisposeMovie(movie);
    }
}

static void gaps(void)
{
    enum { W = 8, H = 8 };
    UInt32 frame[W * H];
    for (int k = 0; k < W * H; ++k) frame[k] = CFSwapInt32HostToBig(0xffc86432);
    GWorldPtr world = new_world(20, H);
    SetGWorld(world, NULL);
    for (int k = 0; k < 2; ++k) {
        RGBBackColor(k ? &red : &white);
        Movie movie = movie_of(frame, W, H, 2, 12, -1, NULL);
        for (int late = 0; late < 2; ++late) {
            if (!late) fill(world, 0xff204060);
            play(movie, world, late ? 400 : 0);
            printf("  %s:", late ? "after the second track" : "both tracks");
            for (int x = 1; x < 20; x += 3) printf(" %06lx", CFSwapInt32BigToHost(*pixel(world, x, 2)) & 0xffffff);
            printf("\n");
        }
        DisposeMovie(movie);
    }
}

static void handlers(void)
{
    static const OSType types[] = {VideoMediaType, SoundMediaType, TextMediaType, SpriteMediaType};
    Movie movie = NewMovie(newMovieActive);
    for (int k = 0; k < 4; ++k) {
        Media media = NewTrackMedia(NewMovieTrack(movie, 0, 0, 0), types[k], 600, NULL, 0);
        long mode = 77;
        RGBColor colour = {1, 2, 3};
        MediaHandler handler = GetMediaHandler(media);
        ClearMovieChanged(movie);
        printf("  media %d: get %lx", k, (long)MediaGetGraphicsMode(handler, &mode, &colour));
        printf(" mode %ld colour %x", mode, colour.red);
        printf(" set %lx", (long)MediaSetGraphicsMode(handler, blend, NULL));
        MediaGetGraphicsMode(handler, &mode, &colour);
        printf(" now %ld colour %x changed %d\n", mode, colour.red, HasMovieChanged(movie));
    }
}

int main(void)
{
    EnterMovies();
    enlarging();
    printf("modes\n");
    modes();
    printf("gaps\n");
    gaps();
    printf("handlers\n");
    handlers();
    return 0;
}
