#include "bridge.h"
#include "cf.h"
#include "handles.h"
#include "../gmem.h"

#include <CoreMedia/CoreMedia.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(CMTime) == 24, "CMTime matches the i386 layout");
_Static_assert(sizeof(CMTimeRange) == 48, "CMTimeRange matches the i386 layout");
_Static_assert(sizeof(AudioStreamPacketDescription) == 16, "AudioStreamPacketDescription matches the i386 layout");
_Static_assert(sizeof(AudioStreamBasicDescription) == 40, "AudioStreamBasicDescription matches the i386 layout");

static CMTime arg_time(struct gcall *c, unsigned i)
{
    CMTime t;
    memcpy(&t, &c->args[i], sizeof(t));
    return t;
}

static void return_struct(struct gcall *c, const void *value, size_t size)
{
    if (A(c, 0)) memcpy(g2h(A(c, 0)), value, size);
    c->pop = 4;
    R32(c, A(c, 0));
}

static void return_time(struct gcall *c, CMTime t) { return_struct(c, &t, sizeof(t)); }

BRIDGE(b_CMTimeMake) { return_time(c, CMTimeMake(AQ(c, 1), (int32_t)A(c, 3))); }
BRIDGE(b_CMTimeMakeWithSeconds) { return_time(c, CMTimeMakeWithSeconds(AD(c, 1), (int32_t)A(c, 3))); }
BRIDGE(b_CMTimeAdd) { return_time(c, CMTimeAdd(arg_time(c, 1), arg_time(c, 7))); }
BRIDGE(b_CMTimeSubtract) { return_time(c, CMTimeSubtract(arg_time(c, 1), arg_time(c, 7))); }
BRIDGE(b_CMTimeConvertScale) { return_time(c, CMTimeConvertScale(arg_time(c, 1), (int32_t)A(c, 7), A(c, 8))); }
BRIDGE(b_CMTimeGetSeconds) { RD(c, CMTimeGetSeconds(arg_time(c, 0))); }
BRIDGE(b_CMTimeCompare) { R32(c, (uint32_t)CMTimeCompare(arg_time(c, 0), arg_time(c, 6))); }

BRIDGE(b_CMTimeRangeMake)
{
    CMTimeRange r = CMTimeRangeMake(arg_time(c, 1), arg_time(c, 7));
    return_struct(c, &r, sizeof(r));
}

static CMSampleBufferRef sample_at(struct gcall *c, unsigned i)
{
    CFTypeRef object = CFA(c, i);
    return object && CFGetTypeID(object) == CMSampleBufferGetTypeID() ? (CMSampleBufferRef)object : NULL;
}

static CMBlockBufferRef block_at(struct gcall *c, unsigned i)
{
    CFTypeRef object = CFA(c, i);
    return object && CFGetTypeID(object) == CMBlockBufferGetTypeID() ? (CMBlockBufferRef)object : NULL;
}

static CMAudioFormatDescriptionRef audio_format_at(struct gcall *c, unsigned i)
{
    CFTypeRef object = CFA(c, i);
    if (!object || CFGetTypeID(object) != CMFormatDescriptionGetTypeID()) return NULL;
    return CMFormatDescriptionGetMediaType(object) == kCMMediaType_Audio ? (CMAudioFormatDescriptionRef)object : NULL;
}

BRIDGE(b_CMSampleBufferGetPresentationTimeStamp)
{
    CMSampleBufferRef sample = sample_at(c, 1);
    return_time(c, sample ? CMSampleBufferGetPresentationTimeStamp(sample) : kCMTimeInvalid);
}

BRIDGE(b_CMSampleBufferGetDuration)
{
    CMSampleBufferRef sample = sample_at(c, 1);
    return_time(c, sample ? CMSampleBufferGetDuration(sample) : kCMTimeInvalid);
}

BRIDGE(b_CMSampleBufferGetImageBuffer)
{
    CMSampleBufferRef sample = sample_at(c, 0);
    RCF(c, sample ? CMSampleBufferGetImageBuffer(sample) : NULL);
}

BRIDGE(b_CMSampleBufferGetDataBuffer)
{
    CMSampleBufferRef sample = sample_at(c, 0);
    RCF(c, sample ? CMSampleBufferGetDataBuffer(sample) : NULL);
}

BRIDGE(b_CMSampleBufferGetFormatDescription)
{
    CMSampleBufferRef sample = sample_at(c, 0);
    RCF(c, sample ? CMSampleBufferGetFormatDescription(sample) : NULL);
}

BRIDGE(b_CMSampleBufferGetNumSamples)
{
    CMSampleBufferRef sample = sample_at(c, 0);
    R32(c, sample ? (uint32_t)CMSampleBufferGetNumSamples(sample) : 0);
}

