// sdk: 10.6
// Reading block buffers, sample buffers and audio formats, with and without bad arguments. Expected results
// are those of Mac OS X 10.7.5.
#include <CoreAudio/CoreAudioTypes.h>
#include <CoreVideo/CoreVideo.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int64_t value;
    int32_t timescale;
    uint32_t flags;
    int64_t epoch;
} CMTime;

typedef struct {
    CMTime duration, presentation, decode;
} Timing;

typedef CFTypeRef Block, Sample, Format;

CMTime CMTimeMake(int64_t value, int32_t timescale);
extern const CMTime kCMTimeInvalid;
OSStatus CMBlockBufferCreateWithMemoryBlock(CFAllocatorRef, void *memory, size_t length, CFAllocatorRef, const void *source,
                                            size_t offset, size_t data_length, uint32_t flags, Block *);
OSStatus CMBlockBufferReplaceDataBytes(const void *from, Block, size_t offset, size_t length);
OSStatus CMBlockBufferCopyDataBytes(Block, size_t offset, size_t length, void *to);
size_t CMBlockBufferGetDataLength(Block);
OSStatus CMAudioFormatDescriptionCreate(CFAllocatorRef, const AudioStreamBasicDescription *, size_t layout_size,
                                        const AudioChannelLayout *, size_t cookie_size, const void *cookie, CFDictionaryRef,
                                        Format *);
const AudioStreamBasicDescription *CMAudioFormatDescriptionGetStreamBasicDescription(Format);
const void *CMAudioFormatDescriptionGetMagicCookie(Format, size_t *size);
OSStatus CMVideoFormatDescriptionCreateForImageBuffer(CFAllocatorRef, CVImageBufferRef, Format *);
OSStatus CMSampleBufferCreate(CFAllocatorRef, Block, Boolean ready, void *make_ready, void *context, Format, CFIndex samples,
                              CFIndex timings, const Timing *, CFIndex sizes, const size_t *, Sample *);
OSStatus CMSampleBufferCreateForImageBuffer(CFAllocatorRef, CVImageBufferRef, Boolean ready, void *make_ready, void *context,
                                            Format, const Timing *, Sample *);
OSStatus CMAudioSampleBufferCreateWithPacketDescriptions(CFAllocatorRef, Block, Boolean ready, void *make_ready, void *context,
                                                         Format, CFIndex samples, CMTime,
                                                         const AudioStreamPacketDescription *, Sample *);
Block CMSampleBufferGetDataBuffer(Sample);
CVImageBufferRef CMSampleBufferGetImageBuffer(Sample);
CFIndex CMSampleBufferGetNumSamples(Sample);
CMTime CMSampleBufferGetPresentationTimeStamp(Sample);
CMTime CMSampleBufferGetDuration(Sample);
Format CMSampleBufferGetFormatDescription(Sample);
OSStatus CMSampleBufferGetAudioStreamPacketDescriptionsPtr(Sample, const AudioStreamPacketDescription **, size_t *);

static void show_time(const char *label, CMTime t)
{
    printf(" %s %lld/%d flags %u", label, (long long)t.value, t.timescale, t.flags);
}

static void show_sample(const char *label, Sample s, Block block, CVImageBufferRef image, Format format)
{
    printf("%s: samples %ld block %d image %d format %d", label, (long)CMSampleBufferGetNumSamples(s),
           CMSampleBufferGetDataBuffer(s) == block, CMSampleBufferGetImageBuffer(s) == image,
           CMSampleBufferGetFormatDescription(s) == format);
    show_time("at", CMSampleBufferGetPresentationTimeStamp(s));
    show_time("for", CMSampleBufferGetDuration(s));
    const AudioStreamPacketDescription *packets = (void *)4;
    size_t size = 99;
    OSStatus err = CMSampleBufferGetAudioStreamPacketDescriptionsPtr(s, &packets, &size);
    printf(" packets %ld %s size %lu", (long)err, packets == (void *)4 ? "untouched" : packets ? "some" : "none", size);
    if (!err && packets && packets != (void *)4) {
        for (size_t k = 0; k < size / sizeof(*packets); ++k)
            printf(" [%lld %lu %lu]", packets[k].mStartOffset, (unsigned long)packets[k].mVariableFramesInPacket,
                   (unsigned long)packets[k].mDataByteSize);
    }
    printf("\n");
}

