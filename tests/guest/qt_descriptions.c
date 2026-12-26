// sdk: 10.6
// Small pieces around images: a pixel map's gamma and row bytes, scaling a matrix, the matrix of a decompression
// sequence, the properties of an image description and a data reference made from an FSRef. Expected results are those
// of Mac OS X 10.7.5.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static const char *code(OSType t)
{
    static char text[4][5];
    static int turn;
    char *s = text[turn++ & 3];
    for (int k = 0; k < 4; ++k) s[k] = (char)(t >> (24 - 8 * k));
    return s;
}

static void pixel_maps(void)
{
    static const OSType formats[] = {k32ARGBPixelFormat, k32BGRAPixelFormat, k24RGBPixelFormat, k16BE555PixelFormat};
    static const Fixed levels[] = {0x1cccc, 0x23333, 0x10000, 0};
    Rect r = {0, 0, 5, 16};
    for (int k = 0; k < 4; ++k) {
        GWorldPtr world = NULL;
        int err = QTNewGWorld(&world, formats[k], &r, NULL, NULL, 0);
        PixMapHandle map = GetGWorldPixMap(world);
        printf("%s %d: gamma %lx wanted %lx, row bytes fit %d\n", k ? code(formats[k]) : "ARGB", err,
               (long)QTGetPixMapHandleGammaLevel(map), (long)QTGetPixMapHandleRequestedGammaLevel(map),
               QTGetPixMapHandleRowBytes(map) == GetPixRowBytes(map) && QTGetPixMapPtrRowBytes(*map) == GetPixRowBytes(map));
        for (int i = 0; i < 4; ++i) {
            printf("  set %lx: %d", (long)levels[i], (int)QTSetPixMapHandleGammaLevel(map, levels[i]));
            printf(" %d", (int)QTSetPixMapHandleRequestedGammaLevel(map, levels[3 - i]));
            printf(" gives %lx wanted %lx\n", (long)QTGetPixMapHandleGammaLevel(map),
                   (long)QTGetPixMapHandleRequestedGammaLevel(map));
        }
        DisposeGWorld(world);
    }
}

static void show(const char *label, const MatrixRecord *m)
{
    printf("%s:", label);
    for (int k = 0; k < 9; ++k) printf(" %lx", (long)m->matrix[k / 3][k % 3]);
    printf(" type %d\n", GetMatrixType(m));
}

static void matrices(void)
{
    MatrixRecord m;
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, 0x20000, 0x8000, 0, 0);
    show("twice and half", &m);
    TranslateMatrix(&m, 0x100000, 0x80000);
    ScaleMatrix(&m, 0x20000, 0x20000, 0, 0);
    show("moved, then twice", &m);
    ScaleMatrix(&m, 0x18000, -0x10000, 0x100000, 0x40000);
    show("about 16, 4 and flipped", &m);
    SetIdentityMatrix(&m);
    ScaleMatrix(&m, 0x5555, 0x5555, 0x30000, 0x30000);
    show("a third about 3, 3", &m);
    ScaleMatrix(&m, 0x30000, 0x30000, 0x30000, 0x30000);
    show("and back", &m);
    SetIdentityMatrix(&m);
    RotateMatrix(&m, 90 << 16, 0, 0);
    ScaleMatrix(&m, 0x20000, 0x30000, 0x10000, 0x20000);
    show("turned, then scaled", &m);
    ScaleMatrix(&m, 0, 0x10000, 0, 0);
    show("no width", &m);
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

static void picture(const char *label, GWorldPtr world)
{
    static const char names[] = ".rgbw?";
    PixMapHandle map = GetGWorldPixMap(world);
    printf("%s", label);
    for (int y = 0; y < 8; ++y) {
        printf(" ");
        for (int x = 0; x < 8; ++x) {
            unsigned char *p = (unsigned char *)GetPixBaseAddr(map) + y * GetPixRowBytes(map) + 4 * x;
            int bits = (p[1] > 127) | (p[2] > 127) << 1 | (p[3] > 127) << 2;
            printf("%c", names[bits == 0 ? 0 : bits == 1 ? 1 : bits == 2 ? 2 : bits == 4 ? 3 : bits == 7 ? 4 : 5]);
        }
    }
    printf("\n");
}

static void clear(GWorldPtr world)
{
    PixMapHandle map = GetGWorldPixMap(world);
    memset(GetPixBaseAddr(map), 0, GetPixRowBytes(map) * 8);
}

static void sequence(void)
{
    static const unsigned char colours[4][4] = {{255, 255, 0, 0}, {255, 0, 255, 0}, {255, 0, 0, 255}, {255, 255, 255, 255}};
    unsigned char frame[4 * 4 * 4];
    for (int k = 0; k < 16; ++k) memcpy(frame + 4 * k, colours[k / 8 * 2 + k % 4 / 2], 4);
    Rect r = {0, 0, 8, 8};
    GWorldPtr world = NULL;
    QTNewGWorld(&world, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(world));
    clear(world);
    ImageDescriptionHandle d = raw_description(4, 4);
    ImageSequence id = 0;
    MatrixRecord m, now;
    SetIdentityMatrix(&m);
    printf("begin %d", DecompressSequenceBegin(&id, d, world, NULL, NULL, &m, srcCopy, NULL, 0, codecNormalQuality, anyCodec));
    CodecFlags out = 0;
    printf(" frame %d", DecompressSequenceFrameS(id, (Ptr)frame, sizeof(frame), 0, &out, NULL));
    picture("", world);
    ScaleMatrix(&m, 0x20000, 0x20000, 0, 0);
    printf("set %d", SetDSequenceMatrix(id, &m));
    memset(&now, 0, sizeof(now));
    printf(" get %d", GetDSequenceMatrix(id, &now));
    show("", &now);
    clear(world);
    printf("frame %d", DecompressSequenceFrameS(id, (Ptr)frame, sizeof(frame), 0, &out, NULL));
    picture("", world);
    SetIdentityMatrix(&m);
    TranslateMatrix(&m, 0x30000, 0x20000);
    printf("moved %d", SetDSequenceMatrix(id, &m));
    clear(world);
    printf(" frame %d", DecompressSequenceFrameS(id, (Ptr)frame, sizeof(frame), 0, &out, NULL));
    picture("", world);
    printf("no matrix %d", SetDSequenceMatrix(id, NULL));
    clear(world);
    printf(" frame %d", DecompressSequenceFrameS(id, (Ptr)frame, sizeof(frame), 0, &out, NULL));
    picture("", world);
    printf("end %d", CDSequenceEnd(id));
    printf(" then set %d\n", SetDSequenceMatrix(id, &m));
}