static uint32_t guest_copy(const void *bytes, size_t size, CFDataRef *keeper)
{
    CFAllocatorRef heap = cf_guest_allocator();
    void *copy = CFAllocatorAllocate(heap, size ? (CFIndex)size : 1, 0);
    if (!copy) return 0;
    memcpy(copy, bytes, size);
    *keeper = CFDataCreateWithBytesNoCopy(NULL, copy, (CFIndex)size, heap);
    return h2g(copy);
}

BRIDGE(b_CMSampleBufferGetAudioStreamPacketDescriptionsPtr)
{
    CMSampleBufferRef sample = sample_at(c, 0);
    const AudioStreamPacketDescription *host = NULL;
    size_t size = 0;
    OSStatus status = sample ? CMSampleBufferGetAudioStreamPacketDescriptionsPtr(sample, &host, &size)
                             : kCMSampleBufferError_RequiredParameterMissing;
    uint32_t guest = 0;
    if (status == noErr && host && size) {
        CFDataRef kept = CMGetAttachment(sample, CFSTR("S32GuestPacketDescriptions"), NULL);
        if (kept && (size_t)CFDataGetLength(kept) == size) {
            guest = h2g(CFDataGetBytePtr(kept));
        } else {
            CFDataRef keeper = NULL;
            guest = guest_copy(host, size, &keeper);
            if (keeper) {
                CMSetAttachment(sample, CFSTR("S32GuestPacketDescriptions"), keeper, kCMAttachmentMode_ShouldNotPropagate);
                CFRelease(keeper);
            }
        }
    }
    if (A(c, 1) && !status) gw32(A(c, 1), guest);
    if (A(c, 2) && !status) gw32(A(c, 2), (uint32_t)size);
    R32(c, (uint32_t)status);
}

static pthread_mutex_t format_lock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableDictionaryRef format_copies;

static uint32_t format_copy(CFTypeRef format, int which, const void *bytes, size_t size)
{
    if (!bytes) return 0;
    pthread_mutex_lock(&format_lock);
    if (!format_copies) format_copies = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFMutableArrayRef pair = (CFMutableArrayRef)CFDictionaryGetValue(format_copies, format);
    if (!pair) {
        pair = CFArrayCreateMutable(NULL, 2, &kCFTypeArrayCallBacks);
        CFDataRef empty = CFDataCreate(NULL, NULL, 0);
        CFArrayAppendValue(pair, empty);
        CFArrayAppendValue(pair, empty);
        CFRelease(empty);
        CFDictionarySetValue(format_copies, format, pair);
        CFRelease(pair);
    }
    CFDataRef kept = CFArrayGetValueAtIndex(pair, which);
    uint32_t guest = 0;
    if ((size_t)CFDataGetLength(kept) == size && size) {
        guest = h2g(CFDataGetBytePtr(kept));
    } else {
        CFDataRef keeper = NULL;
        guest = guest_copy(bytes, size, &keeper);
        if (keeper) {
            CFArraySetValueAtIndex(pair, which, keeper);
            CFRelease(keeper);
        }
    }
    pthread_mutex_unlock(&format_lock);
    return guest;
}

BRIDGE(b_CMAudioFormatDescriptionGetStreamBasicDescription)
{
    CMAudioFormatDescriptionRef format = audio_format_at(c, 0);
    const AudioStreamBasicDescription *asbd = format ? CMAudioFormatDescriptionGetStreamBasicDescription(format) : NULL;
    R32(c, format_copy(format, 0, asbd, sizeof(*asbd)));
}

BRIDGE(b_CMAudioFormatDescriptionGetMagicCookie)
{
    CMAudioFormatDescriptionRef format = audio_format_at(c, 0);
    size_t size = 0;
    const void *cookie = format ? CMAudioFormatDescriptionGetMagicCookie(format, &size) : NULL;
    if (A(c, 1)) gw32(A(c, 1), cookie ? (uint32_t)size : 0);
    R32(c, cookie && size ? format_copy(format, 1, cookie, size) : 0);
}

BRIDGE(b_CMBlockBufferGetDataLength)
{
    CMBlockBufferRef block = block_at(c, 0);
    R32(c, block ? (uint32_t)CMBlockBufferGetDataLength(block) : 0);
}

BRIDGE(b_CMBlockBufferCopyDataBytes)
{
    CMBlockBufferRef block = block_at(c, 0);
    if (!block || !A(c, 3)) {
        R32(c, (uint32_t)kCMBlockBufferBadPointerParameterErr);
        return;
    }
    R32(c, (uint32_t)CMBlockBufferCopyDataBytes(block, A(c, 1), A(c, 2), g2h(A(c, 3))));
}