int main(void)
{
    unsigned char bytes[64], copy[64];
    for (int k = 0; k < 64; ++k) bytes[k] = (unsigned char)(k * 3);
    Block block = NULL, part = NULL;
    printf("block %ld", (long)CMBlockBufferCreateWithMemoryBlock(NULL, NULL, 64, NULL, NULL, 0, 64, 1, &block));
    printf(" fill %ld length %lu\n", (long)CMBlockBufferReplaceDataBytes(bytes, block, 0, 64), CMBlockBufferGetDataLength(block));
    static const size_t ranges[][2] = {{0, 64}, {10, 4}, {60, 4}, {60, 5}, {64, 0}, {64, 1}, {65, 0}, {0, 0}, {5, 0}};
    for (size_t k = 0; k < sizeof(ranges) / sizeof(ranges[0]); ++k) {
        memset(copy, 0xee, sizeof(copy));
        OSStatus err = CMBlockBufferCopyDataBytes(block, ranges[k][0], ranges[k][1], copy);
        printf("copy %lu+%lu: %ld %02x %02x %02x %02x %02x\n", ranges[k][0], ranges[k][1], (long)err, copy[0], copy[1], copy[2],
               copy[3], copy[4]);
    }
    printf("copy to nowhere %ld, from nothing %ld, length of nothing %lu\n", (long)CMBlockBufferCopyDataBytes(block, 0, 4, NULL),
           (long)CMBlockBufferCopyDataBytes(NULL, 0, 4, copy), CMBlockBufferGetDataLength(NULL));
    printf("part %ld", (long)CMBlockBufferCreateWithMemoryBlock(NULL, bytes, 64, kCFAllocatorNull, NULL, 16, 8, 0, &part));
    printf(" length %lu copy %ld", CMBlockBufferGetDataLength(part), (long)CMBlockBufferCopyDataBytes(part, 2, 4, copy));
    printf(" %02x %02x %02x %02x past %ld\n", copy[0], copy[1], copy[2], copy[3], (long)CMBlockBufferCopyDataBytes(part, 6, 4, copy));

    AudioStreamBasicDescription pcm = {44100, 'lpcm', 12, 4, 1, 4, 2, 16, 0}, aac = {48000, 'aac ', 0, 0, 1024, 0, 2, 0, 0};
    Format plain = NULL, cooked = NULL;
    size_t size = 99;
    printf("formats %ld", (long)CMAudioFormatDescriptionCreate(NULL, &pcm, 0, NULL, 0, NULL, NULL, &plain));
    printf(" %ld\n", (long)CMAudioFormatDescriptionCreate(NULL, &aac, 0, NULL, 5, "cooky", NULL, &cooked));
    const AudioStreamBasicDescription *got = CMAudioFormatDescriptionGetStreamBasicDescription(plain);
    printf("pcm: %.0f %d %lu %lu %lu %lu same again %d", got->mSampleRate, got->mFormatID == 'lpcm',
           (unsigned long)got->mFormatFlags, (unsigned long)got->mBytesPerPacket, (unsigned long)got->mChannelsPerFrame,
           (unsigned long)got->mBitsPerChannel, got == CMAudioFormatDescriptionGetStreamBasicDescription(plain));
    const void *cookie = CMAudioFormatDescriptionGetMagicCookie(plain, &size);
    printf(" cookie %d size %lu\n", cookie != NULL, size);
    got = CMAudioFormatDescriptionGetStreamBasicDescription(cooked);
    cookie = CMAudioFormatDescriptionGetMagicCookie(cooked, &size);
    printf("aac: %.0f %lu cookie %.5s size %lu", got->mSampleRate, (unsigned long)got->mFramesPerPacket, (const char *)cookie, size);
    printf(" without a size %.5s\n", (const char *)CMAudioFormatDescriptionGetMagicCookie(cooked, NULL));

    CVPixelBufferRef image = NULL;
    CVPixelBufferCreate(NULL, 8, 4, kCVPixelFormatType_32BGRA, NULL, &image);
    Format video = NULL;
    printf("video format %ld", (long)CMVideoFormatDescriptionCreateForImageBuffer(NULL, image, &video));
    size = 99;
    printf(" as audio %d", CMAudioFormatDescriptionGetStreamBasicDescription(video) != NULL);
    printf(" cookie %d size %lu", CMAudioFormatDescriptionGetMagicCookie(video, &size) != NULL, size);
    printf(" pixel buffer type %d\n", CFGetTypeID(image) == CVPixelBufferGetTypeID());

    Timing timing = {CMTimeMake(1, 44100), CMTimeMake(4410, 44100), kCMTimeInvalid};
    size_t each = 4;
    Sample s = NULL;
    printf("sound %ld\n", (long)CMSampleBufferCreate(NULL, block, true, NULL, NULL, plain, 16, 1, &timing, 1, &each, &s));
    show_sample("sound", s, block, NULL, plain);
    AudioStreamPacketDescription packets[3] = {{0, 0, 20}, {20, 0, 30}, {50, 0, 14}};
    Sample packed = NULL;
    printf("packets %ld\n", (long)CMAudioSampleBufferCreateWithPacketDescriptions(NULL, block, true, NULL, NULL, cooked, 3,
                                                                                CMTimeMake(2048, 48000), packets, &packed));
    show_sample("packets", packed, block, NULL, cooked);
    show_sample("packets again", packed, block, NULL, cooked);
    Sample frame = NULL;
    timing.duration = CMTimeMake(1001, 30000);
    timing.presentation = CMTimeMake(5005, 30000);
    printf("frame %ld\n", (long)CMSampleBufferCreateForImageBuffer(NULL, image, true, NULL, NULL, video, &timing, &frame));
    show_sample("frame", frame, NULL, image, video);
    Sample empty = NULL;
    printf("empty %ld\n", (long)CMSampleBufferCreate(NULL, NULL, true, NULL, NULL, NULL, 0, 0, NULL, 0, NULL, &empty));
    show_sample("empty", empty, NULL, NULL, NULL);
    show_sample("nothing", NULL, NULL, NULL, NULL);
    CFRelease(s);
    CFRelease(packed);
    CFRelease(frame);
    CFRelease(empty);
    printf("block kept by %ld\n", (long)CFGetRetainCount(block));
    return 0;
}
