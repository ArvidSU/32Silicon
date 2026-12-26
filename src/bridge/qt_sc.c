#include "qt_internal.h"

#include <stdio.h>
#include <stdlib.h>

enum {
    StandardCompressionType = QT_FOURCC('s', 'c', 'd', 'i'),
    StandardCompressionSubType = QT_FOURCC('i', 'm', 'a', 'g'),
    StandardCompressionSubTypeSound = QT_FOURCC('s', 'o', 'u', 'n'),
    StandardCompressionSubTypeAudio = QT_FOURCC('a', 'u', 'd', 'i'),
    SeqGrabComponentType = QT_FOURCC('b', 'a', 'r', 'g'),
    scSpatialSettingsType = QT_FOURCC('s', 'p', 't', 'l'),
    scTemporalSettingsType = QT_FOURCC('t', 'p', 'r', 'l'),
    scDataRateSettingsType = QT_FOURCC('d', 'r', 'a', 't'),
    scColorTableType = QT_FOURCC('c', 'l', 'u', 't'),
    scPreferenceFlagsType = QT_FOURCC('p', 'r', 'e', 'f'),
    scSequenceIDType = QT_FOURCC('s', 'e', 'q', 'u'),
    scWindowPositionType = QT_FOURCC('w', 'n', 'd', 'w'),
    scCodecFlagsType = QT_FOURCC('c', 'f', 'l', 'g'),
    scForceKeyValueType = QT_FOURCC('k', 's', 'i', 'm'),
    scCompressionListType = QT_FOURCC('c', 't', 'y', 'l'),
    scCodecManufacturerType = QT_FOURCC('c', 'm', 'f', 'r'),
    scSoundCompressionType = QT_FOURCC('s', 's', 'c', 't'),
    scSoundSampleRateType = QT_FOURCC('s', 's', 'r', 't'),
    scSoundSampleSizeType = QT_FOURCC('s', 's', 's', 's'),
    scSoundChannelCountType = QT_FOURCC('s', 's', 'c', 'c'),
    scSettingsStateType = QT_FOURCC('s', 's', 't', 'a'),
    scVideoAllowFrameReorderingType = QT_FOURCC('b', 'f', 'r', 'a'),
    scTypeNotFoundErr = -8971,
    noDeviceForChannel = -9400,
    couldntGetRequiredComponent = -9405,
    codecNormalQuality = 0x200,
    kSCGetCompressionExtended = 0x0001,
    kSCPositionRect = 0x0002,
    kSCPositionDialog = 0x0003,
    kSCSetTestImagePictHandle = 0x0004,
    kSCSetTestImagePictFile = 0x0005,
    kSCSetTestImagePixMap = 0x0006,
    kSCGetBestDeviceRect = 0x0007,
    kSCRequestImageSettings = 0x000a,
    kSCCompressImage = 0x000b,
    kSCCompressPicture = 0x000c,
    kSCCompressPictureFile = 0x000d,
    kSCRequestSequenceSettings = 0x000e,
    kSCCompressSequenceBegin = 0x000f,
    kSCCompressSequenceFrame = 0x0010,
    kSCCompressSequenceEnd = 0x0011,
    kSCDefaultPictHandleSettings = 0x0012,
    kSCDefaultPictFileSettings = 0x0013,
    kSCDefaultPixMapSettings = 0x0014,
    kSCGetInfo = 0x0015,
    kSCSetInfo = 0x0016,
    kSCNewGWorld = 0x0017,
    kSCSetCompressFlags = 0x0018,
    kSCGetCompressFlags = 0x0019,
    kSCGetSettingsAsText = 0x001a,
    kSCGetSettingsAsAtomContainer = 0x001b,
    kSCSetSettingsFromAtomContainer = 0x001c,
    kSCCompressSequenceFrameAsync = 0x001d,
    kSCAsyncIdle = 0x001e,
    kSCCopyCompressionSessionOptions = 0x001f,
};

