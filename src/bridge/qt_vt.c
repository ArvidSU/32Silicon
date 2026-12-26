#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <VideoToolbox/VideoToolbox.h>
#include <math.h>
#include <stdlib.h>

#include "qt_internal.h"
#include "qt_oldvideo.h"
#include "qt_sorenson.h"

enum {
    IMAGE_DESC_SIZE = 86,
};

struct qt_vt {
    VTDecompressionSessionRef session;
    CMVideoFormatDescriptionRef format;
    CVImageBufferRef last;
    OSStatus status;
    struct qt_old *old;
    struct qt_sorenson *sorenson;
};

CGColorSpaceRef qt_described_space(const uint8_t *colr, uint32_t size)
{
    CGColorSpaceRef space = NULL;
    if (qt_be32(colr) == QT_FOURCC('p', 'r', 'o', 'f')) {
        CFDataRef data = CFDataCreate(NULL, colr + 4, size - 4);
        space = CGColorSpaceCreateWithICCData(data);
        CFRelease(data);
    } else if (size >= 10 && qt_be32(colr) == QT_FOURCC('n', 'c', 'l', 'c')) {
        int codes[3];
        for (int k = 0; k < 3; ++k) {
            codes[k] = qt_be16(colr + 4 + 2 * k);
            if (!codes[k] || codes[k] == 2) codes[k] = 1;
        }
        const void *keys[] = {kCVImageBufferColorPrimariesKey, kCVImageBufferTransferFunctionKey, kCVImageBufferYCbCrMatrixKey};
        const void *values[] = {CVColorPrimariesGetStringForIntegerCodePoint(codes[0]),
                                CVTransferFunctionGetStringForIntegerCodePoint(codes[1]),
                                CVYCbCrMatrixGetStringForIntegerCodePoint(codes[2])};
        CFDictionaryRef colour = values[0] && values[1] && values[2]
                                     ? CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks,
                                                          &kCFTypeDictionaryValueCallBacks)
                                     : NULL;
        if (colour) {
            space = CVImageBufferCreateColorSpaceFromAttachments(colour);
            CFRelease(colour);
        }
    }
    return space;
}

struct qt_vtenc {
    VTCompressionSessionRef session;
    CMSampleBufferRef last;
    OSStatus status;
    int64_t frames;
    int32_t step;
    int tagged;
    int rle, depth, key_rate, has_before, similarity;
    struct qt_image before;
};

