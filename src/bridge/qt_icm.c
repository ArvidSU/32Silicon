#include <CoreVideo/CoreVideo.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

#include "carbon_files.h"
#include "cf.h"
#include "qt_rest.h"

enum {
    ICM_MAGIC = 0x53334943,
    KIND_CSESSION = 1,
    KIND_DSESSION,
    KIND_COPTIONS,
    KIND_DOPTIONS,
    KIND_CFRAMEOPTIONS,
    KIND_DFRAMEOPTIONS,
    KIND_FRAME,
    KIND_COMPRESSOR,
    KIND_SOURCE,
    KIND_MULTIPASS,
    KIND_COUNT,
    kICMValidTime_DisplayTimeStampIsValid = 1 << 0,
    kICMValidTime_DisplayDurationIsValid = 1 << 1,
    kICMValidTime_DecodeTimeStampIsValid = 1 << 2,
    kICMValidTime_DecodeDurationIsValid = 1 << 3,
    kICMValidTime_DisplayOffsetIsValid = 1 << 4,
    kICMDecompressionTracking_LastCall = 1 << 0,
    kICMDecompressionTracking_ReleaseSourceData = 1 << 1,
    kICMDecompressionTracking_EmittingFrame = 1 << 2,
    kICMDecompressionTracking_FrameDecoded = 1 << 3,
    kICMSourceTracking_LastCall = 1 << 0,
    kICMSourceTracking_ReleasedPixelBuffer = 1 << 1,
    kICMSourceTracking_FrameWasEncoded = 1 << 2,
    kICMSourceTracking_FrameWasDropped = 1 << 3,
    kICMCompressionPassMode_OutputEncodedFrames = 1 << 0,
    kICMMultiPassStorage_GetFirstTimeStamp = 1,
    kICMMultiPassStorage_GetPreviousTimeStamp = 2,
    kICMMultiPassStorage_GetNextTimeStamp = 3,
    kICMMultiPassStorage_GetLastTimeStamp = 4,
    kICMMultiPassStorage_DoNotDeleteWhenDone = 1 << 0,
    kImageCodecPrepareToCompressFramesSelect = 0x0037,
    kImageCodecEncodeFrameSelect = 0x0038,
    kImageCodecCompleteFrameSelect = 0x0039,
    kImageCodecBeginPassSelect = 0x003A,
    kImageCodecEndPassSelect = 0x003B,
    CLASS_CSESSION = QT_FOURCC('i', 'c', 's', 'e'),
    CLASS_CFRAME = QT_FOURCC('i', 'c', 'f', 'o'),
    CLASS_DSESSION = QT_FOURCC('i', 'c', 'd', 's'),
    CLASS_DOPTIONS = QT_FOURCC('i', 'd', 's', 'o'),
    CLASS_DFRAME = QT_FOURCC('i', 'd', 'f', 'o'),
    codecHighQuality = 0x300,
    kICMFrameType_I = 'I',
    kICMFrameType_P = 'P',
    mediaSampleNotSync = 1 << 0,
    codecNormalQuality = 0x200,
    kQTPropertyClass_ICMCompressionSessionOptions = QT_FOURCC('i', 'c', 's', 'o'),
    kICMCompressionSessionOptionsPropertyID_Quality = QT_FOURCC('q', 'u', 'a', 'l'),
    kICMCompressionSessionOptionsPropertyID_MaxKeyFrameInterval = QT_FOURCC('k', 'y', 'f', 'r'),
};

struct object {
    uint32_t magic;
    int kind;
    int refs;
    uint32_t handle;
};

struct coptions {
    struct object o;
    uint8_t temporal, reordering, durations, time_changes, async, was_compressed;
    int32_t key_interval, partial_sync, delay_count;
    int64_t delay_time;
    uint32_t compressor, settings, depth, clut, quality;
    int32_t average_rate;
    uint8_t limits[16];
    uint32_t limit_count, max_limits, cpu, multipass;
    uint64_t frame_count;
    int32_t frame_rate;
    uint32_t scaling;
    uint8_t clap[32], pasp[8], fiel[2], ends[2];
    int32_t stretch;
    unsigned dv;
};

struct cframeoptions {
    struct object o;
    uint8_t force_key;
    uint16_t frame_type;
};

struct doptions {
    struct object o;
    uint8_t display_order;
    uint32_t decompressor, accuracy, field_mode, max_buffers;
    uint8_t ahead[16];
    uint32_t aperture;
};

struct dframeoptions {
    struct object o;
    CVPixelBufferRef destination;
};

struct csession {
    struct object o;
    int width, height;
    uint32_t type;
    int32_t scale;
    struct coptions opts;
    uint32_t callback, refcon;
    uint32_t desc;
    void *encoder;
    uint32_t number;
    const void *pool;
    CFDictionaryRef attributes;
    uint32_t pass_mode;
    int has_pass;
    uint32_t guest, compressor, guest_options;
    int opened_guest;
    uint32_t *pending;
    int npending;
    int prepared;
    struct source_frame *held;
    uint32_t emitted;
};

struct compressor_session {
    struct object o;
    struct csession *session;
};

struct source_frame {
    struct object o;
    struct csession *session;
    CVPixelBufferRef pixels;
    int64_t display_time, display_duration;
    int32_t scale;
    uint32_t valid, options, number, tracking, tracking_refcon, refcon;
    int done, busy;
};

struct frame {
    struct object o;
    uint32_t data, size, buffer;
    uint32_t desc;
    uint32_t number;
    int32_t scale;
    uint32_t valid;
    int64_t decode_time, display_time, decode_duration, display_duration;
    uint32_t sample_flags, frame_type;
    uint32_t refcon;
    float similarity;
    uint32_t source;
};

struct dsession {
    struct object o;
    uint32_t desc;
    struct qt_decoder *decoder;
    uint32_t callback, refcon;
    uint8_t display_time[16];
    int32_t direction;
    const void *pool;
    uint32_t context;
};

static int32_t object_count(uint32_t handle, int change);

static const struct handle_class *class_of(int kind)
{
    static struct handle_class classes[KIND_COUNT];
    classes[kind].type = 0x5100 + (uint32_t)kind;
    classes[kind].count = object_count;
    return &classes[kind];
}

static void *new_object(size_t size, int kind)
{
    struct object *o = calloc(1, size);
    o->magic = ICM_MAGIC;
    o->kind = kind;
    o->refs = 1;
    o->handle = handle_for_opaque(o);
    handle_set_class(o->handle, class_of(kind));
    return o;
}

static void *object_of(uint32_t handle, int kind)
{
    struct object *o = handle ? handle_host(handle) : NULL;
    return o && o->magic == ICM_MAGIC && o->kind == kind ? o : NULL;
}

static void release(struct object *o);
struct multipass;
static void destroy_multipass(struct multipass *m);
static void drop_held(struct csession *s);

static void destroy(struct object *o)
{
    if (o->kind == KIND_CSESSION) {
        struct csession *s = (struct csession *)o;
        qt_encode_end(s->encoder);
        if (s->desc) s32_handle_dispose(s->desc);
        if (s->pool) CFRelease(s->pool);
        if (s->attributes) CFRelease(s->attributes);
        if (s->guest && s->opened_guest) qt_close_component(s->guest);
        if (s->compressor) release(object_of(s->compressor, KIND_COMPRESSOR));
        if (s->guest_options) release(object_of(s->guest_options, KIND_COPTIONS));
        drop_held(s);
        for (int k = 0; k < s->npending; ++k) release(object_of(s->pending[k], KIND_SOURCE));
        free(s->pending);
    } else if (o->kind == KIND_DSESSION) {
        struct dsession *s = (struct dsession *)o;
        qt_decoder_close(s->decoder);
        if (s->desc) s32_handle_dispose(s->desc);
        if (s->pool) CFRelease(s->pool);
        if (s->context) qt_toolbox("_QTVisualContextRelease", &s->context, 1);
    } else if (o->kind == KIND_DFRAMEOPTIONS) {
        struct dframeoptions *f = (struct dframeoptions *)o;
        if (f->destination) CVPixelBufferRelease(f->destination);
    } else if (o->kind == KIND_MULTIPASS) {
        destroy_multipass((struct multipass *)o);
    } else if (o->kind == KIND_SOURCE) {
        struct source_frame *f = (struct source_frame *)o;
        if (f->pixels) CVPixelBufferRelease(f->pixels);
        if (f->options) release(object_of(f->options, KIND_CFRAMEOPTIONS));
    } else if (o->kind == KIND_FRAME) {
        struct frame *f = (struct frame *)o;
        if (f->data) gfree(f->data);
        if (f->desc) s32_handle_dispose(f->desc);
    }
    o->magic = 0;
    handle_drop(o->handle);
    free(o);
}

static pthread_mutex_t refs_lock = PTHREAD_MUTEX_INITIALIZER;

static void release(struct object *o)
{
    if (!o) return;
    pthread_mutex_lock(&refs_lock);
    int last = --o->refs <= 0;
    pthread_mutex_unlock(&refs_lock);
    if (last) destroy(o);
}

static uint32_t retain(struct object *o)
{
    if (!o) return 0;
    ++o->refs;
    return o->handle;
}

static int32_t object_count(uint32_t handle, int change)
{
    struct object *o = handle_host(handle);
    if (!o || o->magic != ICM_MAGIC) return 0;
    int32_t count = o->refs + change;
    if (change > 0) retain(o);
    if (change < 0) release(o);
    return count;
}