struct sc {
    uint32_t subtype;
    uint32_t codec_type, codec;
    int16_t depth;
    uint32_t spatial;
    uint32_t temporal, frame_rate, key_rate;
    uint32_t data_rate, frame_duration, min_spatial, min_temporal;
    uint32_t ctab, prefs, force_key, manufacturer, compress_flags, list;
    uint16_t codec_flags;
    uint32_t window;
    uint8_t reorder;
    uint32_t sound_type, sound_rate;
    int16_t sound_size, sound_channels;
    uint32_t sequence, desc, data;
};

static void defaults(struct sc *s)
{
    s->codec_type =
        s->subtype == StandardCompressionSubType ? QT_FOURCC('j', 'p', 'e', 'g') : QT_FOURCC('N', 'O', 'N', 'E');
    s->spatial = s->temporal = codecNormalQuality;
    s->sound_type = QT_FOURCC('N', 'O', 'N', 'E');
    s->sound_rate = 44100u << 16;
    s->sound_size = 16;
    s->sound_channels = 2;
}

static int32_t get_info(struct sc *s, uint32_t type, uint32_t p)
{
    if (!p) return paramErr;
    switch (type) {
    case scSpatialSettingsType:
        gw32(p, s->codec_type);
        gw32(p + 4, s->codec);
        gw16(p + 8, (uint16_t)s->depth);
        gw32(p + 10, s->spatial);
        return noErr;
    case scTemporalSettingsType:
        gw32(p, s->temporal);
        gw32(p + 4, s->frame_rate);
        gw32(p + 8, s->key_rate);
        return noErr;
    case scDataRateSettingsType:
        gw32(p, s->data_rate);
        gw32(p + 4, s->frame_duration);
        gw32(p + 8, s->min_spatial);
        gw32(p + 12, s->min_temporal);
        return noErr;
    case scColorTableType: gw32(p, s->ctab); return noErr;
    case scPreferenceFlagsType: gw32(p, s->prefs); return noErr;
    case scSequenceIDType: gw32(p, s->sequence); return noErr;
    case scWindowPositionType: gw32(p, s->window); return noErr;
    case scCodecFlagsType: gw16(p, s->codec_flags); return noErr;
    case scVideoAllowFrameReorderingType: gw8(p, s->reorder); return noErr;
    case scForceKeyValueType: gw32(p, s->force_key); return noErr;
    case scCompressionListType: gw32(p, s->list); return noErr;
    case scCodecManufacturerType: gw32(p, s->manufacturer); return noErr;
    case scSoundCompressionType: gw32(p, s->sound_type); return noErr;
    case scSoundSampleRateType: gw32(p, s->sound_rate); return noErr;
    case scSoundSampleSizeType: gw16(p, (uint16_t)s->sound_size); return noErr;
    case scSoundChannelCountType: gw16(p, (uint16_t)s->sound_channels); return noErr;
    }
    return scTypeNotFoundErr;
}

static int32_t set_info(struct sc *s, uint32_t type, uint32_t p)
{
    if (!p) return paramErr;
    switch (type) {
    case scSpatialSettingsType:
        s->codec_type = gr32(p);
        s->codec = gr32(p + 4);
        s->depth = (int16_t)gr16(p + 8);
        s->spatial = gr32(p + 10);
        return noErr;
    case scTemporalSettingsType:
        s->temporal = gr32(p);
        s->frame_rate = gr32(p + 4);
        s->key_rate = gr32(p + 8);
        return noErr;
    case scDataRateSettingsType:
        s->data_rate = gr32(p);
        s->frame_duration = gr32(p + 4);
        s->min_spatial = gr32(p + 8);
        s->min_temporal = gr32(p + 12);
        return noErr;
    case scColorTableType: s->ctab = gr32(p); return noErr;
    case scPreferenceFlagsType: s->prefs = gr32(p); return noErr;
    case scWindowPositionType: s->window = gr32(p); return noErr;
    case scCodecFlagsType: s->codec_flags = gr16(p); return noErr;
    case scVideoAllowFrameReorderingType: s->reorder = gr8(p) != 0; return noErr;
    case scForceKeyValueType: s->force_key = gr32(p); return noErr;
    case scCompressionListType: s->list = gr32(p); return noErr;
    case scCodecManufacturerType: s->manufacturer = gr32(p); return noErr;
    case scSoundCompressionType: s->sound_type = gr32(p); return noErr;
    case scSoundSampleRateType: s->sound_rate = gr32(p); return noErr;
    case scSoundSampleSizeType: s->sound_size = (int16_t)gr16(p); return noErr;
    case scSoundChannelCountType: s->sound_channels = (int16_t)gr16(p); return noErr;
    }
    return scTypeNotFoundErr;
}