static CFDictionaryRef extension_atoms(const uint8_t *desc, uint32_t size)
{
    CFMutableDictionaryRef atoms =
        CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    uint32_t id = 0;
    int16_t clut = 0;
    memcpy(&id, desc, 4);
    memcpy(&clut, desc + 84, 2);
    if (id > size) id = size;
    uint32_t offset = IMAGE_DESC_SIZE;
    if (clut == 0 && id >= IMAGE_DESC_SIZE + 8) {
        int16_t entries;
        memcpy(&entries, desc + IMAGE_DESC_SIZE + 6, 2);
        offset += 8 + 8 * (uint32_t)(entries + 1);
    }
    while (offset + 8 <= id) {
        uint32_t s = qt_be32(desc + offset), t = qt_be32(desc + offset + 4);
        if (s < 8 || offset + s > id) break;
        char name[5] = {(char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t, 0};
        CFStringRef key = CFStringCreateWithCString(NULL, name, kCFStringEncodingMacRoman);
        CFDataRef value = CFDataCreate(NULL, desc + offset + 8, s - 8);
        if (key && value) CFDictionarySetValue(atoms, key, value);
        if (key) CFRelease(key);
        if (value) CFRelease(value);
        offset += s;
    }
    return atoms;
}

static CMVideoFormatDescriptionRef format_for(uint32_t type, int width, int height, const uint8_t *desc, uint32_t size)
{
    CFMutableDictionaryRef ext =
        CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (desc) {
        CFDictionaryRef atoms = extension_atoms(desc, size);
        if (CFDictionaryGetCount(atoms))
            CFDictionarySetValue(ext, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, atoms);
        CFRelease(atoms);
    }
    CMVideoFormatDescriptionRef format = NULL;
    CMVideoFormatDescriptionCreate(NULL, type, width, height, ext, &format);
    CFRelease(ext);
    return format;
}

static uint32_t vt_type(uint32_t type)
{
    return type == QT_FOURCC('h', 'e', 'v', '1') ? QT_FOURCC('h', 'v', 'c', '1') : type;
}

static CMVideoFormatDescriptionRef format_from_description(uint32_t type, const uint8_t *desc, uint32_t size)
{
    static const uint8_t fields[][2] = {{0, 4},  {8, 4},  {12, 2}, {14, 2}, {16, 2}, {18, 2}, {20, 4}, {24, 4}, {28, 4},
                                        {32, 2}, {34, 2}, {36, 4}, {40, 4}, {44, 4}, {48, 2}, {82, 2}, {84, 2}};
    if (!desc || size < IMAGE_DESC_SIZE) return NULL;
    uint32_t id;
    int16_t clut;
    memcpy(&id, desc, 4);
    memcpy(&clut, desc + 84, 2);
    if (clut == 0 || id < IMAGE_DESC_SIZE) return NULL;
    if (id > size) id = size;
    uint8_t *be = malloc(id);
    memcpy(be, desc, id);
    for (size_t k = 0; k < sizeof(fields) / sizeof(fields[0]); ++k) {
        uint8_t *p = be + fields[k][0];
        if (fields[k][1] == 4) {
            uint32_t v;
            memcpy(&v, desc + fields[k][0], 4);
            qt_put32(p, v);
        } else {
            uint16_t v;
            memcpy(&v, desc + fields[k][0], 2);
            qt_put16(p, v);
        }
    }
    qt_put32(be + 4, vt_type(type));
    CMVideoFormatDescriptionRef format = NULL;
    if (CMVideoFormatDescriptionCreateFromBigEndianImageDescriptionData(NULL, be, id, kCFStringEncodingMacRoman, NULL,
                                                                        &format))
        format = NULL;
    free(be);
    return format;
}

static void decoded(void *refcon, void *frame, OSStatus status, VTDecodeInfoFlags flags, CVImageBufferRef image, CMTime pts,
                    CMTime duration)
{
    struct qt_vt *vt = refcon;
    vt->status = status;
    if (image) {
        if (vt->last) CFRelease(vt->last);
        vt->last = (CVImageBufferRef)CFRetain(image);
    }
}

static CFDictionaryRef argb_attributes(void)
{
    int32_t format = kCVPixelFormatType_32ARGB;
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberSInt32Type, &format);
    const void *keys[] = {kCVPixelBufferPixelFormatTypeKey};
    const void *values[] = {number};
    CFDictionaryRef attributes =
        CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(number);
    return attributes;
}

struct qt_vt *qt_vt_open(uint32_t type, int width, int height, const uint8_t *desc, uint32_t size)
{
    struct qt_vt *vt = calloc(1, sizeof(*vt));
    if (qt_old_knows(type)) {
        vt->old = qt_old_open(type, width, height, desc, size);
        if (vt->old) return vt;
        free(vt);
        return NULL;
    }
    if (qt_sorenson_knows(type)) {
        vt->sorenson = qt_sorenson_open(type, width, height, desc, size);
        if (vt->sorenson) return vt;
        free(vt);
        return NULL;
    }
    CFDictionaryRef attributes = argb_attributes();
    VTDecompressionOutputCallbackRecord callback = {decoded, vt};
    for (int attempt = 0; attempt < 2 && !vt->session; ++attempt) {
        vt->format = attempt ? format_for(vt_type(type), width, height, desc, size)
                             : format_from_description(type, desc, size);
        if (!vt->format) continue;
        OSStatus status = VTDecompressionSessionCreate(NULL, vt->format, NULL, attributes, &callback, &vt->session);
        if (status || !vt->session) {
            vt->session = NULL;
            CFRelease(vt->format);
            vt->format = NULL;
        }
    }
    CFRelease(attributes);
    if (!vt->session) {
        free(vt);
        return NULL;
    }
    return vt;
}

void qt_vt_close(struct qt_vt *vt)
{
    if (!vt) return;
    if (vt->old) {
        qt_old_close(vt->old);
        free(vt);
        return;
    }
    if (vt->sorenson) {
        qt_sorenson_close(vt->sorenson);
        free(vt);
        return;
    }
    VTDecompressionSessionInvalidate(vt->session);
    CFRelease(vt->session);
    CFRelease(vt->format);
    if (vt->last) CFRelease(vt->last);
    free(vt);
}