static void give(uint32_t out, OSStatus status, CFTypeRef object)
{
    if (out && !status) gw32(out, cf_give(object));
}

BRIDGE(b_CMBlockBufferCreateWithMemoryBlock)
{
    uint32_t memory = A(c, 1);
    CFAllocatorRef owner = memory ? cf_deallocator_in(A(c, 3)) : NULL;
    CMBlockBufferRef block = NULL;
    OSStatus status = !A(c, 8) || A(c, 4) ? kCMBlockBufferBadCustomBlockSourceErr
                                          : CMBlockBufferCreateWithMemoryBlock(NULL, memory ? g2h(memory) : NULL, A(c, 2), owner,
                                                                               NULL, A(c, 5), A(c, 6), A(c, 7), &block);
    give(A(c, 8), status, block);
    R32(c, (uint32_t)status);
}

BRIDGE(b_CMBlockBufferReplaceDataBytes)
{
    CMBlockBufferRef block = block_at(c, 1);
    R32(c, (uint32_t)(block && A(c, 0) ? CMBlockBufferReplaceDataBytes(g2h(A(c, 0)), block, A(c, 2), A(c, 3))
                                       : kCMBlockBufferBadPointerParameterErr));
}

BRIDGE(b_CMAudioFormatDescriptionCreate)
{
    CMAudioFormatDescriptionRef format = NULL;
    OSStatus status = !A(c, 1) || !A(c, 7)
                          ? kCMFormatDescriptionError_InvalidParameter
                          : CMAudioFormatDescriptionCreate(NULL, g2h(A(c, 1)), A(c, 2), A(c, 3) ? g2h(A(c, 3)) : NULL, A(c, 4),
                                                           A(c, 5) ? g2h(A(c, 5)) : NULL, CFA(c, 6), &format);
    give(A(c, 7), status, format);
    R32(c, (uint32_t)status);
}

BRIDGE(b_CMVideoFormatDescriptionCreateForImageBuffer)
{
    CMVideoFormatDescriptionRef format = NULL;
    CVImageBufferRef image = (CVImageBufferRef)CFA(c, 1);
    OSStatus status = image && A(c, 2) ? CMVideoFormatDescriptionCreateForImageBuffer(NULL, image, &format)
                                       : kCMFormatDescriptionError_InvalidParameter;
    give(A(c, 2), status, format);
    R32(c, (uint32_t)status);
}

_Static_assert(sizeof(CMSampleTimingInfo) == 72, "CMSampleTimingInfo matches the i386 layout");

BRIDGE(b_CMSampleBufferCreate)
{
    CMItemCount sizes = (int32_t)A(c, 9);
    size_t *each = sizes > 0 && A(c, 10) ? calloc((size_t)sizes, sizeof(*each)) : NULL;
    for (CMItemCount k = 0; each && k < sizes; ++k) each[k] = gr32(A(c, 10) + 4 * (uint32_t)k);
    CMSampleBufferRef sample = NULL;
    OSStatus status = !A(c, 11) || A(c, 3)
                          ? kCMSampleBufferError_RequiredParameterMissing
                          : CMSampleBufferCreate(NULL, block_at(c, 1), A(c, 2) & 0xff, NULL, NULL, (CMFormatDescriptionRef)CFA(c, 5),
                                                 (int32_t)A(c, 6), (int32_t)A(c, 7), A(c, 8) ? g2h(A(c, 8)) : NULL, sizes, each, &sample);
    free(each);
    give(A(c, 11), status, sample);
    R32(c, (uint32_t)status);
}

BRIDGE(b_CMSampleBufferCreateForImageBuffer)
{
    CMSampleBufferRef sample = NULL;
    CVImageBufferRef image = (CVImageBufferRef)CFA(c, 1);
    CMFormatDescriptionRef format = CFA(c, 5);
    OSStatus status = !A(c, 7) || !image || !format || !A(c, 6) || A(c, 3)
                          ? kCMSampleBufferError_RequiredParameterMissing
                          : CMSampleBufferCreateForImageBuffer(NULL, image, A(c, 2) & 0xff, NULL, NULL, format, g2h(A(c, 6)), &sample);
    give(A(c, 7), status, sample);
    R32(c, (uint32_t)status);
}

BRIDGE(b_CMAudioSampleBufferCreateWithPacketDescriptions)
{
    CMSampleBufferRef sample = NULL;
    CMFormatDescriptionRef format = CFA(c, 5);
    OSStatus status = !A(c, 14) || !format || A(c, 3)
                          ? kCMSampleBufferError_RequiredParameterMissing
                          : CMAudioSampleBufferCreateWithPacketDescriptions(NULL, block_at(c, 1), A(c, 2) & 0xff, NULL, NULL, format,
                                                                            (int32_t)A(c, 6), arg_time(c, 7),
                                                                            A(c, 13) ? g2h(A(c, 13)) : NULL, &sample);
    give(A(c, 14), status, sample);
    R32(c, (uint32_t)status);
}