#define RETAIN_RELEASE(name, kind)                                                                                     \
    BRIDGE(b_##name##Retain) { R32(c, retain(object_of(A(c, 0), kind))); }                                             \
    BRIDGE(b_##name##Release) { release(object_of(A(c, 0), kind)); }                                                   \
    BRIDGE(b_##name##GetTypeID) { R32(c, 0x5100 + kind); }

RETAIN_RELEASE(ICMCompressionSession, KIND_CSESSION)
RETAIN_RELEASE(ICMDecompressionSession, KIND_DSESSION)
RETAIN_RELEASE(ICMCompressionSessionOptions, KIND_COPTIONS)
RETAIN_RELEASE(ICMDecompressionSessionOptions, KIND_DOPTIONS)
RETAIN_RELEASE(ICMCompressionFrameOptions, KIND_CFRAMEOPTIONS)
RETAIN_RELEASE(ICMDecompressionFrameOptions, KIND_DFRAMEOPTIONS)
RETAIN_RELEASE(ICMEncodedFrame, KIND_FRAME)

RETAIN_RELEASE(ICMCompressorSourceFrame, KIND_SOURCE)
RETAIN_RELEASE(ICMMultiPassStorage, KIND_MULTIPASS)

static void default_options(struct coptions *o)
{
    struct object header = o->o;
    memset(o, 0, sizeof(*o));
    o->o = header;
    o->quality = codecNormalQuality;
    o->delay_count = -1;
    o->delay_time = -1;
    o->depth = k24RGBPixelFormat;
    o->stretch = 0x10000;
    o->max_limits = 2;
}

BRIDGE(b_ICMCompressionSessionOptionsCreate)
{
    struct coptions *o = new_object(sizeof(*o), KIND_COPTIONS);
    default_options(o);
    if (A(c, 1)) gw32(A(c, 1), o->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMCompressionSessionOptionsCreateCopy)
{
    struct coptions *from = object_of(A(c, 1), KIND_COPTIONS);
    struct coptions *o = new_object(sizeof(*o), KIND_COPTIONS);
    if (from) {
        struct object header = o->o;
        *o = *from;
        o->o = header;
    } else {
        default_options(o);
    }
    if (A(c, 2)) gw32(A(c, 2), o->o.handle);
    R32(c, noErr);
}

#define OPTION_FLAG(name, field)                                                                                       \
    BRIDGE(b_ICMCompressionSessionOptionsSet##name)                                                                    \
    {                                                                                                                  \
        struct coptions *o = object_of(A(c, 0), KIND_COPTIONS);                                                        \
        if (o) o->field = (uint8_t)A(c, 1) != 0;                                                                       \
        R32(c, o ? noErr : (uint32_t)paramErr);                                                                        \
    }                                                                                                                  \
    BRIDGE(b_ICMCompressionSessionOptionsGet##name)                                                                    \
    {                                                                                                                  \
        struct coptions *o = object_of(A(c, 0), KIND_COPTIONS);                                                        \
        R32(c, o ? (uint32_t)o->field : 0);                                                                            \
    }

OPTION_FLAG(AllowTemporalCompression, temporal)
OPTION_FLAG(AllowFrameReordering, reordering)
OPTION_FLAG(DurationsNeeded, durations)
OPTION_FLAG(AllowFrameTimeChanges, time_changes)

BRIDGE(b_ICMCompressionSessionOptionsSetMaxKeyFrameInterval)
{
    struct coptions *o = object_of(A(c, 0), KIND_COPTIONS);
    if (o) o->key_interval = (int32_t)A(c, 1);
    R32(c, o ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMCompressionSessionOptionsGetMaxKeyFrameInterval)
{
    struct coptions *o = object_of(A(c, 0), KIND_COPTIONS);
    R32(c, o ? (uint32_t)o->key_interval : 0);
}

struct prop {
    uint32_t id, type, size;
    size_t offset;
    int flags;
};

enum { P_RO = 1, P_VAR = 2, P_CF = 4, P_HANDLE = 8 };

#define OPT(id, type, size, field, flags) {id, type, size, offsetof(struct coptions, field), flags}

static const struct prop option_props[] = {
    OPT(QT_FOURCC('p', ' ', 'o', 'k'), QT_PT_BOOL, 1, temporal, 0),
    OPT(QT_FOURCC('b', ' ', 'o', 'k'), QT_PT_BOOL, 1, reordering, 0),
    OPT(QT_FOURCC('n', 'e', 'e', 'd'), QT_PT_BOOL, 1, durations, 0),
    OPT(QT_FOURCC('k', 'y', 'f', 'r'), QT_PT_LONG, 4, key_interval, 0),
    OPT(QT_FOURCC('p', 's', 'f', 'r'), QT_PT_LONG, 4, partial_sync, 0),
    OPT(QT_FOURCC('+', ' ', 'o', 'k'), QT_PT_BOOL, 1, time_changes, 0),
    OPT(QT_FOURCC('a', 's', 'o', 'k'), QT_PT_BOOL, 1, async, 0),
    OPT(QT_FOURCC('c', 'w', 'i', 'n'), QT_PT_LONG, 4, delay_count, 0),
    OPT(QT_FOURCC('c', 'w', 'i', 't'), QT_PT_COMP, 8, delay_time, 0),
    OPT(QT_FOURCC('i', 'm', 'c', 'o'), QT_PT_COMPONENT, 4, compressor, 0),
    OPT(QT_FOURCC('c', 'o', 's', 't'), QT_PT_HANDLE, 4, settings, P_HANDLE),
    OPT(QT_FOURCC('d', 'e', 'e', 'p'), QT_PT_UI32, 4, depth, 0),
    OPT(QT_FOURCC('c', 'l', 'u', 't'), QT_PT_CTAB, 4, clut, P_HANDLE),
    OPT(QT_FOURCC('q', 'u', 'a', 'l'), QT_PT_UI32, 4, quality, 0),
    OPT(QT_FOURCC('a', 'v', 'e', 'r'), QT_PT_LONG, 4, average_rate, 0),
    OPT(QT_FOURCC('h', 'a', 'r', 'd'), QT_FOURCC('h', 'a', 'r', '#'), 16, limits, P_VAR),
    OPT(QT_FOURCC('h', 'a', 'r', '#'), QT_PT_UI32, 4, limit_count, P_RO),
    OPT(QT_FOURCC('m', 'h', 'a', 'r'), QT_PT_UI32, 4, max_limits, P_RO),
    OPT(QT_FOURCC('w', 'a', 's', 'c'), QT_PT_BOOL, 1, was_compressed, 0),
    OPT(QT_FOURCC('c', 'p', 'u', 't'), QT_PT_UI32, 4, cpu, 0),
    OPT(QT_FOURCC('i', 'm', 'p', 's'), QT_PT_PTR, 4, multipass, 0),
    OPT(QT_FOURCC('f', 'r', 'c', 'o'), QT_PT_UI64, 8, frame_count, 0),
    OPT(QT_FOURCC('f', 'r', 'a', 'n'), QT_PT_FIXED, 4, frame_rate, 0),
    OPT(QT_FOURCC('s', 'c', 'a', 'm'), QT_PT_CODE, 4, scaling, 0),
    OPT(QT_FOURCC('c', 'l', 'a', 'p'), QT_PT_STRUCT, 32, clap, 0),
    OPT(QT_FOURCC('p', 'a', 's', 'p'), QT_PT_STRUCT, 8, pasp, 0),
    OPT(QT_FOURCC('f', 'i', 'e', 'l'), QT_PT_STRUCT, 2, fiel, 0),
    OPT(QT_FOURCC('e', 'n', 'd', 's'), QT_PT_STRUCT, 2, ends, 0),
    OPT(QT_FOURCC('e', 'x', 's', 'f'), QT_PT_FIXED, 4, stretch, 0),
};

#define CFO(id, type, size, field, flags) {id, type, size, offsetof(struct cframeoptions, field), flags}

static const struct prop frame_props[] = {
    CFO(QT_FOURCC('k', 'e', 'y', 'f'), QT_PT_BOOL, 1, force_key, 0),
    CFO(QT_FOURCC('f', 'r', 't', 'y'), QT_PT_UI32, 2, frame_type, 0),
};

#define DOPT(id, type, size, field, flags) {id, type, size, offsetof(struct doptions, field), flags}

static const struct prop doption_props[] = {
    DOPT(QT_FOURCC('d', 'o', 'r', 'q'), QT_PT_BOOL, 1, display_order, 0),
    DOPT(QT_FOURCC('i', 'm', 'd', 'c'), QT_PT_COMPONENT, 4, decompressor, 0),
    DOPT(QT_FOURCC('a', 'c', 'u', 'r'), QT_PT_UI32, 4, accuracy, 0),
    DOPT(QT_FOURCC('f', 'i', 'e', 'l'), QT_FOURCC('s', 'h', 'o', 'r'), 4, field_mode, 0),
    DOPT(QT_FOURCC('m', '#', 'b', 'f'), QT_PT_UI32, 4, max_buffers, 0),
    DOPT(QT_FOURCC('f', 'u', 't', 'u'), QT_PT_TIME, 16, ahead, 0),
    DOPT(QT_FOURCC('a', 'p', 'm', 'd'), QT_PT_CODE, 4, aperture, 0),
};

#define DSES(id, type, size, field, flags) {id, type, size, offsetof(struct dsession, field), flags}

static const struct prop dsession_props[] = {
    DSES(QT_FOURCC('n', 's', 't', 'i'), QT_FOURCC('n', 's', 'd', 't'), 16, display_time, 0),
    DSES(QT_FOURCC('n', 's', 'd', 'u'), QT_PT_FIXED, 4, direction, 0),
    DSES(QT_FOURCC('p', 'o', 'o', 'l'), QT_FOURCC('c', 'v', 'p', 'p'), 4, pool, P_RO | P_CF),
    {QT_FOURCC('p', 'l', 's', 'h'), QT_PT_BOOL, 1, 0, P_RO},
};

static const struct prop csession_props[] = {
    {QT_FOURCC('t', 's', 'c', 'l'), QT_FOURCC('t', 's', 'c', 'l'), 4, 0, P_RO},
    {QT_FOURCC('b', 'a', 't', 't'), QT_PT_CF, 4, 0, P_RO | P_CF},
    {QT_FOURCC('p', 'o', 'o', 'l'), QT_PT_CF, 4, 0, P_RO | P_CF},
    {QT_FOURCC('i', 'd', 's', 'c'), QT_PT_HANDLE, 4, 0, P_RO},
};

static const struct prop dframe_props[] = {
    {QT_FOURCC('c', 'v', 'p', 'b'), QT_FOURCC('c', 'v', 'p', 'b'), 4, 0, P_CF},
};

static const struct prop *find_prop(const struct prop *table, size_t n, uint32_t id)
{
    for (size_t k = 0; k < n; ++k)
        if (table[k].id == id) return &table[k];
    return NULL;
}

#define PROPS(table) table, sizeof(table) / sizeof(table[0])

static uint32_t prop_flags(const struct prop *p)
{
    uint32_t f = QT_PF_GET_NOW | ((p->flags & P_RO) ? 0 : QT_PF_SET_NOW);
    if (p->flags & P_CF) f |= QT_PF_CF;
    if (p->flags & P_HANDLE) f |= QT_PF_RELEASE;
    return f;
}

static uint32_t prop_size(const struct prop *p, const void *object)
{
    if (p->id == QT_FOURCC('h', 'a', 'r', 'd')) return 8 * ((const struct coptions *)object)->limit_count;
    return p->size;
}

static int32_t prop_get(const struct prop *p, const void *object, uint32_t size, uint32_t out, uint32_t used)
{
    const uint8_t *field = (const uint8_t *)object + p->offset;
    uint32_t n = prop_size(p, object);
    if (p->flags & P_VAR) return qt_prop_out(size, out, used, field, n, 1);
    return qt_prop_out(size, out, used, field, n, 0);
}

static int32_t prop_set(const struct prop *p, void *object, uint32_t size, uint32_t in)
{
    if (p->flags & P_RO) return kQTPropertyReadOnlyErr;
    if (!in) return paramErr;
    uint8_t *field = (uint8_t *)object + p->offset;
    if (p->id == QT_FOURCC('h', 'a', 'r', 'd')) {
        if (size % 8 || size > 16) return kQTPropertyBadValueSizeErr;
        memset(field, 0, 16);
        memcpy(field, g2h(in), size);
        ((struct coptions *)object)->limit_count = size / 8;
        return noErr;
    }
    if (size != p->size) return kQTPropertyBadValueSizeErr;
    memcpy(field, g2h(in), size);
    if (p->type == QT_PT_BOOL) *field = *field != 0;
    return noErr;
}

static int32_t info_for(const struct prop *table, size_t n, uint32_t cls, uint32_t want_cls, uint32_t id,
                        const void *object, uint32_t type_out, uint32_t size_out, uint32_t flags_out)
{
    const struct prop *p = cls == want_cls ? find_prop(table, n, id) : NULL;
    if (!p) {
        qt_prop_info(type_out, size_out, flags_out, 0, 0, 0);
        return kQTPropertyNotSupportedErr;
    }
    qt_prop_info(type_out, size_out, flags_out, p->type, prop_size(p, object), prop_flags(p));
    return noErr;
}

static int32_t get_for(const struct prop *table, size_t n, uint32_t cls, uint32_t want_cls, uint32_t id,
                       const void *object, uint32_t size, uint32_t out, uint32_t used)
{
    const struct prop *p = cls == want_cls ? find_prop(table, n, id) : NULL;
    if (!p) {
        qt_clear32(used);
        return kQTPropertyNotSupportedErr;
    }
    return prop_get(p, object, size, out, used);
}

static int32_t set_for(const struct prop *table, size_t n, uint32_t cls, uint32_t want_cls, uint32_t id, void *object,
                       uint32_t size, uint32_t in)
{
    const struct prop *p = cls == want_cls ? find_prop(table, n, id) : NULL;
    if (!p) return kQTPropertyNotSupportedErr;
    return prop_set(p, object, size, in);
}

BRIDGE(b_ICMCompressionSessionOptionsSetProperty)
{
    struct coptions *o = object_of(A(c, 0), KIND_COPTIONS);
    if (!o) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (A(c, 1) == kQTPropertyClass_DVCompressor && A(c, 3) >= 1 && A(c, 4)) {
        unsigned bit = A(c, 2) == kDVCompressorPropertyID_AspectRatio16x9   ? QT_DV_WIDE
                       : A(c, 2) == kDVCompressorPropertyID_ProgressiveScan ? QT_DV_PROGRESSIVE
                                                                            : 0;
        o->dv = gr8(A(c, 4)) ? o->dv | bit : o->dv & ~bit;
        R32(c, noErr);
        return;
    }
    int32_t err = set_for(PROPS(option_props), A(c, 1), kQTPropertyClass_ICMCompressionSessionOptions, A(c, 2), o, A(c, 3),
                          A(c, 4));
    if (!err && A(c, 2) == QT_FOURCC('i', 'm', 'c', 'o')) o->dv = qt_codec_dv_flags(o->compressor);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICMCompressionSessionOptionsGetProperty)
{
    struct coptions *o = object_of(A(c, 0), KIND_COPTIONS);
    R32(c, (uint32_t)(o ? get_for(PROPS(option_props), A(c, 1), kQTPropertyClass_ICMCompressionSessionOptions, A(c, 2),
                                  o, A(c, 3), A(c, 4), A(c, 5))
                        : paramErr));
}

BRIDGE(b_ICMCompressionSessionOptionsGetPropertyInfo)
{
    struct coptions *o = object_of(A(c, 0), KIND_COPTIONS);
    R32(c, (uint32_t)(o ? info_for(PROPS(option_props), A(c, 1), kQTPropertyClass_ICMCompressionSessionOptions, A(c, 2),
                                   o, A(c, 3), A(c, 4), A(c, 5))
                        : paramErr));
}

BRIDGE(b_ICMCompressionFrameOptionsSetProperty)
{
    struct cframeoptions *o = object_of(A(c, 0), KIND_CFRAMEOPTIONS);
    R32(c, (uint32_t)(o ? set_for(PROPS(frame_props), A(c, 1), CLASS_CFRAME, A(c, 2), o, A(c, 3), A(c, 4)) : paramErr));
}

BRIDGE(b_ICMCompressionFrameOptionsGetProperty)
{
    struct cframeoptions *o = object_of(A(c, 0), KIND_CFRAMEOPTIONS);
    R32(c, (uint32_t)(o ? get_for(PROPS(frame_props), A(c, 1), CLASS_CFRAME, A(c, 2), o, A(c, 3), A(c, 4), A(c, 5))
                        : paramErr));
}

BRIDGE(b_ICMCompressionFrameOptionsGetPropertyInfo)
{
    struct cframeoptions *o = object_of(A(c, 0), KIND_CFRAMEOPTIONS);
    R32(c, (uint32_t)(o ? info_for(PROPS(frame_props), A(c, 1), CLASS_CFRAME, A(c, 2), o, A(c, 3), A(c, 4), A(c, 5))
                        : paramErr));
}

BRIDGE(b_ICMDecompressionSessionOptionsSetProperty)
{
    struct doptions *o = object_of(A(c, 0), KIND_DOPTIONS);
    R32(c, (uint32_t)(o ? set_for(PROPS(doption_props), A(c, 1), CLASS_DOPTIONS, A(c, 2), o, A(c, 3), A(c, 4)) : paramErr));
}

BRIDGE(b_ICMDecompressionSessionOptionsGetProperty)
{
    struct doptions *o = object_of(A(c, 0), KIND_DOPTIONS);
    R32(c, (uint32_t)(o ? get_for(PROPS(doption_props), A(c, 1), CLASS_DOPTIONS, A(c, 2), o, A(c, 3), A(c, 4), A(c, 5))
                        : paramErr));
}

BRIDGE(b_ICMDecompressionSessionOptionsGetPropertyInfo)
{
    struct doptions *o = object_of(A(c, 0), KIND_DOPTIONS);
    R32(c, (uint32_t)(o ? info_for(PROPS(doption_props), A(c, 1), CLASS_DOPTIONS, A(c, 2), o, A(c, 3), A(c, 4), A(c, 5))
                        : paramErr));
}

BRIDGE(b_ICMDecompressionFrameOptionsSetProperty)
{
    struct dframeoptions *o = object_of(A(c, 0), KIND_DFRAMEOPTIONS);
    if (!o) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (A(c, 1) != CLASS_DFRAME || A(c, 2) != QT_FOURCC('c', 'v', 'p', 'b')) {
        R32(c, (uint32_t)kQTPropertyNotSupportedErr);
        return;
    }
    if (A(c, 3) != 4 || !A(c, 4)) {
        R32(c, (uint32_t)kQTPropertyBadValueSizeErr);
        return;
    }
    CVPixelBufferRef pb = (CVPixelBufferRef)s32_cf_from_guest(gr32(A(c, 4)));
    if (pb && CFGetTypeID(pb) != CVPixelBufferGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (o->destination) CVPixelBufferRelease(o->destination);
    o->destination = pb ? CVPixelBufferRetain(pb) : NULL;
    R32(c, noErr);
}

BRIDGE(b_ICMDecompressionFrameOptionsGetProperty)
{
    struct dframeoptions *o = object_of(A(c, 0), KIND_DFRAMEOPTIONS);
    if (!o) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (A(c, 1) != CLASS_DFRAME || A(c, 2) != QT_FOURCC('c', 'v', 'p', 'b')) {
        qt_clear32(A(c, 5));
        R32(c, (uint32_t)kQTPropertyNotSupportedErr);
        return;
    }
    uint32_t g = o->destination ? s32_cf_to_guest(CVPixelBufferRetain(o->destination)) : 0;
    R32(c, (uint32_t)qt_prop_out(A(c, 3), A(c, 4), A(c, 5), &g, 4, 0));
}

BRIDGE(b_ICMDecompressionFrameOptionsGetPropertyInfo)
{
    struct dframeoptions *o = object_of(A(c, 0), KIND_DFRAMEOPTIONS);
    if (!o) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)info_for(PROPS(dframe_props), A(c, 1), CLASS_DFRAME, A(c, 2), o, A(c, 3), A(c, 4), A(c, 5)));
}

BRIDGE(b_ICMCompressionFrameOptionsCreate)
{
    if (!object_of(A(c, 1), KIND_CSESSION)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct cframeoptions *o = new_object(sizeof(*o), KIND_CFRAMEOPTIONS);
    if (A(c, 2)) gw32(A(c, 2), o->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMCompressionFrameOptionsCreateCopy)
{
    struct cframeoptions *from = object_of(A(c, 1), KIND_CFRAMEOPTIONS);
    struct cframeoptions *o = new_object(sizeof(*o), KIND_CFRAMEOPTIONS);
    if (from) {
        o->force_key = from->force_key;
        o->frame_type = from->frame_type;
    }
    if (A(c, 2)) gw32(A(c, 2), o->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMCompressionFrameOptionsSetForceKeyFrame)
{
    struct cframeoptions *o = object_of(A(c, 0), KIND_CFRAMEOPTIONS);
    if (o) o->force_key = (uint8_t)A(c, 1) != 0;
    R32(c, o ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMCompressionFrameOptionsGetForceKeyFrame)
{
    struct cframeoptions *o = object_of(A(c, 0), KIND_CFRAMEOPTIONS);
    R32(c, o ? (uint32_t)o->force_key : 0);
}

BRIDGE(b_ICMCompressionFrameOptionsSetFrameType)
{
    struct cframeoptions *o = object_of(A(c, 0), KIND_CFRAMEOPTIONS);
    if (o) o->frame_type = (uint16_t)A(c, 1);
    R32(c, o ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMCompressionFrameOptionsGetFrameType)
{
    struct cframeoptions *o = object_of(A(c, 0), KIND_CFRAMEOPTIONS);
    R32(c, o ? o->frame_type : 0);
}

static int32_t prepare(struct csession *s)
{
    if (!s->guest || s->prepared) return noErr;
    s->prepared = 1;
    uint32_t attributes = gcalloc(1, 4);
    const uint32_t args[] = {s->compressor, s->guest_options, s->desc, 0, attributes};
    int32_t err = qt_component_call(s->guest, kImageCodecPrepareToCompressFramesSelect, args, 5);
    CFTypeRef wanted = s32_cf_from_guest(gr32(attributes));
    if (!err && wanted && CFGetTypeID(wanted) == CFDictionaryGetTypeID()) {
        if (s->attributes) CFRelease(s->attributes);
        s->attributes = CFRetain(wanted);
    }
    gfree(attributes);
    return err;
}

static const void *make_pool(int width, int height)
{
    int32_t format = kCVPixelFormatType_32ARGB;
    CFNumberRef f = CFNumberCreate(NULL, kCFNumberSInt32Type, &format), w = CFNumberCreate(NULL, kCFNumberIntType, &width),
                h = CFNumberCreate(NULL, kCFNumberIntType, &height);
    const void *keys[] = {kCVPixelBufferPixelFormatTypeKey, kCVPixelBufferWidthKey, kCVPixelBufferHeightKey};
    const void *values[] = {f, w, h};
    CFDictionaryRef attributes =
        CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CVPixelBufferPoolRef pool = NULL;
    CVPixelBufferPoolCreate(NULL, NULL, attributes, &pool);
    CFRelease(attributes);
    CFRelease(f);
    CFRelease(w);
    CFRelease(h);
    return pool;
}

BRIDGE(b_ICMCompressionSessionCreate)
{
    uint32_t out = A(c, 8), record = A(c, 7);
    if (!out || !record || (int32_t)A(c, 1) <= 0 || (int32_t)A(c, 2) <= 0) {
        if (out) gw32(out, 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t compressor = 0;
    uint32_t args[] = {A(c, 3), 0, 0, 0};
    uint32_t slot = gcalloc(1, 8);
    args[2] = slot;
    args[3] = slot + 4;
    int32_t err = (int32_t)qt_toolbox("_FindCodec", args, 4);
    compressor = gr32(slot);
    gfree(slot);
    if (err || !compressor) {
        gw32(out, 0);
        R32(c, (uint32_t)(err ? err : -8961));
        return;
    }
    struct csession *s = new_object(sizeof(*s), KIND_CSESSION);
    s->width = (int32_t)A(c, 1);
    s->height = (int32_t)A(c, 2);
    s->type = A(c, 3);
    s->scale = (int32_t)A(c, 4) > 0 ? (int32_t)A(c, 4) : 600;
    struct coptions *o = object_of(A(c, 5), KIND_COPTIONS);
    if (o) s->opts = *o;
    else default_options(&s->opts);
    s->callback = gr32(record);
    s->refcon = gr32(record + 4);
    s->desc = s32_handle_new(0, 0);
    uint32_t chosen = s->opts.compressor ? s->opts.compressor : compressor;
    if (qt_component_is_guest(chosen)) {
        s->guest = chosen;
        if (!qt_instance_of(chosen)) {
            uint32_t instance = 0;
            if (qt_open_component(chosen, &instance)) s->guest = 0;
            else s->guest = instance, s->opened_guest = 1;
        }
    }
    if (s->guest) {
        struct compressor_session *cs = new_object(sizeof(*cs), KIND_COMPRESSOR);
        cs->session = s;
        s->compressor = cs->o.handle;
        struct coptions *kept = new_object(sizeof(*kept), KIND_COPTIONS);
        struct object own = kept->o;
        *kept = s->opts;
        kept->o = own;
        s->guest_options = kept->o.handle;
        uint8_t blank[86] = {0};
        qt_handle_set(s->desc, blank, sizeof(blank));
        uint32_t d = gr32(s->desc);
        gw32(d, sizeof(blank));
        gw32(d + 4, s->type);
        gw16(d + 32, (uint16_t)s->width);
        gw16(d + 34, (uint16_t)s->height);
        gw32(d + 36, 72 << 16);
        gw32(d + 40, 72 << 16);
        gw16(d + 48, 1);
        gw16(d + 82, (uint16_t)s->opts.depth);
        gw16(d + 84, 0xffff);
    } else if (s->opts.average_rate > 0 || s->opts.frame_rate > 0) {
        s->encoder = qt_encode_session(s->type, s->width, s->height, s->opts.quality, s->opts.key_interval,
                                       (uint32_t)(s->opts.average_rate > 0 ? s->opts.average_rate : 0),
                                       s->opts.frame_rate / 65536.0, s->opts.dv);
    }
    gw32(out, s->o.handle);
    R32(c, noErr);
}

static CFDictionaryRef pool_attributes(int width, int height)
{
    int32_t format = kCVPixelFormatType_32ARGB;
    CFNumberRef f = CFNumberCreate(NULL, kCFNumberSInt32Type, &format), w = CFNumberCreate(NULL, kCFNumberIntType, &width),
                h = CFNumberCreate(NULL, kCFNumberIntType, &height);
    const void *keys[] = {kCVPixelBufferPixelFormatTypeKey, kCVPixelBufferWidthKey, kCVPixelBufferHeightKey};
    const void *values[] = {f, w, h};
    CFDictionaryRef attributes =
        CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(f);
    CFRelease(w);
    CFRelease(h);
    return attributes;
}

static uint32_t unretained(const void *object) { return object ? s32_cf_to_guest(object) : 0; }

static int32_t csession_property(struct csession *s, uint32_t cls, uint32_t id, uint32_t size, uint32_t out, uint32_t used,
                                 int info, uint32_t type_out, uint32_t flags_out)
{
    const struct prop *p = cls == CLASS_CSESSION ? find_prop(PROPS(csession_props), id) : NULL;
    if (!p) {
        if (info) qt_prop_info(type_out, size, flags_out, 0, 0, 0);
        else qt_clear32(used);
        return kQTPropertyNotSupportedErr;
    }
    int ready = id != QT_FOURCC('i', 'd', 's', 'c') || (s->desc && s32_handle_size(s->desc));
    if (info) {
        qt_prop_info(type_out, size, flags_out, p->type, p->size, ready ? prop_flags(p) : QT_PF_GET_LATER);
        return noErr;
    }
    if (!ready) {
        qt_clear32(used);
        return kQTPropertyAskLaterErr;
    }
    uint32_t value = 0;
    if (id == QT_FOURCC('t', 's', 'c', 'l')) value = (uint32_t)s->scale;
    else if (id == QT_FOURCC('b', 'a', 't', 't')) {
        if (!s->attributes) s->attributes = pool_attributes(s->width, s->height);
        value = unretained(s->attributes);
    } else if (id == QT_FOURCC('p', 'o', 'o', 'l')) {
        if (!s->pool) s->pool = make_pool(s->width, s->height);
        value = unretained(s->pool);
    } else {
        value = s->desc;
    }
    return qt_prop_out(size, out, used, &value, 4, 0);
}

BRIDGE(b_ICMCompressionSessionGetProperty)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    R32(c, (uint32_t)(s ? csession_property(s, A(c, 1), A(c, 2), A(c, 3), A(c, 4), A(c, 5), 0, 0, 0) : paramErr));
}

BRIDGE(b_ICMCompressionSessionGetPropertyInfo)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    R32(c, (uint32_t)(s ? csession_property(s, A(c, 1), A(c, 2), A(c, 4), 0, 0, 1, A(c, 3), A(c, 5)) : paramErr));
}

BRIDGE(b_ICMCompressionSessionSetProperty)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)(A(c, 1) == CLASS_CSESSION && find_prop(PROPS(csession_props), A(c, 2)) ? kQTPropertyReadOnlyErr
                                                                                                : kQTPropertyNotSupportedErr));
}

BRIDGE(b_ICMCompressionSessionSupportsMultiPassEncoding)
{
    if (A(c, 2)) gw32(A(c, 2), kICMCompressionPassMode_OutputEncodedFrames);
    R32(c, 0);
}

BRIDGE(b_ICMCompressionSessionBeginPass)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    if (!s || (!s->guest && s->type != QT_FOURCC('a', 'v', 'c', '1'))) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (s->guest) {
        const uint32_t can[] = {s->guest, kImageCodecBeginPassSelect}, args[] = {A(c, 1), A(c, 2), s->opts.multipass};
        s->prepared = 0;
        int32_t err = prepare(s);
        if (!err) err = qt_toolbox("_ComponentFunctionImplemented", can, 2) ? qt_component_call(s->guest, kImageCodecBeginPassSelect, args, 3) : paramErr;
        if (err) {
            R32(c, (uint32_t)err);
            return;
        }
    }
    s->pass_mode = A(c, 1);
    s->has_pass = 1;
    R32(c, noErr);
}

BRIDGE(b_ICMCompressionSessionEndPass)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    int passing = s && s->has_pass;
    if (passing && s->guest) {
        const uint32_t can[] = {s->guest, kImageCodecEndPassSelect};
        if (qt_toolbox("_ComponentFunctionImplemented", can, 2)) qt_component_call(s->guest, kImageCodecEndPassSelect, NULL, 0);
    }
    if (s) s->has_pass = 0;
    R32(c, passing ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMCompressionSessionProcessBetweenPasses)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    if (A(c, 2)) gw8(A(c, 2), 1);
    if (A(c, 3)) gw32(A(c, 3), kICMCompressionPassMode_OutputEncodedFrames);
    R32(c, s ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMCompressionSessionGetTimeScale)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    R32(c, s ? (uint32_t)s->scale : 0);
}

BRIDGE(b_ICMCompressionSessionGetPixelBufferPool)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    if (s && !s->pool) s->pool = make_pool(s->width, s->height);
    R32(c, s && s->pool ? s32_cf_to_guest(s->pool) : 0);
}

BRIDGE(b_ICMCompressionSessionGetImageDescription)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    if (!s || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    gw32(A(c, 1), s->desc && s32_handle_size(s->desc) ? s->desc : 0);
    R32(c, noErr);
}

static int32_t image_from_buffer(CVPixelBufferRef pb, struct qt_image *out)
{
    memset(out, 0, sizeof(*out));
    OSType format = CVPixelBufferGetPixelFormatType(pb);
    int width = (int)CVPixelBufferGetWidth(pb), height = (int)CVPixelBufferGetHeight(pb);
    if (!qt_image_alloc(out, width, height)) return memFullErr;
    CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    const uint8_t *base = CVPixelBufferGetBaseAddress(pb);
    size_t rb = CVPixelBufferGetBytesPerRow(pb);
    int32_t err = noErr;
    if (!base) err = paramErr;
    for (int y = 0; !err && y < height; ++y) {
        const uint8_t *src = base + rb * (size_t)y;
        uint8_t *d = out->argb + (size_t)out->row_bytes * (size_t)y;
        for (int x = 0; x < width; ++x, d += 4) {
            switch (format) {
            case kCVPixelFormatType_32ARGB:
                memcpy(d, src + 4 * x, 4);
                break;
            case kCVPixelFormatType_32BGRA:
                d[0] = src[4 * x + 3];
                d[1] = src[4 * x + 2];
                d[2] = src[4 * x + 1];
                d[3] = src[4 * x];
                break;
            case kCVPixelFormatType_24RGB:
                d[0] = 255;
                memcpy(d + 1, src + 3 * x, 3);
                break;
            default:
                err = codecUnimpErr;
                break;
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    if (err) qt_image_free(out);
    return err;
}

static void source_tracking(struct source_frame *f, uint32_t flags)
{
    if (!f->tracking || !gr32(f->tracking)) return;
    const uint32_t args[] = {gr32(f->tracking + 4), flags, f->refcon, 0};
    cpu_call(gr32(f->tracking), args, 4);
}

static int emits(const struct csession *s)
{
    return !s->has_pass || (s->pass_mode & kICMCompressionPassMode_OutputEncodedFrames);
}

static void finish_source(struct source_frame *f, uint32_t flags)
{
    if (flags) source_tracking(f, flags);
    f->done = 1;
}

static void end_source(struct csession *s, struct source_frame *f)
{
    source_tracking(f, kICMSourceTracking_LastCall | (f->pixels ? kICMSourceTracking_ReleasedPixelBuffer : 0));
    for (int k = 0; k < s->npending; ++k) {
        if (s->pending[k] != f->o.handle) continue;
        memmove(s->pending + k, s->pending + k + 1, sizeof(*s->pending) * (size_t)(s->npending - k - 1));
        --s->npending;
        if (f->tracking) gfree(f->tracking);
        f->tracking = 0;
        release(&f->o);
        return;
    }
}

static void drop_held(struct csession *s)
{
    if (!s->held) return;
    if (s->held->tracking) gfree(s->held->tracking);
    release(&s->held->o);
    s->held = NULL;
}

static int32_t encode_builtin(struct csession *s, struct source_frame *src)
{
    struct cframeoptions *fo = object_of(src->options, KIND_CFRAMEOPTIONS);
    struct qt_image img;
    int32_t err = image_from_buffer(src->pixels, &img);
    uint8_t *bytes = NULL;
    uint32_t size = 0;
    int sync = 1;
    int key = src->number == 1 || !s->opts.temporal || (fo && fo->force_key) ||
              (s->opts.key_interval > 0 && (src->number - 1) % (uint32_t)s->opts.key_interval == 0);
    int depth = (int)s->opts.depth;
    if (depth == (int)QT_FOURCC('B', 'G', 'R', 'A') || depth == (int)QT_FOURCC('R', 'G', 'B', 'A')) depth = 32;
    if (depth <= 0 || depth > 64) depth = 24;
    if (!err)
        err = qt_encode_image(s->type, &img, depth, s->opts.quality, s->opts.key_interval,
                              s->opts.temporal || qt_is_dv_type(s->type) || s->encoder ? &s->encoder : NULL, key, &bytes,
                              &size, s->desc, &sync, s->opts.dv);
    qt_image_free(&img);
    struct frame *f = NULL;
    if (!err) {
        f = new_object(sizeof(*f), KIND_FRAME);
        f->data = gmalloc(size ? size : 1);
        memcpy(g2h(f->data), bytes, size);
        f->size = f->buffer = size;
        f->desc = qt_handle_from(qt_handle_data(s->desc), s32_handle_size(s->desc));
        f->number = ++s->emitted;
        f->scale = s->scale;
        f->valid = src->valid;
        f->display_time = f->decode_time = src->display_time;
        f->display_duration = f->decode_duration = src->display_duration;
        if (f->valid & kICMValidTime_DisplayTimeStampIsValid) f->valid |= kICMValidTime_DecodeTimeStampIsValid | kICMValidTime_DisplayOffsetIsValid;
        if (f->valid & kICMValidTime_DisplayDurationIsValid) f->valid |= kICMValidTime_DecodeDurationIsValid;
        f->sample_flags = sync ? 0 : mediaSampleNotSync;
        f->frame_type = sync ? kICMFrameType_I : kICMFrameType_P;
        f->refcon = src->refcon;
        source_tracking(src, kICMSourceTracking_FrameWasEncoded);
    }
    free(bytes);
    if (s->callback && emits(s)) {
        const uint32_t args[] = {s->refcon, s->o.handle, (uint32_t)err, f ? f->o.handle : 0, 0};
        int32_t stop = (int32_t)cpu_call(s->callback, args, 5);
        if (!err) err = stop;
    }
    if (f) release(&f->o);
    src->done = 1;
    return err;
}

static int32_t encode(struct csession *s, struct source_frame *f)
{
    f->number = ++s->number;
    s->pending = realloc(s->pending, sizeof(*s->pending) * (size_t)(s->npending + 1));
    s->pending[s->npending++] = f->o.handle;
    ++f->o.refs;
    f->busy = 1;
    int32_t err;
    if (s->guest) {
        const uint32_t args[] = {f->o.handle, 0};
        err = prepare(s);
        if (!err) err = qt_component_call(s->guest, kImageCodecEncodeFrameSelect, args, 2);
    } else {
        err = encode_builtin(s, f);
    }
    f->busy = 0;
    if (f->done || err) end_source(s, f);
    release(&f->o);
    return err;
}

BRIDGE(b_ICMCompressionSessionEncodeFrame)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    CVPixelBufferRef pb = (CVPixelBufferRef)s32_cf_from_guest(A(c, 1));
    if (!s || !pb || CFGetTypeID(pb) != CVPixelBufferGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct source_frame *f = new_object(sizeof(*f), KIND_SOURCE), *held = s->held;
    f->session = s;
    f->pixels = CVPixelBufferRetain(pb);
    f->display_time = (int64_t)AQ(c, 2);
    f->display_duration = (int64_t)AQ(c, 4);
    f->scale = s->scale;
    f->valid = A(c, 6) & (kICMValidTime_DisplayTimeStampIsValid | kICMValidTime_DisplayDurationIsValid);
    f->options = retain(object_of(A(c, 7), KIND_CFRAMEOPTIONS));
    f->tracking = A(c, 8) ? gmemdup(g2h(A(c, 8)), 8) : 0;
    f->refcon = A(c, 9);
    int32_t err = noErr;
    s->held = NULL;
    if (held) {
        if (f->display_time > held->display_time) {
            held->display_duration = f->display_time - held->display_time;
            held->valid |= kICMValidTime_DisplayDurationIsValid;
        }
        err = encode(s, held);
    }
    if (s->opts.durations && f->valid == kICMValidTime_DisplayTimeStampIsValid) {
        s->held = f;
    } else {
        int32_t second = encode(s, f);
        if (!err) err = second;
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICMCompressionSessionCompleteFrames)
{
    struct csession *s = object_of(A(c, 0), KIND_CSESSION);
    if (!s) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t err = noErr;
    int all = (uint8_t)A(c, 1) != 0;
    int64_t until = (int64_t)AQ(c, 2), next = (int64_t)AQ(c, 4);
    if (s->held && (all || s->held->display_time <= until)) {
        struct source_frame *held = s->held;
        s->held = NULL;
        if (next > held->display_time) {
            held->display_duration = next - held->display_time;
            held->valid |= kICMValidTime_DisplayDurationIsValid;
        }
        err = encode(s, held);
    }
    while (s->guest && s->npending && !err) {
        struct source_frame *f = object_of(s->pending[0], KIND_SOURCE);
        if (!f || (!all && f->display_time > until)) break;
        const uint32_t args[] = {f->o.handle, 0};
        ++f->o.refs;
        f->busy = 1;
        err = qt_component_call(s->guest, kImageCodecCompleteFrameSelect, args, 2);
        f->busy = 0;
        if (s->npending && s->pending[0] == f->o.handle) end_source(s, f);
        release(&f->o);
    }
    R32(c, (uint32_t)err);
}

static struct csession *compressor_session(uint32_t h)
{
    struct compressor_session *cs = object_of(h, KIND_COMPRESSOR);
    return cs ? cs->session : NULL;
}

BRIDGE(b_ICMEncodedFrameCreateMutable)
{
    struct csession *s = compressor_session(A(c, 0));
    struct source_frame *src = object_of(A(c, 1), KIND_SOURCE);
    uint32_t out = A(c, 3);
    if (out) gw32(out, 0);
    if (!s || !src || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct frame *f = new_object(sizeof(*f), KIND_FRAME);
    f->buffer = A(c, 2);
    f->data = gcalloc(1, f->buffer ? f->buffer : 1);
    f->desc = qt_handle_from(qt_handle_data(s->desc), s32_handle_size(s->desc));
    f->size = f->buffer;
    f->similarity = -1;
    f->scale = s->scale;
    f->display_time = src->display_time;
    f->display_duration = src->display_duration;
    f->valid = src->valid & (kICMValidTime_DisplayTimeStampIsValid | kICMValidTime_DisplayDurationIsValid);
    f->refcon = src->refcon;
    f->source = src->o.handle;
    gw32(out, f->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMCompressorSessionEmitEncodedFrame)
{
    struct csession *s = compressor_session(A(c, 0));
    struct frame *f = object_of(A(c, 1), KIND_FRAME);
    int32_t n = (int32_t)A(c, 2);
    uint32_t list = A(c, 3);
    if (!s || !f || n < 0 || (n && !list) || (n > 1 && !s->opts.time_changes)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    f->number = ++s->emitted;
    struct source_frame *first = object_of(f->source, KIND_SOURCE);
    if (first && !(f->valid & kICMValidTime_DecodeTimeStampIsValid)) {
        f->decode_time = first->display_time;
        f->valid |= kICMValidTime_DecodeTimeStampIsValid | kICMValidTime_DisplayOffsetIsValid;
    }
    if (first && !(f->valid & kICMValidTime_DecodeDurationIsValid)) {
        f->decode_duration = first->display_duration;
        f->valid |= kICMValidTime_DecodeDurationIsValid;
    }
    for (int32_t k = 0; k < n; ++k) {
        struct source_frame *src = object_of(gr32(list + 4 * (uint32_t)k), KIND_SOURCE);
        if (src) finish_source(src, kICMSourceTracking_FrameWasEncoded);
    }
    int32_t err = noErr;
    if (s->callback && emits(s)) {
        const uint32_t args[] = {s->refcon, s->o.handle, noErr, f->o.handle, 0};
        err = (int32_t)cpu_call(s->callback, args, 5);
    }
    for (int32_t k = 0; k < n; ++k) {
        struct source_frame *src = object_of(gr32(list + 4 * (uint32_t)k), KIND_SOURCE);
        if (src && !src->busy) end_source(s, src);
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICMCompressorSessionDropFrame)
{
    struct csession *s = compressor_session(A(c, 0));
    struct source_frame *src = object_of(A(c, 1), KIND_SOURCE);
    if (!s || !src) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    finish_source(src, kICMSourceTracking_FrameWasDropped);
    if (!src->busy) end_source(s, src);
    R32(c, noErr);
}

BRIDGE(b_ICMCompressorSourceFrameDetachPixelBuffer)
{
    struct source_frame *f = object_of(A(c, 0), KIND_SOURCE);
    if (!f) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (f->pixels) {
        CVPixelBufferRelease(f->pixels);
        f->pixels = NULL;
        source_tracking(f, kICMSourceTracking_ReleasedPixelBuffer);
    }
    R32(c, noErr);
}

BRIDGE(b_ICMCompressorSourceFrameGetPixelBuffer)
{
    struct source_frame *f = object_of(A(c, 0), KIND_SOURCE);
    R32(c, f && f->pixels ? s32_cf_to_guest(f->pixels) : 0);
}

BRIDGE(b_ICMCompressorSourceFrameGetDisplayNumber)
{
    struct source_frame *f = object_of(A(c, 0), KIND_SOURCE);
    R32(c, f ? f->number : 0);
}

BRIDGE(b_ICMCompressorSourceFrameGetDisplayTimeStampAndDuration)
{
    struct source_frame *f = object_of(A(c, 0), KIND_SOURCE);
    if (A(c, 1)) gw64(A(c, 1), f ? (uint64_t)f->display_time : 0);
    if (A(c, 2)) gw64(A(c, 2), f ? (uint64_t)f->display_duration : 0);
    if (A(c, 3)) gw32(A(c, 3), f ? (uint32_t)f->scale : 0);
    if (A(c, 4)) gw32(A(c, 4), f ? f->valid : 0);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMCompressorSourceFrameGetFrameOptions)
{
    struct source_frame *f = object_of(A(c, 0), KIND_SOURCE);
    R32(c, f ? f->options : 0);
}

BRIDGE(b_ICMEncodedFrameSetSimilarity)
{
    struct frame *f = object_of(A(c, 0), KIND_FRAME);
    if (f) f->similarity = AF(c, 1);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

static struct frame *frame_arg(struct gcall *c) { return object_of(A(c, 0), KIND_FRAME); }

BRIDGE(b_ICMEncodedFrameGetDataPtr)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->data : 0);
}

BRIDGE(b_ICMEncodedFrameGetBufferSize)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->buffer : 0);
}

BRIDGE(b_ICMEncodedFrameGetDataSize)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->size : 0);
}

BRIDGE(b_ICMEncodedFrameSetDataSize)
{
    struct frame *f = frame_arg(c);
    if (f && A(c, 1) <= f->buffer) f->size = A(c, 1);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMEncodedFrameGetDecodeNumber)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->number : 0);
}

BRIDGE(b_ICMEncodedFrameGetTimeScale)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? (uint32_t)f->scale : 0);
}

BRIDGE(b_ICMEncodedFrameGetImageDescription)
{
    struct frame *f = frame_arg(c);
    if (A(c, 1)) gw32(A(c, 1), f ? f->desc : 0);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMEncodedFrameGetValidTimeFlags)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->valid : 0);
}

#define FRAME_TIME(name, field, flag)                                                                                        \
    BRIDGE(b_ICMEncodedFrameGet##name)                                                                                 \
    {                                                                                                                  \
        struct frame *f = frame_arg(c);                                                                                \
        R64(c, f ? (uint64_t)f->field : 0);                                                                            \
    }                                                                                                                  \
    BRIDGE(b_ICMEncodedFrameSet##name)                                                                                 \
    {                                                                                                                  \
        struct frame *f = frame_arg(c);                                                                                \
        if (f) f->field = (int64_t)AQ(c, 1);                                                                           \
        if (f) f->valid |= flag;                                                                                       \
        if (f && (f->valid & 5) == 5) f->valid |= kICMValidTime_DisplayOffsetIsValid;                                  \
        R32(c, f ? noErr : (uint32_t)paramErr);                                                                        \
    }

FRAME_TIME(DecodeTimeStamp, decode_time, kICMValidTime_DecodeTimeStampIsValid)
FRAME_TIME(DisplayTimeStamp, display_time, kICMValidTime_DisplayTimeStampIsValid)
FRAME_TIME(DecodeDuration, decode_duration, kICMValidTime_DecodeDurationIsValid)
FRAME_TIME(DisplayDuration, display_duration, kICMValidTime_DisplayDurationIsValid)

BRIDGE(b_ICMEncodedFrameGetDisplayOffset)
{
    struct frame *f = frame_arg(c);
    R64(c, f ? (uint64_t)(f->display_time - f->decode_time) : 0);
}

BRIDGE(b_ICMEncodedFrameSetValidTimeFlags)
{
    struct frame *f = frame_arg(c);
    if (f) f->valid = A(c, 1);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMEncodedFrameGetMediaSampleFlags)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->sample_flags : 0);
}

BRIDGE(b_ICMEncodedFrameSetMediaSampleFlags)
{
    struct frame *f = frame_arg(c);
    if (f) f->sample_flags = A(c, 1);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMEncodedFrameGetFrameType)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->frame_type : 0);
}