struct setting {
    uint32_t type;
    uint32_t size;
};

static const struct setting stored[] = {
    {scSpatialSettingsType, 14}, {scTemporalSettingsType, 12}, {scDataRateSettingsType, 16}, {scPreferenceFlagsType, 4},
    {scCodecFlagsType, 2},       {scForceKeyValueType, 4},     {scSoundCompressionType, 4},  {scSoundSampleRateType, 4},
    {scSoundSampleSizeType, 2},  {scSoundChannelCountType, 2},
};

static void to_big(uint8_t *b, uint32_t type, uint32_t size)
{
    uint8_t copy[16];
    memcpy(copy, b, size);
    uint32_t v32;
    uint16_t v16;
    if (type == scSpatialSettingsType) {
        for (int k = 0; k < 2; ++k) {
            memcpy(&v32, copy + 4 * k, 4);
            qt_put32(b + 4 * k, v32);
        }
        memcpy(&v16, copy + 8, 2);
        qt_put16(b + 8, v16);
        memcpy(&v32, copy + 10, 4);
        qt_put32(b + 10, v32);
    } else if (size == 2) {
        memcpy(&v16, copy, 2);
        qt_put16(b, v16);
    } else {
        for (uint32_t k = 0; k < size / 4; ++k) {
            memcpy(&v32, copy + 4 * k, 4);
            qt_put32(b + 4 * k, v32);
        }
    }
}

static void to_native(uint8_t *b, uint32_t type, uint32_t size)
{
    uint8_t copy[16];
    memcpy(copy, b, size);
    if (type == scSpatialSettingsType) {
        for (int k = 0; k < 2; ++k) {
            uint32_t v = qt_be32(copy + 4 * k);
            memcpy(b + 4 * k, &v, 4);
        }
        uint16_t d = qt_be16(copy + 8);
        memcpy(b + 8, &d, 2);
        uint32_t q = qt_be32(copy + 10);
        memcpy(b + 10, &q, 4);
    } else if (size == 2) {
        uint16_t v = qt_be16(copy);
        memcpy(b, &v, 2);
    } else {
        for (uint32_t k = 0; k < size / 4; ++k) {
            uint32_t v = qt_be32(copy + 4 * k);
            memcpy(b + 4 * k, &v, 4);
        }
    }
}

static int32_t settings_out(struct sc *s, uint32_t out)
{
    if (!out) return paramErr;
    uint32_t slot = gcalloc(1, 20);
    int32_t err = (int32_t)qt_toolbox("_QTNewAtomContainer", &slot, 1);
    uint32_t container = gr32(slot);
    for (size_t k = 0; !err && k < sizeof(stored) / sizeof(stored[0]); ++k) {
        if (get_info(s, stored[k].type, slot + 4)) continue;
        to_big(g2h(slot + 4), stored[k].type, stored[k].size);
        const uint32_t args[] = {container, 0, stored[k].type, 1, 0, stored[k].size, slot + 4, 0};
        err = (int32_t)qt_toolbox("_QTInsertChild", args, 8);
    }
    gfree(slot);
    gw32(out, err ? 0 : container);
    return err;
}

static int32_t settings_in(struct sc *s, uint32_t container)
{
    if (!container) return paramErr;
    uint32_t slot = gcalloc(1, 24);
    for (size_t k = 0; k < sizeof(stored) / sizeof(stored[0]); ++k) {
        const uint32_t find[] = {container, 0, stored[k].type, 1, 0};
        uint32_t atom = qt_toolbox("_QTFindChildByID", find, 5);
        if (!atom) continue;
        const uint32_t copy[] = {container, atom, 0, stored[k].size, slot + 4, slot};
        if ((int32_t)qt_toolbox("_QTCopyAtomDataToPtr", copy, 6) || gr32(slot) < stored[k].size) continue;
        to_native(g2h(slot + 4), stored[k].type, stored[k].size);
        set_info(s, stored[k].type, slot + 4);
    }
    gfree(slot);
    return noErr;
}

