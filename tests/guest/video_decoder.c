// sdk: 10.6
// framework: VideoDecodeAcceleration
// framework: CoreFoundation
// framework: CoreVideo
#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <VideoDecodeAcceleration/VDADecoder.h>
#include <pthread.h>
#include <stdio.h>

/* four grey frames of 64 by 48, each lighter than the one before */
static const unsigned char avcc[] = {
    1, 66, 0, 11, 255, 225, 0, 11, 39, 66, 0, 11, 171, 65, 134, 240, 32, 195, 40, 1, 0, 4, 40, 206, 60, 128};
static const unsigned char frame0[] = {
    0, 0, 0, 53, 6, 5, 45, 71, 86, 74, 220, 92, 76, 67, 63, 148, 239, 197, 17, 60, 209, 67, 168, 1, 0, 0, 3, 0, 1, 3, 0, 0,
    3, 0, 1, 2, 0, 1, 230, 0, 11, 0, 0, 3, 0, 0, 3, 0, 2, 36, 2, 12, 3, 145, 63, 1, 128, 0, 0, 0, 106, 37, 184, 32, 31, 255,
    255, 130, 40, 160, 0, 32, 67, 227, 128, 0, 131, 28, 112, 0, 16, 99, 189, 223, 127, 135, 255, 224, 136, 25, 11, 241, 192,
    0, 228, 112, 0, 57, 125, 247, 223, 125, 247, 212, 25, 186, 235, 174, 152, 50, 174, 186, 235, 174, 186, 234, 12, 235,
    174, 186, 96, 202, 186, 235, 174, 186, 235, 227, 255, 252, 17, 69, 248, 224, 0, 114, 56, 0, 28, 181, 181, 181, 174, 186,
    235, 174, 186, 235, 174, 186, 235, 174, 186, 235, 174, 186, 235, 174, 186, 235, 174, 186, 235, 174, 186, 235, 192};
static const unsigned char frame1[] = {
    0, 0, 0, 49, 33, 225, 4, 63, 55, 255, 252, 17, 69, 0, 1, 0, 159, 28, 0, 4, 12, 227, 128, 0, 129, 158, 35, 196, 120, 142,
    35, 231, 243, 249, 252, 252, 71, 207, 231, 243, 249, 248, 143, 244, 13, 84, 95, 250, 168, 191, 245, 81, 127};
static const unsigned char frame2[] = {
    0, 0, 0, 43, 33, 226, 8, 23, 205, 255, 255, 4, 81, 71, 199, 0, 99, 128, 56, 141, 226, 60, 71, 17, 243, 239, 63, 159,
    207, 196, 124, 254, 127, 63, 159, 136, 255, 64, 205, 69, 255, 170, 139, 255, 85, 23, 240};
static const unsigned char frame3[] = {
    0, 0, 0, 50, 33, 227, 12, 31, 205, 255, 255, 4, 81, 64, 0, 64, 11, 199, 0, 1, 2, 136, 224, 0, 32, 81, 136, 214, 35, 196,
    113, 31, 62, 179, 249, 252, 252, 71, 207, 231, 243, 249, 248, 143, 244, 12, 84, 95, 250, 168, 191, 245, 81, 127};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int emitted, ordered = 1, with_image, last_number = -1, last_grey = -1, brighter = 1, width, height, refcon_seen = 1;

static void output(void *refcon, CFDictionaryRef info, OSStatus status, uint32_t flags, CVImageBufferRef image)
{
    int number = -1;
    CFNumberRef n = info ? CFDictionaryGetValue(info, CFSTR("number")) : NULL;
    if (n) CFNumberGetValue(n, kCFNumberIntType, &number);
    pthread_mutex_lock(&lock);
    ++emitted;
    refcon_seen &= refcon == &lock;
    ordered &= number == last_number + 1;
    last_number = number;
    (void)flags;
    if (!status && image) {
        ++with_image;
        width = (int)CVPixelBufferGetWidth(image);
        height = (int)CVPixelBufferGetHeight(image);
        CVPixelBufferLockBaseAddress(image, 0);
        const unsigned char *p = CVPixelBufferIsPlanar(image) ? CVPixelBufferGetBaseAddressOfPlane(image, 0) : CVPixelBufferGetBaseAddress(image);
        int grey = p ? p[1] : -1;
        CVPixelBufferUnlockBaseAddress(image, 0);
        brighter &= grey > last_grey;
        last_grey = grey;
    }
    pthread_mutex_unlock(&lock);
}

static CFDictionaryRef configuration(int format, int with_record)
{
    int w = 64, h = 48;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef a = CFNumberCreate(NULL, kCFNumberIntType, &w), b = CFNumberCreate(NULL, kCFNumberIntType, &h),
                f = CFNumberCreate(NULL, kCFNumberIntType, &format);
    CFDataRef record = CFDataCreate(NULL, avcc, sizeof(avcc));
    CFDictionarySetValue(d, kVDADecoderConfiguration_Width, a);
    CFDictionarySetValue(d, kVDADecoderConfiguration_Height, b);
    CFDictionarySetValue(d, kVDADecoderConfiguration_SourceFormat, f);
    if (with_record) CFDictionarySetValue(d, kVDADecoderConfiguration_avcCData, record);
    CFRelease(a);
    CFRelease(b);
    CFRelease(f);
    CFRelease(record);
    return d;
}

int main(void)
{
    static const struct { const unsigned char *bytes; size_t size; } frames[] = {
        {frame0, sizeof(frame0)}, {frame1, sizeof(frame1)}, {frame2, sizeof(frame2)}, {frame3, sizeof(frame3)}};
    VDADecoder decoder = NULL;
    CFDictionaryRef good = configuration('avc1', 1), odd = configuration('what', 1);
    CFShow(kVDADecoderConfiguration_Width);
    OSStatus status = VDADecoderCreate(odd, NULL, (VDADecoderOutputCallback *)output, &lock, &decoder);
    printf("unknown format fails %d decoder %d\n", status != 0, decoder != NULL);
    decoder = NULL;
    status = VDADecoderCreate(good, NULL, (VDADecoderOutputCallback *)output, &lock, &decoder);
    printf("create %d decoder %d\n", (int)status, decoder != NULL);
    if (status) return 0;
    for (int k = 0; k < 4; ++k) {
        CFDataRef data = CFDataCreate(NULL, frames[k].bytes, (CFIndex)frames[k].size);
        CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &k);
        const void *key = CFSTR("number"), *value = n;
        CFDictionaryRef info = CFDictionaryCreate(NULL, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        printf("decode %d\n", (int)VDADecoderDecode(decoder, 0, data, info));
        CFRelease(info);
        CFRelease(n);
        CFRelease(data);
    }
    printf("flush %d\n", (int)VDADecoderFlush(decoder, kVDADecoderFlush_EmitFrames));
    pthread_mutex_lock(&lock);
    printf("emitted %d images %d in order %d size %d %d brighter %d refcon %d\n", emitted, with_image, ordered, width, height, brighter, refcon_seen);
    pthread_mutex_unlock(&lock);
    printf("destroy %d\n", (int)VDADecoderDestroy(decoder));
    return 0;
}
