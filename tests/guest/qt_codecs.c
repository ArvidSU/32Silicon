#include <stdio.h>
#include <string.h>
#include "qt_decls.h"

extern OSErr RemoveImageDescriptionExtension(ImageDescriptionHandle desc, long idType, long index);

static unsigned char *at(PixMapHandle pm, int row, int column)
{
    return (unsigned char *)GetPixBaseAddr(pm) + row * GetPixRowBytes(pm) + column * 4;
}

static GWorldPtr world(int width, int height)
{
    Rect r = {0, 0, (short)height, (short)width};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static int same_rgb(PixMapHandle a, PixMapHandle b, int width, int height)
{
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (memcmp(at(a, y, x) + 1, at(b, y, x) + 1, 3)) return 0;
        }
    }
    return 1;
}

int main(void)
{
    EnterMovies();
    CompressorComponent compressor = NULL;
    DecompressorComponent decompressor = NULL;
    OSErr err = FindCodec('raw ', anyCodec, &compressor, &decompressor);
    printf("find raw %d compressor %d decompressor %d\n", err, compressor != NULL, decompressor != NULL);
    printf("find jpeg %d\n", FindCodec('jpeg', anyCodec, &compressor, &decompressor));
    printf("find unknown %d\n", FindCodec('xyz!', anyCodec, &compressor, &decompressor));
    CodecInfo info;
    memset(&info, 0, sizeof(info));
    err = GetCodecInfo(&info, 'jpeg', 0);
    printf("codec info %d named %d\n", err, info.typeName[0] > 0);

    const int width = 32, height = 16;
    Rect r = {0, 0, height, width};
    GWorldPtr src = world(width, height);
    PixMapHandle spm = GetGWorldPixMap(src);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned char *p = at(spm, y, x);
            p[0] = 0xFF;
            p[1] = x < width / 2 ? 0xFF : 0x00;
            p[2] = 0x00;
            p[3] = x < width / 2 ? 0x00 : 0xFF;
        }
    }

    long max = 0;
    err = GetMaxCompressionSize(spm, &r, 32, codecNormalQuality, 'raw ', anyCodec, &max);
    printf("max size %d enough %d\n", err, max >= width * height * 4);
    ImageDescriptionHandle raw = (ImageDescriptionHandle)NewHandle(0);
    Ptr raw_data = NewPtr(max);
    err = CompressImage(spm, &r, codecLosslessQuality, 'raw ', raw, raw_data);
    printf("raw compress %d type %.4s %dx%d\n", err, (char *)&(OSType){CFSwapInt32HostToBig((*raw)->cType)}, (*raw)->width,
           (*raw)->height);
    GWorldPtr dst = world(width, height);
    SetGWorld(dst, NULL);
    err = DecompressImage(raw_data, raw, GetGWorldPixMap(dst), &r, &r, srcCopy, NULL);
    printf("raw round trip %d %d\n", err, same_rgb(spm, GetGWorldPixMap(dst), width, height));

    long jpeg_max = 0;
    GetMaxCompressionSize(spm, &r, 32, codecNormalQuality, 'jpeg', anyCodec, &jpeg_max);
    ImageDescriptionHandle jpeg = (ImageDescriptionHandle)NewHandle(0);
    Ptr jpeg_data = NewPtr(jpeg_max > 0 ? jpeg_max : 65536);
    err = CompressImage(spm, &r, codecNormalQuality, 'jpeg', jpeg, jpeg_data);
    unsigned char *j = (unsigned char *)jpeg_data;
    printf("jpeg compress %d smaller %d marker %d\n", err, (*jpeg)->dataSize > 0 && (*jpeg)->dataSize < width * height * 4,
           j[0] == 0xFF && j[1] == 0xD8);
    GWorldPtr jdst = world(width, height);
    SetGWorld(jdst, NULL);
    err = DecompressImage(jpeg_data, jpeg, GetGWorldPixMap(jdst), &r, &r, srcCopy, NULL);
    unsigned char *red = at(GetGWorldPixMap(jdst), 8, 4), *blue = at(GetGWorldPixMap(jdst), 8, 28);
    printf("jpeg decompress %d red %d blue %d\n", err, red[1] > 200 && red[2] < 60 && red[3] < 60,
           blue[3] > 200 && blue[1] < 60 && blue[2] < 60);

    long before = (*raw)->idSize, count = 0, total = 0;
    Handle extension = NewHandle(4), read_back = NULL;
    memcpy(*extension, "abcd", 4);
    OSErr added = AddImageDescriptionExtension(raw, extension, 'test');
    CountImageDescriptionExtensionType(raw, 'test', &count);
    OSErr got = GetImageDescriptionExtension(raw, &read_back, 'test', 1);
    printf("extension add %d count %ld read %d %.4s growth %ld\n", added, count, got, read_back ? *read_back : "",
           (long)((*raw)->idSize - before));
    SetHandleSize(extension, 3);
    AddImageDescriptionExtension(raw, extension, 'more');
    CountImageDescriptionExtensionType(raw, 0, &total);
    const unsigned char *tail = (unsigned char *)*raw + before;
    printf("second: growth %ld handle fits %d count %ld bytes", (long)((*raw)->idSize - before),
           GetHandleSize((Handle)raw) == (*raw)->idSize, total);
    for (int k = 0; k < (*raw)->idSize - before; ++k) printf(" %02x", tail[k]);
    printf("\n");
    RemoveImageDescriptionExtension(raw, 'test', 1);
    RemoveImageDescriptionExtension(raw, 'more', 1);
    printf("removed both: growth %ld remove again %d\n", (long)((*raw)->idSize - before),
           RemoveImageDescriptionExtension(raw, 'more', 1));

    CompressorComponent photo = NULL;
    FindCodec('jpeg', anyCodec, &photo, &decompressor);
    ImageDescriptionHandle tdesc = (ImageDescriptionHandle)NewHandle(0);
    ImageSequence sequence = 77;
    OSErr any = CompressSequenceBegin(&sequence, spm, NULL, &r, NULL, 32, 'jpeg', anyCodec, codecNormalQuality,
                                      codecNormalQuality, 0, NULL, 0, tdesc);
    printf("temporal quality for jpeg: any codec %d sequence %ld", any, (long)sequence);
    OSErr one = CompressSequenceBegin(&sequence, spm, NULL, &r, NULL, 32, 'jpeg', photo, codecNormalQuality,
                                      codecNormalQuality, 0, NULL, 0, tdesc);
    printf(", one codec %d quality %lx %lx end %d\n", one, (long)(*tdesc)->spatialQuality, (long)(*tdesc)->temporalQuality,
           CDSequenceEnd(sequence));

    sequence = 0;
    ImageDescriptionHandle sdesc = (ImageDescriptionHandle)NewHandle(0);
    OSErr begin = CompressSequenceBegin(&sequence, spm, NULL, &r, NULL, 32, 'raw ', anyCodec, codecLosslessQuality,
                                        0, 0, NULL, 0, sdesc);
    Ptr frame = NewPtr(max);
    long size = 0;
    OSErr framed = CompressSequenceFrame(sequence, spm, &r, 0, frame, &size, NULL, NULL);
    printf("sequence begin %d frame %d size %d end %d\n", begin, framed, size > 0, CDSequenceEnd(sequence));
    GWorldPtr sdst = world(width, height);
    ImageSequence decoder = 0;
    CodecFlags out_flags = 0;
    OSErr dbegin = DecompressSequenceBeginS(&decoder, sdesc, frame, size, sdst, NULL, &r, NULL, srcCopy, NULL, 0,
                                            codecNormalQuality, anyCodec);
    OSErr dframe = DecompressSequenceFrameS(decoder, frame, size, 0, &out_flags, NULL);
    printf("sequence decode %d %d match %d end %d\n", dbegin, dframe, same_rgb(spm, GetGWorldPixMap(sdst), width, height),
           CDSequenceEnd(decoder));
    ExitMovies();
    return 0;
}