static void option(uint32_t options, uint32_t id, uint32_t value)
{
    uint32_t cell = gcalloc(1, 4);
    gw32(cell, value);
    const uint32_t args[] = {options, QT_FOURCC('i', 'c', 's', 'o'), id, 4, cell};
    qt_toolbox("_ICMCompressionSessionOptionsSetProperty", args, 5);
    gfree(cell);
}

static void session_options(const struct sc *s, uint32_t options)
{
    const uint32_t temporal[] = {options, s->temporal != 0}, reorder[] = {options, s->reorder};
    const uint32_t key[] = {options, s->key_rate}, durations[] = {options, 1};
    qt_toolbox("_ICMCompressionSessionOptionsSetAllowTemporalCompression", temporal, 2);
    qt_toolbox("_ICMCompressionSessionOptionsSetAllowFrameReordering", reorder, 2);
    qt_toolbox("_ICMCompressionSessionOptionsSetMaxKeyFrameInterval", key, 2);
    qt_toolbox("_ICMCompressionSessionOptionsSetDurationsNeeded", durations, 2);
    option(options, QT_FOURCC('q', 'u', 'a', 'l'), s->spatial);
    if (s->data_rate) option(options, QT_FOURCC('a', 'v', 'e', 'r'), s->data_rate);
    if (s->frame_rate) option(options, QT_FOURCC('f', 'r', 'a', 'n'), s->frame_rate);
    if (s->depth > 0) option(options, QT_FOURCC('d', 'e', 'e', 'p'), (uint32_t)s->depth);
}

static int32_t default_settings(struct sc *s, int depth, int motion)
{
    s->codec = 0;
    s->spatial = codecNormalQuality;
    s->codec_type = motion ? QT_FOURCC('r', 'p', 'z', 'a') : QT_FOURCC('j', 'p', 'e', 'g');
    s->depth = (int16_t)(motion ? 16 : depth);
    s->temporal = codecNormalQuality;
    s->frame_rate = motion ? 12 << 16 : 0;
    s->key_rate = motion ? 24 : 0;
    s->data_rate = motion ? 90 * 1024 : 0;
    s->frame_duration = 0;
    return noErr;
}

static int32_t compress_picture(struct sc *s, uint32_t from, uint32_t to, int files)
{
    const uint32_t args[] = {from, to, s->ctab, (uint32_t)(int32_t)s->depth, s->spatial, 0, 1, 0, s->codec_type, s->codec};
    return (int16_t)qt_toolbox(files ? "_FCompressPictureFile" : "_FCompressPicture", args, 10);
}

static int32_t compress_image(struct sc *s, uint32_t src, uint32_t rect, uint32_t desc_out, uint32_t data_out)
{
    if (!desc_out || !data_out) return paramErr;
    uint32_t slot = gcalloc(1, 4);
    const uint32_t size_args[] = {src, rect, (uint32_t)(int32_t)s->depth, s->spatial, s->codec_type, s->codec, slot};
    int32_t err = (int32_t)qt_toolbox("_GetMaxCompressionSize", size_args, 7);
    uint32_t max = gr32(slot);
    gfree(slot);
    if (err) return err;
    uint32_t desc = s32_handle_new(0, 0), data = s32_handle_new(max ? max : 1, 0);
    const uint32_t args[] = {src,
                             rect,
                             (uint32_t)(int32_t)s->depth,
                             s->spatial,
                             s->codec_type,
                             s->codec,
                             s->ctab,
                             s->codec_flags,
                             max,
                             0,
                             0,
                             desc,
                             gr32(data)};
    err = (int32_t)qt_toolbox("_FCompressImage", args, 13);
    if (err) {
        s32_handle_dispose(desc);
        s32_handle_dispose(data);
        return err;
    }
    s32_handle_resize(data, gr32(gr32(desc) + 44));
    gw32(desc_out, desc);
    gw32(data_out, data);
    return noErr;
}