static void init_time_zero(uint32_t address) { memcpy(g2h(address), &kCMTimeZero, sizeof(CMTime)); }
static void init_time_invalid(uint32_t address) { memcpy(g2h(address), &kCMTimeInvalid, sizeof(CMTime)); }
static void init_time_indefinite(uint32_t address) { memcpy(g2h(address), &kCMTimeIndefinite, sizeof(CMTime)); }
static void init_time_positive_infinity(uint32_t address) { memcpy(g2h(address), &kCMTimePositiveInfinity, sizeof(CMTime)); }
static void init_time_negative_infinity(uint32_t address) { memcpy(g2h(address), &kCMTimeNegativeInfinity, sizeof(CMTime)); }
static void init_range_zero(uint32_t address) { memcpy(g2h(address), &kCMTimeRangeZero, sizeof(CMTimeRange)); }
static void init_range_invalid(uint32_t address) { memcpy(g2h(address), &kCMTimeRangeInvalid, sizeof(CMTimeRange)); }

static const struct bridge_def defs[] = {
    BFN("_CMTimeMake", b_CMTimeMake),
    BFN("_CMTimeMakeWithSeconds", b_CMTimeMakeWithSeconds),
    BFN("_CMTimeAdd", b_CMTimeAdd),
    BFN("_CMTimeSubtract", b_CMTimeSubtract),
    BFN("_CMTimeConvertScale", b_CMTimeConvertScale),
    BFN("_CMTimeGetSeconds", b_CMTimeGetSeconds),
    BFN("_CMTimeCompare", b_CMTimeCompare),
    BFN("_CMTimeRangeMake", b_CMTimeRangeMake),
    BFN("_CMSampleBufferGetPresentationTimeStamp", b_CMSampleBufferGetPresentationTimeStamp),
    BFN("_CMSampleBufferGetDuration", b_CMSampleBufferGetDuration),
    BFN("_CMSampleBufferGetImageBuffer", b_CMSampleBufferGetImageBuffer),
    BFN("_CMSampleBufferGetDataBuffer", b_CMSampleBufferGetDataBuffer),
    BFN("_CMSampleBufferGetFormatDescription", b_CMSampleBufferGetFormatDescription),
    BFN("_CMSampleBufferGetNumSamples", b_CMSampleBufferGetNumSamples),
    BFN("_CMSampleBufferGetAudioStreamPacketDescriptionsPtr", b_CMSampleBufferGetAudioStreamPacketDescriptionsPtr),
    BFN("_CMAudioFormatDescriptionGetStreamBasicDescription", b_CMAudioFormatDescriptionGetStreamBasicDescription),
    BFN("_CMAudioFormatDescriptionGetMagicCookie", b_CMAudioFormatDescriptionGetMagicCookie),
    BFN("_CMBlockBufferGetDataLength", b_CMBlockBufferGetDataLength),
    BFN("_CMBlockBufferCopyDataBytes", b_CMBlockBufferCopyDataBytes),
    BFN("_CMBlockBufferCreateWithMemoryBlock", b_CMBlockBufferCreateWithMemoryBlock),
    BFN("_CMBlockBufferReplaceDataBytes", b_CMBlockBufferReplaceDataBytes),
    BFN("_CMAudioFormatDescriptionCreate", b_CMAudioFormatDescriptionCreate),
    BFN("_CMVideoFormatDescriptionCreateForImageBuffer", b_CMVideoFormatDescriptionCreateForImageBuffer),
    BFN("_CMSampleBufferCreate", b_CMSampleBufferCreate),
    BFN("_CMSampleBufferCreateForImageBuffer", b_CMSampleBufferCreateForImageBuffer),
    BFN("_CMAudioSampleBufferCreateWithPacketDescriptions", b_CMAudioSampleBufferCreateWithPacketDescriptions),
    BDATA("_kCMTimeZero", 24, init_time_zero),
    BDATA("_kCMTimeInvalid", 24, init_time_invalid),
    BDATA("_kCMTimeIndefinite", 24, init_time_indefinite),
    BDATA("_kCMTimePositiveInfinity", 24, init_time_positive_infinity),
    BDATA("_kCMTimeNegativeInfinity", 24, init_time_negative_infinity),
    BDATA("_kCMTimeRangeZero", 48, init_range_zero),
    BDATA("_kCMTimeRangeInvalid", 48, init_range_invalid),
};

void bridge_coremedia_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