BRIDGE(b_ICMEncodedFrameSetFrameType)
{
    struct frame *f = frame_arg(c);
    if (f) f->frame_type = (uint16_t)A(c, 1);
    R32(c, f ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMEncodedFrameGetSimilarity)
{
    struct frame *f = frame_arg(c);
    RD(c, f ? f->similarity : -1.0f);
}

BRIDGE(b_ICMEncodedFrameGetSourceFrameRefCon)
{
    struct frame *f = frame_arg(c);
    R32(c, f ? f->refcon : 0);
}

BRIDGE(b_AddMediaSampleFromEncodedFrame)
{
    struct frame *f = object_of(A(c, 1), KIND_FRAME);
    if (!f) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t data = qt_handle_from(g2h(f->data), f->size);
    uint32_t time = gcalloc(1, 4);
    int64_t duration = f->valid & kICMValidTime_DecodeDurationIsValid    ? f->decode_duration
                       : f->valid & kICMValidTime_DisplayDurationIsValid ? f->display_duration
                                                                         : 1;
    const uint32_t args[] = {A(c, 0), data, 0, f->size, (uint32_t)(duration > 0 ? duration : 1), f->desc, 1, f->sample_flags, time};
    int32_t err = (int32_t)qt_toolbox("_AddMediaSample", args, 9);
    if (A(c, 2)) gw64(A(c, 2), (uint64_t)(int64_t)(int32_t)gr32(time));
    gfree(time);
    s32_handle_dispose(data);
    R32(c, (uint32_t)err);
}

static void default_doptions(struct doptions *o)
{
    o->display_order = 1;
    o->accuracy = codecNormalQuality;
    o->aperture = QT_FOURCC('c', 'l', 'e', 'a');
}

BRIDGE(b_ICMDecompressionSessionOptionsCreate)
{
    struct doptions *o = new_object(sizeof(*o), KIND_DOPTIONS);
    default_doptions(o);
    if (A(c, 1)) gw32(A(c, 1), o->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMDecompressionSessionOptionsCreateCopy)
{
    struct doptions *from = object_of(A(c, 1), KIND_DOPTIONS);
    struct doptions *o = new_object(sizeof(*o), KIND_DOPTIONS);
    if (from) {
        struct object header = o->o;
        *o = *from;
        o->o = header;
    } else {
        default_doptions(o);
    }
    if (A(c, 2)) gw32(A(c, 2), o->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMDecompressionFrameOptionsCreate)
{
    struct dframeoptions *o = new_object(sizeof(*o), KIND_DFRAMEOPTIONS);
    if (A(c, 1)) gw32(A(c, 1), o->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMDecompressionFrameOptionsCreateCopy)
{
    struct dframeoptions *from = object_of(A(c, 1), KIND_DFRAMEOPTIONS);
    struct dframeoptions *o = new_object(sizeof(*o), KIND_DFRAMEOPTIONS);
    if (from && from->destination) o->destination = CVPixelBufferRetain(from->destination);
    if (A(c, 2)) gw32(A(c, 2), o->o.handle);
    R32(c, noErr);
}

static int32_t create_dsession(uint32_t desc, uint32_t record, uint32_t out, uint32_t context)
{
    if (!out || !desc || !gr32(desc) || s32_handle_size(desc) < 86) {
        if (out) gw32(out, 0);
        return paramErr;
    }
    struct qt_decoder *decoder = qt_decoder_open(desc);
    if (!decoder) {
        gw32(out, 0);
        return codecUnimpErr;
    }
    struct dsession *s = new_object(sizeof(*s), KIND_DSESSION);
    s->desc = qt_handle_from(qt_handle_data(desc), s32_handle_size(desc));
    s->decoder = decoder;
    s->direction = 0x10000;
    if (record) {
        s->callback = gr32(record);
        s->refcon = gr32(record + 4);
    }
    if (context) s->context = qt_toolbox("_QTVisualContextRetain", &context, 1);
    gw32(out, s->o.handle);
    return noErr;
}

BRIDGE(b_ICMDecompressionSessionCreate) { R32(c, (uint32_t)create_dsession(A(c, 1), A(c, 4), A(c, 5), 0)); }

BRIDGE(b_ICMDecompressionSessionCreateForVisualContext)
{
    if (!A(c, 3)) {
        if (A(c, 5)) gw32(A(c, 5), 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    R32(c, (uint32_t)create_dsession(A(c, 1), A(c, 4), A(c, 5), A(c, 3)));
}

static int32_t dsession_property(struct dsession *s, uint32_t cls, uint32_t id, uint32_t size, uint32_t out, uint32_t used)
{
    const struct prop *p = cls == CLASS_DSESSION ? find_prop(PROPS(dsession_props), id) : NULL;
    if (!p) {
        qt_clear32(used);
        return kQTPropertyNotSupportedErr;
    }
    if (id == QT_FOURCC('p', 'l', 's', 'h')) {
        uint8_t yes = 1;
        return qt_prop_out(size, out, used, &yes, 1, 0);
    }
    if (id == QT_FOURCC('p', 'o', 'o', 'l')) {
        uint32_t d = gr32(s->desc);
        if (!s->pool) s->pool = make_pool((int16_t)gr16(d + 32), (int16_t)gr16(d + 34));
        uint32_t value = unretained(s->pool);
        return qt_prop_out(size, out, used, &value, 4, 0);
    }
    return prop_get(p, s, size, out, used);
}

BRIDGE(b_ICMDecompressionSessionGetProperty)
{
    struct dsession *s = object_of(A(c, 0), KIND_DSESSION);
    R32(c, (uint32_t)(s ? dsession_property(s, A(c, 1), A(c, 2), A(c, 3), A(c, 4), A(c, 5)) : paramErr));
}

BRIDGE(b_ICMDecompressionSessionGetPropertyInfo)
{
    struct dsession *s = object_of(A(c, 0), KIND_DSESSION);
    R32(c, (uint32_t)(s ? info_for(PROPS(dsession_props), A(c, 1), CLASS_DSESSION, A(c, 2), s, A(c, 3), A(c, 4), A(c, 5))
                        : paramErr));
}

BRIDGE(b_ICMDecompressionSessionSetProperty)
{
    struct dsession *s = object_of(A(c, 0), KIND_DSESSION);
    R32(c, (uint32_t)(s ? set_for(PROPS(dsession_props), A(c, 1), CLASS_DSESSION, A(c, 2), s, A(c, 3), A(c, 4)) : paramErr));
}

BRIDGE(b_ICMDecompressionSessionSetNonScheduledDisplayTime)
{
    struct dsession *s = object_of(A(c, 0), KIND_DSESSION);
    if (s) {
        int64_t t = (int64_t)AQ(c, 1);
        uint32_t scale = A(c, 3), flags = A(c, 4);
        memcpy(s->display_time, &t, 8);
        memcpy(s->display_time + 8, &scale, 4);
        memcpy(s->display_time + 12, &flags, 4);
    }
    R32(c, s ? noErr : (uint32_t)paramErr);
}

BRIDGE(b_ICMDecompressionSessionSetNonScheduledDisplayDirection)
{
    struct dsession *s = object_of(A(c, 0), KIND_DSESSION);
    if (s) s->direction = (int32_t)A(c, 1);
    R32(c, s ? noErr : (uint32_t)paramErr);
}

static int32_t into_buffer(CVPixelBufferRef pb, const struct qt_image *img)
{
    OSType format = CVPixelBufferGetPixelFormatType(pb);
    if ((format != kCVPixelFormatType_32ARGB && format != kCVPixelFormatType_32BGRA) ||
        (int)CVPixelBufferGetWidth(pb) != img->width || (int)CVPixelBufferGetHeight(pb) != img->height)
        return paramErr;
    CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *base = CVPixelBufferGetBaseAddress(pb);
    size_t rb = CVPixelBufferGetBytesPerRow(pb);
    for (int y = 0; base && y < img->height; ++y) {
        const uint8_t *s = img->argb + (size_t)img->row_bytes * (size_t)y;
        uint8_t *d = base + rb * (size_t)y;
        for (int x = 0; x < img->width; ++x) {
            if (format == kCVPixelFormatType_32ARGB) {
                memcpy(d + 4 * x, s + 4 * x, 4);
            } else {
                d[4 * x] = s[4 * x + 3];
                d[4 * x + 1] = s[4 * x + 2];
                d[4 * x + 2] = s[4 * x + 1];
                d[4 * x + 3] = s[4 * x];
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
    return base ? noErr : paramErr;
}

static CVPixelBufferRef buffer_from_image(const struct qt_image *img)
{
    CVPixelBufferRef pb = NULL;
    if (CVPixelBufferCreate(NULL, (size_t)img->width, (size_t)img->height, kCVPixelFormatType_32ARGB, NULL, &pb) || !pb)
        return NULL;
    CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *base = CVPixelBufferGetBaseAddress(pb);
    size_t rb = CVPixelBufferGetBytesPerRow(pb);
    for (int y = 0; y < img->height; ++y)
        memcpy(base + rb * (size_t)y, img->argb + (size_t)img->row_bytes * (size_t)y, (size_t)img->width * 4);
    CVPixelBufferUnlockBaseAddress(pb, 0);
    return pb;
}

BRIDGE(b_ICMDecompressionSessionDecodeFrame)
{
    struct dsession *s = object_of(A(c, 0), KIND_DSESSION);
    if (!s || !A(c, 1)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t time = A(c, 4), refcon = A(c, 5);
    struct dframeoptions *fo = object_of(A(c, 3), KIND_DFRAMEOPTIONS);
    struct qt_image img;
    int32_t err = qt_decoder_decode(s->decoder, g2h(A(c, 1)), A(c, 2), &img);
    int decoded = !err;
    CVPixelBufferRef pb = NULL;
    if (!err && fo && fo->destination) {
        err = into_buffer(fo->destination, &img);
        if (!err) pb = CVPixelBufferRetain(fo->destination);
    } else if (!err) {
        pb = buffer_from_image(&img);
    }
    if (!err && !pb) err = memFullErr;
    if (s->callback) {
        int64_t display = time ? (int64_t)gr64(time) : 0, duration = time ? (int32_t)gr32(time + 16) : 0;
        uint32_t valid = time ? kICMValidTime_DisplayTimeStampIsValid | kICMValidTime_DisplayDurationIsValid : 0;
        uint32_t flags = kICMDecompressionTracking_LastCall | kICMDecompressionTracking_ReleaseSourceData |
                         (pb ? kICMDecompressionTracking_EmittingFrame | kICMDecompressionTracking_FrameDecoded : 0);
        const uint32_t args[] = {s->refcon,
                                 (uint32_t)err,
                                 flags,
                                 pb ? s32_cf_to_guest(pb) : 0,
                                 (uint32_t)display,
                                 (uint32_t)((uint64_t)display >> 32),
                                 (uint32_t)duration,
                                 (uint32_t)((uint64_t)duration >> 32),
                                 valid,
                                 0,
                                 refcon};
        cpu_call(s->callback, args, 11);
    }
    if (!err && s->context) qt_visual_context_put(s->context, &img);
    if (decoded) qt_image_free(&img);
    if (pb) CVPixelBufferRelease(pb);
    R32(c, (uint32_t)err);
}

BRIDGE(b_ICMDecompressionSessionNoOp) { R32(c, object_of(A(c, 0), KIND_DSESSION) ? noErr : (uint32_t)paramErr); }

struct mp_entry {
    int64_t time;
    int32_t index;
    uint8_t *bytes;
    uint32_t size;
};

struct multipass {
    struct object o;
    struct mp_entry *entries;
    int count;
    char path[1024];
    int keep, has_file, has_callbacks;
    uint32_t refcon, set, get, copy, done;
};

static void mp_save(struct multipass *m)
{
    if (!m->has_file) return;
    int fd = open(m->path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    for (int k = 0; k < m->count; ++k) {
        uint8_t header[16];
        qt_put64(header, (uint64_t)m->entries[k].time);
        qt_put32(header + 8, (uint32_t)m->entries[k].index);
        qt_put32(header + 12, m->entries[k].size);
        if (write(fd, header, 16) != 16 || write(fd, m->entries[k].bytes, m->entries[k].size) != (ssize_t)m->entries[k].size)
            break;
    }
    close(fd);
}

static void destroy_multipass(struct multipass *m)
{
    if (m->has_callbacks && m->done) cpu_call(m->done, &m->refcon, 1);
    for (int k = 0; k < m->count; ++k) free(m->entries[k].bytes);
    free(m->entries);
    if (m->has_file && !m->keep) unlink(m->path);
}

BRIDGE(b_ICMMultiPassStorageCreateWithTemporaryFile)
{
    uint32_t dir = A(c, 1), name = A(c, 2), flags = A(c, 3), out = A(c, 4);
    if (out) gw32(out, 0);
    if (!out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    const char *base = dir ? s32_fsref_path(dir) : NULL;
    if (!base || !*base) base = getenv("TMPDIR");
    if (!base || !*base) base = "/tmp";
    char file[512] = "";
    CFStringRef cfname = name ? (CFStringRef)s32_cf_from_guest(name) : NULL;
    if (cfname && CFGetTypeID(cfname) == CFStringGetTypeID())
        CFStringGetCString(cfname, file, sizeof(file), kCFStringEncodingUTF8);
    struct multipass *m = new_object(sizeof(*m), KIND_MULTIPASS);
    size_t n = strlen(base);
    const char *slash = n && base[n - 1] == '/' ? "" : "/";
    if (*file) {
        snprintf(m->path, sizeof(m->path), "%s%s%s", base, slash, file);
    } else {
        snprintf(m->path, sizeof(m->path), "%s%sICMMultiPass.XXXXXX", base, slash);
        int fd = mkstemp(m->path);
        if (fd >= 0) close(fd);
    }
    m->has_file = 1;
    m->keep = (flags & kICMMultiPassStorage_DoNotDeleteWhenDone) != 0;
    mp_save(m);
    gw32(out, m->o.handle);
    R32(c, noErr);
}

BRIDGE(b_ICMMultiPassStorageCreateWithCallbacks)
{
    uint32_t cb = A(c, 1), out = A(c, 2);
    if (out) gw32(out, 0);
    if (!cb || !out || gr32(cb) != 1) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    struct multipass *m = new_object(sizeof(*m), KIND_MULTIPASS);
    m->has_callbacks = 1;
    m->refcon = gr32(cb + 4);
    m->set = gr32(cb + 8);
    m->get = gr32(cb + 12);
    m->copy = gr32(cb + 16);
    m->done = gr32(cb + 20);
    gw32(out, m->o.handle);
    R32(c, noErr);
}

static int mp_find(struct multipass *m, int64_t t, int32_t index)
{
    for (int k = 0; k < m->count; ++k)
        if (m->entries[k].time == t && m->entries[k].index == index) return k;
    return -1;
}

BRIDGE(b_ICMMultiPassStorageSetDataAtTimeStamp)
{
    struct multipass *m = object_of(A(c, 0), KIND_MULTIPASS);
    int64_t t = (int64_t)AQ(c, 1);
    int32_t index = (int32_t)A(c, 3);
    uint32_t data = A(c, 4);
    if (!m) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (m->has_callbacks) {
        uint32_t args[5] = {m->refcon, (uint32_t)t, (uint32_t)((uint64_t)t >> 32), (uint32_t)index, data};
        R32(c, m->set ? (uint32_t)cpu_call(m->set, args, 5) : (uint32_t)paramErr);
        return;
    }
    CFDataRef d = data ? (CFDataRef)s32_cf_from_guest(data) : NULL;
    if (d && CFGetTypeID(d) != CFDataGetTypeID()) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int k = mp_find(m, t, index);
    if (k >= 0) {
        free(m->entries[k].bytes);
        m->entries[k] = m->entries[--m->count];
    }
    if (d) {
        m->entries = realloc(m->entries, sizeof(*m->entries) * (size_t)(m->count + 1));
        uint32_t size = (uint32_t)CFDataGetLength(d);
        uint8_t *bytes = malloc(size ? size : 1);
        if (size) memcpy(bytes, CFDataGetBytePtr(d), size);
        m->entries[m->count++] = (struct mp_entry){t, index, bytes, size};
    }
    mp_save(m);
    R32(c, noErr);
}

BRIDGE(b_ICMMultiPassStorageGetTimeStamp)
{
    struct multipass *m = object_of(A(c, 0), KIND_MULTIPASS);
    int64_t from = (int64_t)AQ(c, 1);
    uint32_t step = A(c, 3), out = A(c, 4);
    if (!m || !out) {
        if (out) gw64(out, (uint64_t)-1);
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (m->has_callbacks) {
        uint32_t args[5] = {m->refcon, (uint32_t)from, (uint32_t)((uint64_t)from >> 32), step, out};
        R32(c, m->get ? (uint32_t)cpu_call(m->get, args, 5) : (uint32_t)paramErr);
        return;
    }
    int found = 0;
    int64_t best = -1;
    for (int k = 0; k < m->count; ++k) {
        int64_t t = m->entries[k].time;
        int ok = step == kICMMultiPassStorage_GetFirstTimeStamp || step == kICMMultiPassStorage_GetLastTimeStamp ||
                 (step == kICMMultiPassStorage_GetNextTimeStamp && t > from) ||
                 (step == kICMMultiPassStorage_GetPreviousTimeStamp && t < from);
        if (!ok) continue;
        int better = step == kICMMultiPassStorage_GetFirstTimeStamp || step == kICMMultiPassStorage_GetNextTimeStamp
                         ? t < best
                         : t > best;
        if (!found || better) best = t;
        found = 1;
    }
    gw64(out, (uint64_t)(found ? best : -1));
    R32(c, noErr);
}

BRIDGE(b_ICMMultiPassStorageCopyDataAtTimeStamp)
{
    struct multipass *m = object_of(A(c, 0), KIND_MULTIPASS);
    int64_t t = (int64_t)AQ(c, 1);
    int32_t index = (int32_t)A(c, 3);
    uint32_t out = A(c, 4);
    if (out) gw32(out, 0);
    if (!m || !out) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    if (m->has_callbacks) {
        uint32_t args[5] = {m->refcon, (uint32_t)t, (uint32_t)((uint64_t)t >> 32), (uint32_t)index, out};
        R32(c, m->copy ? (uint32_t)cpu_call(m->copy, args, 5) : (uint32_t)paramErr);
        return;
    }
    int k = mp_find(m, t, index);
    if (k >= 0) {
        CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
        CFDataAppendBytes(d, m->entries[k].bytes, (CFIndex)m->entries[k].size);
        gw32(out, s32_cf_to_guest(d));
    }
    R32(c, noErr);
}

#define RR(name) BFN("_" #name "Retain", b_##name##Retain), BFN("_" #name "Release", b_##name##Release), \
                 BFN("_" #name "GetTypeID", b_##name##GetTypeID)

static const struct bridge_def defs[] = {
    RR(ICMCompressionSession),
    RR(ICMDecompressionSession),
    RR(ICMCompressionSessionOptions),
    RR(ICMDecompressionSessionOptions),
    RR(ICMCompressionFrameOptions),
    RR(ICMDecompressionFrameOptions),
    RR(ICMEncodedFrame),
    RR(ICMCompressorSourceFrame),
    RR(ICMMultiPassStorage),
    BFN("_ICMMultiPassStorageCreateWithTemporaryFile", b_ICMMultiPassStorageCreateWithTemporaryFile),
    BFN("_ICMMultiPassStorageCreateWithCallbacks", b_ICMMultiPassStorageCreateWithCallbacks),
    BFN("_ICMMultiPassStorageSetDataAtTimeStamp", b_ICMMultiPassStorageSetDataAtTimeStamp),
    BFN("_ICMMultiPassStorageGetTimeStamp", b_ICMMultiPassStorageGetTimeStamp),
    BFN("_ICMMultiPassStorageCopyDataAtTimeStamp", b_ICMMultiPassStorageCopyDataAtTimeStamp),
    BFN("_ICMCompressionSessionOptionsGetProperty", b_ICMCompressionSessionOptionsGetProperty),
    BFN("_ICMCompressionSessionOptionsGetPropertyInfo", b_ICMCompressionSessionOptionsGetPropertyInfo),
    BFN("_ICMCompressionFrameOptionsGetProperty", b_ICMCompressionFrameOptionsGetProperty),
    BFN("_ICMCompressionFrameOptionsGetPropertyInfo", b_ICMCompressionFrameOptionsGetPropertyInfo),
    BFN("_ICMCompressionSessionGetProperty", b_ICMCompressionSessionGetProperty),
    BFN("_ICMCompressionSessionGetPropertyInfo", b_ICMCompressionSessionGetPropertyInfo),
    BFN("_ICMDecompressionSessionOptionsGetProperty", b_ICMDecompressionSessionOptionsGetProperty),
    BFN("_ICMDecompressionSessionOptionsGetPropertyInfo", b_ICMDecompressionSessionOptionsGetPropertyInfo),
    BFN("_ICMDecompressionFrameOptionsGetProperty", b_ICMDecompressionFrameOptionsGetProperty),
    BFN("_ICMDecompressionFrameOptionsGetPropertyInfo", b_ICMDecompressionFrameOptionsGetPropertyInfo),
    BFN("_ICMDecompressionSessionGetProperty", b_ICMDecompressionSessionGetProperty),
    BFN("_ICMDecompressionSessionGetPropertyInfo", b_ICMDecompressionSessionGetPropertyInfo),
    BFN("_ICMDecompressionSessionCreateForVisualContext", b_ICMDecompressionSessionCreateForVisualContext),
    BFN("_ICMCompressionSessionSupportsMultiPassEncoding", b_ICMCompressionSessionSupportsMultiPassEncoding),
    BFN("_ICMCompressionSessionBeginPass", b_ICMCompressionSessionBeginPass),
    BFN("_ICMCompressionSessionEndPass", b_ICMCompressionSessionEndPass),
    BFN("_ICMCompressionSessionProcessBetweenPasses", b_ICMCompressionSessionProcessBetweenPasses),
    BFN("_ICMEncodedFrameCreateMutable", b_ICMEncodedFrameCreateMutable),
    BFN("_ICMCompressorSessionEmitEncodedFrame", b_ICMCompressorSessionEmitEncodedFrame),
    BFN("_ICMCompressorSessionDropFrame", b_ICMCompressorSessionDropFrame),
    BFN("_ICMCompressorSourceFrameDetachPixelBuffer", b_ICMCompressorSourceFrameDetachPixelBuffer),
    BFN("_ICMCompressorSourceFrameGetPixelBuffer", b_ICMCompressorSourceFrameGetPixelBuffer),
    BFN("_ICMCompressorSourceFrameGetDisplayNumber", b_ICMCompressorSourceFrameGetDisplayNumber),
    BFN("_ICMCompressorSourceFrameGetDisplayTimeStampAndDuration", b_ICMCompressorSourceFrameGetDisplayTimeStampAndDuration),
    BFN("_ICMCompressorSourceFrameGetFrameOptions", b_ICMCompressorSourceFrameGetFrameOptions),
    BFN("_ICMEncodedFrameSetSimilarity", b_ICMEncodedFrameSetSimilarity),
    BFN("_ICMCompressionSessionOptionsCreate", b_ICMCompressionSessionOptionsCreate),
    BFN("_ICMCompressionSessionOptionsCreateCopy", b_ICMCompressionSessionOptionsCreateCopy),
    BFN("_ICMCompressionSessionOptionsSetAllowTemporalCompression", b_ICMCompressionSessionOptionsSetAllowTemporalCompression),
    BFN("_ICMCompressionSessionOptionsGetAllowTemporalCompression", b_ICMCompressionSessionOptionsGetAllowTemporalCompression),
    BFN("_ICMCompressionSessionOptionsSetAllowFrameReordering", b_ICMCompressionSessionOptionsSetAllowFrameReordering),
    BFN("_ICMCompressionSessionOptionsGetAllowFrameReordering", b_ICMCompressionSessionOptionsGetAllowFrameReordering),
    BFN("_ICMCompressionSessionOptionsSetDurationsNeeded", b_ICMCompressionSessionOptionsSetDurationsNeeded),
    BFN("_ICMCompressionSessionOptionsGetDurationsNeeded", b_ICMCompressionSessionOptionsGetDurationsNeeded),
    BFN("_ICMCompressionSessionOptionsSetAllowFrameTimeChanges", b_ICMCompressionSessionOptionsSetAllowFrameTimeChanges),
    BFN("_ICMCompressionSessionOptionsGetAllowFrameTimeChanges", b_ICMCompressionSessionOptionsGetAllowFrameTimeChanges),
    BFN("_ICMCompressionSessionOptionsSetMaxKeyFrameInterval", b_ICMCompressionSessionOptionsSetMaxKeyFrameInterval),
    BFN("_ICMCompressionSessionOptionsGetMaxKeyFrameInterval", b_ICMCompressionSessionOptionsGetMaxKeyFrameInterval),
    BFN("_ICMCompressionSessionOptionsSetProperty", b_ICMCompressionSessionOptionsSetProperty),
    BFN("_ICMCompressionSessionSetProperty", b_ICMCompressionSessionSetProperty),
    BFN("_ICMCompressionFrameOptionsCreate", b_ICMCompressionFrameOptionsCreate),
    BFN("_ICMCompressionFrameOptionsCreateCopy", b_ICMCompressionFrameOptionsCreateCopy),
    BFN("_ICMCompressionFrameOptionsSetForceKeyFrame", b_ICMCompressionFrameOptionsSetForceKeyFrame),
    BFN("_ICMCompressionFrameOptionsGetForceKeyFrame", b_ICMCompressionFrameOptionsGetForceKeyFrame),
    BFN("_ICMCompressionFrameOptionsSetFrameType", b_ICMCompressionFrameOptionsSetFrameType),
    BFN("_ICMCompressionFrameOptionsGetFrameType", b_ICMCompressionFrameOptionsGetFrameType),
    BFN("_ICMCompressionFrameOptionsSetProperty", b_ICMCompressionFrameOptionsSetProperty),
    BFN("_ICMCompressionSessionCreate", b_ICMCompressionSessionCreate),
    BFN("_ICMCompressionSessionGetTimeScale", b_ICMCompressionSessionGetTimeScale),
    BFN("_ICMCompressionSessionGetPixelBufferPool", b_ICMCompressionSessionGetPixelBufferPool),
    BFN("_ICMCompressionSessionGetImageDescription", b_ICMCompressionSessionGetImageDescription),
    BFN("_ICMCompressionSessionEncodeFrame", b_ICMCompressionSessionEncodeFrame),
    BFN("_ICMCompressionSessionCompleteFrames", b_ICMCompressionSessionCompleteFrames),
    BFN("_ICMEncodedFrameGetDataPtr", b_ICMEncodedFrameGetDataPtr),
    BFN("_ICMEncodedFrameGetBufferSize", b_ICMEncodedFrameGetBufferSize),
    BFN("_ICMEncodedFrameGetDataSize", b_ICMEncodedFrameGetDataSize),
    BFN("_ICMEncodedFrameSetDataSize", b_ICMEncodedFrameSetDataSize),
    BFN("_ICMEncodedFrameGetDecodeNumber", b_ICMEncodedFrameGetDecodeNumber),
    BFN("_ICMEncodedFrameGetTimeScale", b_ICMEncodedFrameGetTimeScale),
    BFN("_ICMEncodedFrameGetImageDescription", b_ICMEncodedFrameGetImageDescription),
    BFN("_ICMEncodedFrameGetValidTimeFlags", b_ICMEncodedFrameGetValidTimeFlags),
    BFN("_ICMEncodedFrameSetValidTimeFlags", b_ICMEncodedFrameSetValidTimeFlags),
    BFN("_ICMEncodedFrameGetDecodeTimeStamp", b_ICMEncodedFrameGetDecodeTimeStamp),
    BFN("_ICMEncodedFrameSetDecodeTimeStamp", b_ICMEncodedFrameSetDecodeTimeStamp),
    BFN("_ICMEncodedFrameGetDisplayTimeStamp", b_ICMEncodedFrameGetDisplayTimeStamp),
    BFN("_ICMEncodedFrameSetDisplayTimeStamp", b_ICMEncodedFrameSetDisplayTimeStamp),
    BFN("_ICMEncodedFrameGetDecodeDuration", b_ICMEncodedFrameGetDecodeDuration),
    BFN("_ICMEncodedFrameSetDecodeDuration", b_ICMEncodedFrameSetDecodeDuration),
    BFN("_ICMEncodedFrameGetDisplayDuration", b_ICMEncodedFrameGetDisplayDuration),
    BFN("_ICMEncodedFrameSetDisplayDuration", b_ICMEncodedFrameSetDisplayDuration),
    BFN("_ICMEncodedFrameGetDisplayOffset", b_ICMEncodedFrameGetDisplayOffset),
    BFN("_ICMEncodedFrameGetMediaSampleFlags", b_ICMEncodedFrameGetMediaSampleFlags),
    BFN("_ICMEncodedFrameSetMediaSampleFlags", b_ICMEncodedFrameSetMediaSampleFlags),
    BFN("_ICMEncodedFrameGetFrameType", b_ICMEncodedFrameGetFrameType),
    BFN("_ICMEncodedFrameSetFrameType", b_ICMEncodedFrameSetFrameType),
    BFN("_ICMEncodedFrameGetSimilarity", b_ICMEncodedFrameGetSimilarity),
    BFN("_ICMEncodedFrameGetSourceFrameRefCon", b_ICMEncodedFrameGetSourceFrameRefCon),
    BFN("_AddMediaSampleFromEncodedFrame", b_AddMediaSampleFromEncodedFrame),
    BFN("_ICMDecompressionSessionOptionsCreate", b_ICMDecompressionSessionOptionsCreate),
    BFN("_ICMDecompressionSessionOptionsCreateCopy", b_ICMDecompressionSessionOptionsCreateCopy),
    BFN("_ICMDecompressionSessionOptionsSetProperty", b_ICMDecompressionSessionOptionsSetProperty),
    BFN("_ICMDecompressionFrameOptionsCreate", b_ICMDecompressionFrameOptionsCreate),
    BFN("_ICMDecompressionFrameOptionsCreateCopy", b_ICMDecompressionFrameOptionsCreateCopy),
    BFN("_ICMDecompressionFrameOptionsSetProperty", b_ICMDecompressionFrameOptionsSetProperty),
    BFN("_ICMDecompressionSessionCreate", b_ICMDecompressionSessionCreate),
    BFN("_ICMDecompressionSessionDecodeFrame", b_ICMDecompressionSessionDecodeFrame),
    BFN("_ICMDecompressionSessionSetProperty", b_ICMDecompressionSessionSetProperty),
    BFN("_ICMDecompressionSessionSetNonScheduledDisplayTime", b_ICMDecompressionSessionSetNonScheduledDisplayTime),
    BFN("_ICMDecompressionSessionSetNonScheduledDisplayDirection", b_ICMDecompressionSessionSetNonScheduledDisplayDirection),
    BFN("_ICMDecompressionSessionFlush", b_ICMDecompressionSessionNoOp),
};

void qt_icm_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