static int32_t sequence_begin(struct sc *s, uint32_t src, uint32_t rect, uint32_t desc_out)
{
    if (s->sequence) qt_toolbox("_CDSequenceEnd", &s->sequence, 1);
    s->sequence = 0;
    if (!s->desc) s->desc = s32_handle_new(0, 0);
    uint32_t slot = gcalloc(1, 4), temporal = qt_codec_temporal(s->codec_type) ? s->temporal : 0;
    const uint32_t args[] = {
        slot,           src,      0,          rect,     0,           (uint32_t)(int32_t)s->depth,
        s->codec_type,  s->codec, s->spatial, temporal, s->key_rate, s->ctab,
        s->codec_flags, s->desc};
    int32_t err = (int32_t)qt_toolbox("_CompressSequenceBegin", args, 14);
    s->sequence = gr32(slot);
    gfree(slot);
    if (!err && desc_out) gw32(desc_out, s->desc);
    return err;
}

static int32_t sequence_frame(struct sc *s, uint32_t src, uint32_t rect, uint32_t data_out, uint32_t size_out,
                              uint32_t not_sync)
{
    if (!s->sequence) return paramErr;
    struct qt_pixels p;
    int width = 640, height = 480;
    if (qt_pixmap_pixels(src, &p)) {
        width = p.bounds[3] - p.bounds[1];
        height = p.bounds[2] - p.bounds[0];
    }
    uint32_t max = (uint32_t)(width * height * 4 + 65536);
    if (!s->data)
        s->data = s32_handle_new(max, 0);
    else if (s32_handle_size(s->data) < max)
        s32_handle_resize(s->data, max);
    uint32_t slot = gcalloc(1, 8);
    const uint32_t args[] = {s->sequence,   src,  rect,     (uint32_t)(s->force_key ? 1 << 7 : 0),
                             gr32(s->data), slot, slot + 4, 0};
    int32_t err = (int32_t)qt_toolbox("_CompressSequenceFrame", args, 8);
    uint32_t size = gr32(slot), similarity = gr8(slot + 4);
    gfree(slot);
    if (err) return err;
    if (data_out) gw32(data_out, s->data);
    if (size_out) gw32(size_out, size);
    if (not_sync) gw16(not_sync, similarity ? 1 : 0);
    return noErr;
}