static void property(ImageDescriptionHandle d, OSType id)
{
    UInt32 words[40] = {0};
    ByteCount size = 0, used = 0;
    OSType type = 0;
    UInt32 flags = 0;
    int info = ICMImageDescriptionGetPropertyInfo(d, kQTPropertyClass_ImageDescription, id, &type, &size, &flags);
    printf("  %s info %d", code(id), info);
    if (info) {
        printf("\n");
        return;
    }
    printf(" %s %lu flags %lx", code(type), (unsigned long)size, (unsigned long)flags);
    int err = ICMImageDescriptionGetProperty(d, kQTPropertyClass_ImageDescription, id, sizeof(words), words, &used);
    printf(" get %d", err);
    if (!err && !(flags & (kComponentPropertyFlagValueIsCFTypeRef | kComponentPropertyFlagValueMustBeReleased)))
        for (UInt32 k = 0; k < used / 4; ++k) printf(" %lx", words[k]);
    printf("\n");
}

static void set(ImageDescriptionHandle d, OSType id, const void *value, ByteCount size)
{
    printf("set %s: %d, now %ld bytes\n", code(id),
           (int)ICMImageDescriptionSetProperty(d, kQTPropertyClass_ImageDescription, id, size, value), GetHandleSize((Handle)d));
    property(d, id);
}

static void descriptions(void)
{
    static const OSType every[] = {'encw', 'ench', 'clap', 'pasp', 'cadi', 'prdi', 'endi', 'disw', 'dish', 'pdsw', 'pdsh',
                                   'nclc', 'gama', 'fiel', 'rowb', 'claw', 'clah', 'step', 'cacr', 'camx', 'pamx'};
    ImageDescriptionHandle d = raw_description(720, 480);
    for (unsigned k = 0; k < sizeof(every) / sizeof(every[0]); ++k) property(d, every[k]);
    SInt32 number = 704;
    set(d, 'encw', &number, sizeof(number));
    printf("width %d\n", (*d)->width);
    CleanApertureImageDescriptionExtension clean = {640, 1, 460, 1, 8, 1, -4, 1};
    set(d, 'clap', &clean, sizeof(clean));
    PixelAspectRatioImageDescriptionExtension shape = {10, 11};
    set(d, 'pasp', &shape, sizeof(shape));
    NCLCColorInfoImageDescriptionExtension colour = {kVideoColorInfoImageDescriptionExtensionType, 1, 1, 1};
    set(d, 'nclc', &colour, sizeof(colour));
    Fixed gamma = 0x23333;
    set(d, 'gama', &gamma, sizeof(gamma));
    FieldInfoImageDescriptionExtension2 fields = {2, 14};
    set(d, 'fiel', &fields, sizeof(fields));
    number = 2880;
    set(d, 'rowb', &number, sizeof(number));
    printf("too small %d", (int)ICMImageDescriptionSetProperty(d, kQTPropertyClass_ImageDescription, 'pasp', 4, &shape));
    printf(" read only %d", (int)ICMImageDescriptionSetProperty(d, kQTPropertyClass_ImageDescription, 'disw', 4, &number));
    printf(" unknown %d\n", (int)ICMImageDescriptionSetProperty(d, kQTPropertyClass_ImageDescription, 'zzzz', 4, &number));
    for (unsigned k = 0; k < sizeof(every) / sizeof(every[0]); ++k) property(d, every[k]);
}

static void references(void)
{
    char path[1100];
    getcwd(path, 1000);
    strcat(path, "/qt-descriptions.mov");
    Handle saved = NewHandle(0), ref = NULL, other = NULL;
    PutMovieIntoHandle(NewMovie(newMovieActive), saved);
    FILE *f = fopen(path, "wb");
    fwrite("\0\0\0\10wide", 1, 8, f);
    fclose(f);
    FSRef file;
    printf("file %d", (int)FSPathMakeRef((const UInt8 *)path, &file, NULL));
    OSType type = 0, second = 0;
    printf(" reference %d", QTNewDataReferenceFromFSRef(&file, 0, &ref, &type));
    CFStringRef name = NULL;
    printf(" type %s name %d", code(type), QTGetDataReferenceTargetNameCFString(ref, type, &name));
    char text[200] = "";
    if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf(" %s", text);
    QTNewDataReferenceFromFullPathCFString(CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8),
                                           kQTNativeDefaultPathStyle, 0, &other, &second);
    printf(" same kind as from a path %d\n", type == second);
    unlink(path);
    type = 'none';
    ref = NULL;
    printf("a file that is gone %d", QTNewDataReferenceFromFSRef(&file, 0, &ref, &type) != 0);
    printf(" reference %d type %s\n", ref != NULL, code(type));
}

int main(void)
{
    EnterMovies();
    pixel_maps();
    matrices();
    sequence();
    descriptions();
    references();
    return 0;
}