static CMSampleBufferRef sample_for(CMFormatDescriptionRef format, const uint8_t *data, uint32_t size)
{
    CMBlockBufferRef block = NULL;
    if (CMBlockBufferCreateWithMemoryBlock(NULL, NULL, size, kCFAllocatorDefault, NULL, 0, size, 0, &block) || !block)
        return NULL;
    CMBlockBufferReplaceDataBytes(data, block, 0, size);
    CMSampleBufferRef sample = NULL;
    size_t sizes[1] = {size};
    CMSampleBufferCreateReady(NULL, block, format, 1, 0, NULL, 1, sizes, &sample);
    CFRelease(block);
    return sample;
}

static int32_t copy_buffer(CVImageBufferRef buffer, struct qt_image *out)
{
    if (CFGetTypeID(buffer) != CVPixelBufferGetTypeID()) return codecErr;
    CVPixelBufferRef pb = (CVPixelBufferRef)buffer;
    OSType format = CVPixelBufferGetPixelFormatType(pb);
    if (format != kCVPixelFormatType_32ARGB && format != kCVPixelFormatType_32BGRA) return codecErr;
    int width = (int)CVPixelBufferGetWidth(pb), height = (int)CVPixelBufferGetHeight(pb);
    if (!qt_image_alloc(out, width, height)) return memFullErr;
    CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    const uint8_t *base = CVPixelBufferGetBaseAddress(pb);
    size_t rb = CVPixelBufferGetBytesPerRow(pb);
    for (int y = 0; y < height; ++y) {
        const uint8_t *s = base + rb * (size_t)y;
        uint8_t *d = out->argb + (size_t)out->row_bytes * (size_t)y;
        if (format == kCVPixelFormatType_32ARGB) {
            memcpy(d, s, (size_t)width * 4);
        } else {
            for (int x = 0; x < width; ++x) {
                d[4 * x] = s[4 * x + 3];
                d[4 * x + 1] = s[4 * x + 2];
                d[4 * x + 2] = s[4 * x + 1];
                d[4 * x + 3] = s[4 * x];
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    for (size_t k = 0; k < (size_t)out->row_bytes * (size_t)height; k += 4) out->argb[k] = 255;
    return noErr;
}

int32_t qt_vt_decode(struct qt_vt *vt, const uint8_t *data, uint32_t size, struct qt_image *out)
{
    if (out) memset(out, 0, sizeof(*out));
    if (!vt || !data || !size) return paramErr;
    if (vt->old) return qt_old_decode(vt->old, data, size, out);
    if (vt->sorenson) return qt_sorenson_decode(vt->sorenson, data, size, out);
    CMSampleBufferRef sample = sample_for(vt->format, data, size);
    if (!sample) return memFullErr;
    if (vt->last) CFRelease(vt->last);
    vt->last = NULL;
    vt->status = noErr;
    OSStatus status = VTDecompressionSessionDecodeFrame(vt->session, sample, 0, NULL, NULL);
    VTDecompressionSessionWaitForAsynchronousFrames(vt->session);
    CFRelease(sample);
    if (status || vt->status) return codecBadDataErr;
    if (!out) return noErr;
    if (!vt->last) return codecBadDataErr;
    return copy_buffer(vt->last, out);
}

int qt_vt_can_decode(uint32_t type, int width, int height)
{
    struct qt_vt *vt = qt_vt_open(type, width, height, NULL, 0);
    qt_vt_close(vt);
    return vt != NULL;
}

int qt_vt_can_encode(uint32_t type, int width, int height)
{
    if (type == QT_FOURCC('r', 'l', 'e', ' ')) return 1;
    if (width > 0 && height > 0) {
        VTCompressionSessionRef session = NULL;
        if (VTCompressionSessionCreate(NULL, width, height, type, NULL, NULL, NULL, NULL, NULL, &session) || !session) return 0;
        VTCompressionSessionInvalidate(session);
        CFRelease(session);
        return 1;
    }
    CFArrayRef list = NULL;
    if (VTCopyVideoEncoderList(NULL, &list) || !list) return 0;
    int found = 0;
    for (CFIndex k = 0; k < CFArrayGetCount(list) && !found; ++k) {
        CFDictionaryRef e = CFArrayGetValueAtIndex(list, k);
        CFNumberRef codec = CFDictionaryGetValue(e, kVTVideoEncoderList_CodecType);
        int32_t value = 0;
        if (codec && CFNumberGetValue(codec, kCFNumberSInt32Type, &value) && (uint32_t)value == type) found = 1;
    }
    CFRelease(list);
    return found;
}

static void encoded(void *refcon, void *frame, OSStatus status, VTEncodeInfoFlags flags, CMSampleBufferRef sample)
{
    struct qt_vtenc *e = refcon;
    e->status = status;
    if (sample) {
        if (e->last) CFRelease(e->last);
        e->last = (CMSampleBufferRef)CFRetain(sample);
    }
}

static void set_number(VTCompressionSessionRef session, CFStringRef key, CFNumberType type, const void *value)
{
    CFNumberRef number = CFNumberCreate(NULL, type, value);
    VTSessionSetProperty(session, key, number);
    CFRelease(number);
}

struct qt_vtenc *qt_vtenc_open(uint32_t type, int width, int height, uint32_t quality, int32_t key_rate, unsigned dv,
                               uint32_t data_rate, double fps)
{
    struct qt_vtenc *e = calloc(1, sizeof(*e));
    if (type == QT_FOURCC('r', 'l', 'e', ' ')) {
        e->rle = 1;
        e->depth = 24;
        e->key_rate = key_rate;
        return e;
    }
    if (VTCompressionSessionCreate(NULL, width, height, type, NULL, NULL, NULL, encoded, e, &e->session) || !e->session) {
        free(e);
        return NULL;
    }
    e->step = fps > 0 ? (int32_t)lround(600 / fps) : 1;
    if (e->step < 1) e->step = 1;
    VTSessionSetProperty(e->session, kVTCompressionPropertyKey_RealTime, kCFBooleanFalse);
    VTSessionSetProperty(e->session, kVTCompressionPropertyKey_AllowFrameReordering, kCFBooleanFalse);
    if (data_rate) {
        int64_t bits = (int64_t)data_rate * 8;
        set_number(e->session, kVTCompressionPropertyKey_AverageBitRate, kCFNumberSInt64Type, &bits);
    } else {
        double q = quality >= 0x400 ? 1.0 : quality / 1023.0;
        set_number(e->session, kVTCompressionPropertyKey_Quality, kCFNumberDoubleType, &q);
    }
    if (fps > 0) set_number(e->session, kVTCompressionPropertyKey_ExpectedFrameRate, kCFNumberDoubleType, &fps);
    if (key_rate > 0) set_number(e->session, kVTCompressionPropertyKey_MaxKeyFrameInterval, kCFNumberSInt32Type, &key_rate);
    if (!qt_is_dv_type(type)) {
        e->tagged = 1;
        VTSessionSetProperty(e->session, kVTCompressionPropertyKey_ColorPrimaries,
                             kCVImageBufferColorPrimaries_ITU_R_709_2);
        VTSessionSetProperty(e->session, kVTCompressionPropertyKey_TransferFunction,
                             kCVImageBufferTransferFunction_ITU_R_709_2);
        VTSessionSetProperty(e->session, kVTCompressionPropertyKey_YCbCrMatrix, kCVImageBufferYCbCrMatrix_ITU_R_709_2);
    }
    if (dv & QT_DV_WIDE) VTSessionSetProperty(e->session, kVTCompressionPropertyKey_AspectRatio16x9, kCFBooleanTrue);
    if (dv & QT_DV_PROGRESSIVE) VTSessionSetProperty(e->session, kVTCompressionPropertyKey_ProgressiveScan, kCFBooleanTrue);
    VTCompressionSessionPrepareToEncodeFrames(e->session);
    return e;
}

void qt_vtenc_set_depth(struct qt_vtenc *e, int depth) { e->depth = depth; }

int qt_vtenc_similarity(const struct qt_vtenc *e, int sync) { return e && e->rle ? e->similarity : sync ? 0 : 128; }

void qt_vtenc_close(struct qt_vtenc *e)
{
    if (!e) return;
    if (e->rle) {
        qt_image_free(&e->before);
        free(e);
        return;
    }
    VTCompressionSessionInvalidate(e->session);
    CFRelease(e->session);
    if (e->last) CFRelease(e->last);
    free(e);
}

int32_t qt_vtenc_encode(struct qt_vtenc *e, const struct qt_image *img, int key, uint8_t **data, uint32_t *size,
                        uint8_t **extension, uint32_t *extension_size, uint32_t *extension_type, int *sync)
{
    *data = NULL;
    *size = 0;
    if (extension) *extension = NULL;
    if (e->rle) {
        if (e->key_rate > 0 && e->frames % e->key_rate == 0) key = 1;
        int32_t err = qt_rle_encode(img, key || !e->has_before ? NULL : &e->before, e->depth, data, size, &e->similarity);
        if (err) return err;
        if (sync) *sync = !e->similarity;
        ++e->frames;
        qt_image_free(&e->before);
        e->has_before = qt_image_alloc(&e->before, img->width, img->height);
        for (int y = 0; e->has_before && y < img->height; ++y)
            memcpy(e->before.argb + (size_t)e->before.row_bytes * (size_t)y, img->argb + (size_t)img->row_bytes * (size_t)y, 4 * (size_t)img->width);
        return noErr;
    }
    CVPixelBufferRef pb = NULL;
    if (CVPixelBufferCreate(NULL, (size_t)img->width, (size_t)img->height, kCVPixelFormatType_32BGRA, NULL, &pb) || !pb)
        return memFullErr;
    CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *base = CVPixelBufferGetBaseAddress(pb);
    size_t rb = CVPixelBufferGetBytesPerRow(pb);
    for (int y = 0; y < img->height; ++y) {
        const uint8_t *s = img->argb + (size_t)img->row_bytes * (size_t)y;
        uint8_t *d = base + rb * (size_t)y;
        for (int x = 0; x < img->width; ++x) {
            d[4 * x] = s[4 * x + 3];
            d[4 * x + 1] = s[4 * x + 2];
            d[4 * x + 2] = s[4 * x + 1];
            d[4 * x + 3] = 255;
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
    if (e->tagged) {
        CVBufferSetAttachment(pb, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2,
                              kCVAttachmentMode_ShouldPropagate);
        CVBufferSetAttachment(pb, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2,
                              kCVAttachmentMode_ShouldPropagate);
        CVBufferSetAttachment(pb, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2,
                              kCVAttachmentMode_ShouldPropagate);
    }
    CFDictionaryRef props = NULL;
    if (key) {
        const void *keys[] = {kVTEncodeFrameOptionKey_ForceKeyFrame};
        const void *values[] = {kCFBooleanTrue};
        props = CFDictionaryCreate(NULL, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    if (e->last) CFRelease(e->last);
    e->last = NULL;
    e->status = noErr;
    OSStatus status = VTCompressionSessionEncodeFrame(e->session, pb, CMTimeMake(e->frames++ * e->step, 600), kCMTimeInvalid, props,
                                                      NULL, NULL);
    VTCompressionSessionCompleteFrames(e->session, kCMTimeInvalid);
    if (props) CFRelease(props);
    CFRelease(pb);
    if (status || e->status || !e->last) return codecErr;
    CMBlockBufferRef block = CMSampleBufferGetDataBuffer(e->last);
    size_t n = block ? CMBlockBufferGetDataLength(block) : 0;
    *data = malloc(n ? n : 1);
    if (n) CMBlockBufferCopyDataBytes(block, 0, n, *data);
    *size = (uint32_t)n;
    CFArrayRef attachments = CMSampleBufferGetSampleAttachmentsArray(e->last, false);
    CFDictionaryRef first = attachments && CFArrayGetCount(attachments) ? CFArrayGetValueAtIndex(attachments, 0) : NULL;
    if (sync) *sync = !(first && CFDictionaryGetValue(first, kCMSampleAttachmentKey_NotSync) == kCFBooleanTrue);
    CMFormatDescriptionRef format = CMSampleBufferGetFormatDescription(e->last);
    CFDictionaryRef atoms =
        format ? CMFormatDescriptionGetExtension(format, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms) : NULL;
    CMBlockBufferRef be = NULL;
    if (extension && atoms && CFGetTypeID(atoms) == CFDictionaryGetTypeID() &&
        CMVideoFormatDescriptionCopyAsBigEndianImageDescriptionBlockBuffer(NULL, format, kCFStringEncodingMacRoman, NULL, &be))
        be = NULL;
    if (be) {
        size_t length = CMBlockBufferGetDataLength(be);
        uint8_t *bytes = malloc(length ? length : 1);
        CMBlockBufferCopyDataBytes(be, 0, length, bytes);
        uint32_t id = length >= 4 ? qt_be32(bytes) : 0;
        if (id > length) id = (uint32_t)length;
        if (id > IMAGE_DESC_SIZE && qt_be16(bytes + 84) != 0) {
            *extension_size = id - IMAGE_DESC_SIZE;
            *extension = malloc(*extension_size);
            memcpy(*extension, bytes + IMAGE_DESC_SIZE, *extension_size);
            *extension_type = 0;
        }
        free(bytes);
        CFRelease(be);
    }
    return noErr;
}