static int32_t sc_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    struct sc *s = self->state;
    uint32_t a0 = words > 0 ? args[0] : 0, a1 = words > 1 ? args[1] : 0, a2 = words > 2 ? args[2] : 0,
             a3 = words > 3 ? args[3] : 0, a4 = words > 4 ? args[4] : 0;
    switch (selector) {
    case kComponentOpenSelect: {
        uint32_t desc[5];
        qt_instance_description(self, desc);
        s = calloc(1, sizeof(*s));
        s->subtype = desc[1];
        defaults(s);
        self->state = s;
        return noErr;
    }
    case kComponentCloseSelect:
        if (s) {
            if (s->sequence) qt_toolbox("_CDSequenceEnd", &s->sequence, 1);
            if (s->desc) s32_handle_dispose(s->desc);
            if (s->data) s32_handle_dispose(s->data);
            free(s);
        }
        self->state = NULL;
        return noErr;
    case kComponentVersionSelect: return 0x00030000;
    case kComponentTargetSelect: return noErr;
    case kComponentCanDoSelect:
        return words && ((int16_t)a0 < 0 ||
                         ((int16_t)a0 >= kSCGetCompressionExtended && (int16_t)a0 <= kSCCopyCompressionSessionOptions));
    }
    if (!s) return badComponentInstance;
    switch (selector) {
    case kSCGetInfo: return a0 == scSettingsStateType ? settings_out(s, a1) : get_info(s, a0, a1);
    case kSCSetInfo: return a0 == scSettingsStateType ? settings_in(s, a1 ? gr32(a1) : 0) : set_info(s, a0, a1);
    case kSCGetSettingsAsAtomContainer: return settings_out(s, a0);
    case kSCSetSettingsFromAtomContainer: return settings_in(s, a0);
    case kSCRequestImageSettings:
    case kSCRequestSequenceSettings:
    case kSCGetCompressionExtended:
    case kSCPositionRect:
    case kSCPositionDialog:
    case kSCSetTestImagePictHandle:
    case kSCSetTestImagePictFile:
    case kSCSetTestImagePixMap:
    case kSCAsyncIdle: return noErr;
    case kSCDefaultPictHandleSettings:
    case kSCDefaultPictFileSettings: return default_settings(s, 32, (int16_t)a1);
    case kSCDefaultPixMapSettings: {
        struct qt_pixels p;
        int known = qt_pixmap_pixels(a0, &p);
        return default_settings(s, known && p.format == k8IndexedPixelFormat ? 8 : 32, (int16_t)a1);
    }
    case kSCGetBestDeviceRect:
        if (a0) {
            gw16(a0, 0);
            gw16(a0 + 2, 0);
            gw16(a0 + 4, 768);
            gw16(a0 + 6, 1024);
        }
        return noErr;
    case kSCCompressImage: return compress_image(s, a0, a1, a2, a3);
    case kSCCompressPicture: return compress_picture(s, a0, a1, 0);
    case kSCCompressPictureFile: return compress_picture(s, a0, a1, 1);
    case kSCCompressSequenceBegin: return sequence_begin(s, a0, a1, a2);
    case kSCCompressSequenceFrame: return sequence_frame(s, a0, a1, a2, a3, a4);
    case kSCCompressSequenceFrameAsync: return sequence_frame(s, a0, a1, a2, a3, a4);
    case kSCCompressSequenceEnd:
        if (s->sequence) qt_toolbox("_CDSequenceEnd", &s->sequence, 1);
        s->sequence = 0;
        return noErr;
    case kSCNewGWorld: {
        if (!a0 || !a1) return paramErr;
        const uint32_t gw[] = {a0, 32, a1, 0, 0, a2};
        return (int32_t)qt_toolbox("_NewGWorld", gw, 6);
    }
    case kSCSetCompressFlags: s->compress_flags = a0; return noErr;
    case kSCGetCompressFlags:
        if (a0) gw32(a0, s->compress_flags);
        return noErr;
    case kSCGetSettingsAsText: {
        char text[128];
        snprintf(text, sizeof(text), "%c%c%c%c depth %d quality %u", (char)(s->codec_type >> 24),
                 (char)(s->codec_type >> 16), (char)(s->codec_type >> 8), (char)s->codec_type, s->depth, s->spatial);
        if (a0) gw32(a0, qt_handle_from(text, (uint32_t)strlen(text)));
        return noErr;
    }
    case kSCCopyCompressionSessionOptions: {
        if (!a0) return paramErr;
        const uint32_t create[] = {0, a0};
        int32_t err = (int32_t)qt_toolbox("_ICMCompressionSessionOptionsCreate", create, 2);
        if (!err) session_options(s, gr32(a0));
        return err;
    }
    case kQTGetComponentPropertyInfoSelect:
    case kQTGetComponentPropertySelect:
    case kQTSetComponentPropertySelect: return kQTPropertyNotSupportedErr;
    }
    return badComponentSelector;
}

enum {
    kSGInitialize = 0x0001,
    kSGSetDataOutput = 0x0002,
    kSGGetDataOutput = 0x0003,
    kSGSetGWorld = 0x0004,
    kSGNewChannel = 0x0006,
    kSGDisposeChannel = 0x0007,
    kSGStartPreview = 0x0010,
    kSGStartRecord = 0x0011,
    kSGIdle = 0x0012,
    kSGStop = 0x0013,
    kSGPause = 0x0014,
    kSGPrepare = 0x0015,
    kSGRelease = 0x0016,
    kSGSetMaximumRecordTime = 0x0018,
    kSGGetMaximumRecordTime = 0x0019,
    kSGGetStorageSpaceRemaining = 0x001a,
    kSGGetTimeRemaining = 0x001b,
    kSGGrabPict = 0x001c,
    kSGGetLastMovieResID = 0x001d,
    kSGSetFlags = 0x001e,
    kSGGetFlags = 0x001f,
    kSGSetDataProc = 0x0020,
    kSGDisposeDeviceList = 0x0022,
    kSGSetSettings = 0x0024,
    kSGGetSettings = 0x0025,
    kSGGetIndChannel = 0x0026,
    kSGGetPause = 0x0028,
    kSGGetMode = 0x002d,
    kSGSetDataRef = 0x002e,
    kSGGetChannelDeviceList = 0x008f,
};

struct sg {
    uint32_t max_ticks, flags, data_proc, refcon, port;
    int paused;
};

static int32_t sg_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    struct sg *s = self->state;
    uint32_t a0 = words > 0 ? args[0] : 0, a1 = words > 1 ? args[1] : 0, a2 = words > 2 ? args[2] : 0;
    switch (selector) {
    case kComponentOpenSelect: self->state = calloc(1, sizeof(struct sg)); return noErr;
    case kComponentCloseSelect:
        free(s);
        self->state = NULL;
        return noErr;
    case kComponentVersionSelect: return 0x00030000;
    case kComponentTargetSelect: return noErr;
    case kComponentCanDoSelect:
        return words && ((int16_t)a0 < 0 || ((int16_t)a0 >= kSGInitialize && (int16_t)a0 <= kSGSetDataRef) ||
                         (int16_t)a0 == kSGGetChannelDeviceList);
    }
    if (!s) return badComponentInstance;
    switch (selector) {
    case kSGInitialize:
    case kSGSetDataOutput:
    case kSGStop:
    case kSGPrepare:
    case kSGRelease:
    case kSGSetSettings:
    case kSGSetDataRef:
    case kSGDisposeDeviceList:
    case kSGIdle: return noErr;
    case kSGSetGWorld: s->port = a0; return noErr;
    case kSGNewChannel:
        if (a1) gw32(a1, 0);
        return couldntGetRequiredComponent;
    case kSGDisposeChannel: return a0 ? badComponentInstance : noErr;
    case kSGStartPreview:
    case kSGStartRecord: return noDeviceForChannel;
    case kSGPause: s->paused = (uint8_t)a0; return noErr;
    case kSGGetPause:
        if (a0) gw8(a0, (uint8_t)s->paused);
        return noErr;
    case kSGSetMaximumRecordTime: s->max_ticks = a0; return noErr;
    case kSGGetMaximumRecordTime:
        if (a0) gw32(a0, s->max_ticks);
        return noErr;
    case kSGGetStorageSpaceRemaining:
    case kSGGetTimeRemaining:
    case kSGGetLastMovieResID:
        if (a0) gw32(a0, 0);
        return noErr;
    case kSGSetFlags: s->flags = a0; return noErr;
    case kSGGetFlags:
        if (a0) gw32(a0, s->flags);
        return noErr;
    case kSGSetDataProc:
        s->data_proc = a0;
        s->refcon = a1;
        return noErr;
    case kSGGetIndChannel:
        if (a1) gw32(a1, 0);
        if (a2) gw32(a2, 0);
        return paramErr;
    case kSGGetMode:
        if (a0) gw8(a0, 0);
        if (a1) gw8(a1, 0);
        return noErr;
    case kSGGetSettings:
        if (a0) gw32(a0, 0);
        return noErr;
    case kSGGetDataOutput:
        if (a0) gw32(a0, 0);
        if (a1) gw32(a1, 0);
        return noErr;
    case kSGGrabPict:
        if (a0) gw32(a0, 0);
        return noDeviceForChannel;
    case kSGGetChannelDeviceList:
        if (a1) {
            uint32_t h = s32_handle_new(8, 1);
            gw32(a1, h);
        }
        return noErr;
    case kQTGetComponentPropertyInfoSelect:
    case kQTGetComponentPropertySelect:
    case kQTSetComponentPropertySelect: return kQTPropertyNotSupportedErr;
    }
    return badComponentSelector;
}

void qt_sc_init(void)
{
    const uint32_t appl = QT_FOURCC('a', 'p', 'p', 'l');
    qt_register_builtin(StandardCompressionType, StandardCompressionSubType, appl, 0, "Standard Compression",
                        "Image compression settings", sc_component);
    qt_register_builtin(StandardCompressionType, StandardCompressionSubTypeSound, appl, 0, "Standard Sound Compression",
                        "Sound compression settings", sc_component);
    qt_register_builtin(StandardCompressionType, StandardCompressionSubTypeAudio, appl, 0, "Standard Audio Compression",
                        "Audio compression settings", qt_sc_audio_component);
    qt_register_builtin(SeqGrabComponentType, 0, appl, 0, "Sequence Grabber", "Captures nothing on this host",
                        sg_component);
}
