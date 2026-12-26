#include "audio.h"
#include "../log.h"

#include <AudioUnit/AudioCodec.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#define badComponentInstance ((OSStatus)0x80008001)

struct __attribute__((packed, aligned(4))) g_format_info {
    AudioStreamBasicDescription asbd;
    uint32_t cookie;
    uint32_t cookie_size;
};
_Static_assert(sizeof(struct g_format_info) == 48, "i386 AudioFormatInfo");

enum { G_FORMAT_LIST_ITEM = 44, G_COOKIE_INFO = 8 };

static int codec_cf_property(AudioCodecPropertyID id)
{
    return id == kAudioCodecPropertyNameCFString || id == kAudioCodecPropertyManufacturerCFString ||
           id == kAudioCodecPropertyFormatCFString || id == kAudioCodecPropertySettings;
}

static AudioCodec codec_of(uint32_t handle)
{
    return handle ? s32_au_unit_host(handle) : NULL;
}

static uint32_t guest_size(AudioCodecPropertyID id, UInt32 size)
{
    if (codec_cf_property(id)) return 4;
    if (id == kAudioCodecPropertyFormatInfo) return sizeof(struct g_format_info);
    if (id == kAudioCodecPropertyFormatList) return size / sizeof(AudioFormatListItem) * G_FORMAT_LIST_ITEM;
    return size;
}

BRIDGE(b_AudioCodecGetPropertyInfo)
{
    AudioCodec codec = codec_of(A(c, 0));
    if (!codec) {
        R32(c, (uint32_t)badComponentInstance);
        return;
    }
    UInt32 size = 0;
    Boolean writable = 0;
    OSStatus s = AudioCodecGetPropertyInfo(codec, A(c, 1), &size, &writable);
    if (!s && A(c, 2)) gw32(A(c, 2), guest_size(A(c, 1), size));
    if (!s && A(c, 3)) gw8(A(c, 3), writable);
    R32(c, (uint32_t)s);
}

static OSStatus get_format_list(AudioCodec codec, uint32_t size_ptr, uint32_t out)
{
    UInt32 guest_bytes = gr32(size_ptr);
    UInt32 count = guest_bytes / G_FORMAT_LIST_ITEM;
    size_t host_bytes = (count ? count : 1) * sizeof(AudioFormatListItem);
    if (host_bytes < sizeof(AudioCodecMagicCookieInfo)) host_bytes = sizeof(AudioCodecMagicCookieInfo);
    uint8_t *items = calloc(1, host_bytes);
    if (!items) return kAudio_MemFullError;
    if (out && guest_bytes >= G_COOKIE_INFO) {
        AudioCodecMagicCookieInfo info = {gr32(out), gp(gr32(out + 4))};
        memcpy(items, &info, sizeof(info));
    }
    UInt32 size = count * sizeof(AudioFormatListItem);
    if (size < sizeof(AudioCodecMagicCookieInfo)) size = sizeof(AudioCodecMagicCookieInfo);
    OSStatus s = AudioCodecGetProperty(codec, kAudioCodecPropertyFormatList, &size, items);
    if (!s) {
        UInt32 got = size / sizeof(AudioFormatListItem);
        if (got > count) got = count;
        for (UInt32 k = 0; k < got; ++k) {
            const AudioFormatListItem *item = (const AudioFormatListItem *)(items + k * sizeof(AudioFormatListItem));
            memcpy(g2h(out + k * G_FORMAT_LIST_ITEM), &item->mASBD, sizeof(item->mASBD));
            gw32(out + k * G_FORMAT_LIST_ITEM + 40, item->mChannelLayoutTag);
        }
        gw32(size_ptr, got * G_FORMAT_LIST_ITEM);
    }
    free(items);
    return s;
}

BRIDGE(b_AudioCodecGetProperty)
{
    AudioCodec codec = codec_of(A(c, 0));
    if (!codec) {
        R32(c, (uint32_t)badComponentInstance);
        return;
    }
    AudioCodecPropertyID id = A(c, 1);
    uint32_t size_ptr = A(c, 2), out = A(c, 3);
    if (!size_ptr) {
        R32(c, (uint32_t)kAudioCodecBadPropertySizeError);
        return;
    }
    UInt32 guest_bytes = gr32(size_ptr);
    OSStatus s;
    if (codec_cf_property(id)) {
        if (guest_bytes < 4) {
            R32(c, (uint32_t)kAudioCodecBadPropertySizeError);
            return;
        }
        CFTypeRef value = NULL;
        UInt32 size = sizeof(value);
        s = AudioCodecGetProperty(codec, id, &size, &value);
        if (!s) {
            gw32(out, audio_guest_cf(value));
            gw32(size_ptr, 4);
        }
    } else if (id == kAudioCodecPropertyFormatInfo) {
        if (guest_bytes < sizeof(struct g_format_info)) {
            R32(c, (uint32_t)kAudioCodecBadPropertySizeError);
            return;
        }
        struct g_format_info g;
        memcpy(&g, g2h(out), sizeof(g));
        AudioFormatInfo info = {g.asbd, gp(g.cookie), g.cookie_size};
        UInt32 size = sizeof(info);
        s = AudioCodecGetProperty(codec, id, &size, &info);
        if (!s) {
            g.asbd = info.mASBD;
            memcpy(g2h(out), &g, sizeof(g));
            gw32(size_ptr, sizeof(g));
        }
    } else if (id == kAudioCodecPropertyFormatList) {
        s = get_format_list(codec, size_ptr, out);
    } else {
        UInt32 size = guest_bytes;
        s = AudioCodecGetProperty(codec, id, &size, gp(out));
        if (!s) gw32(size_ptr, size);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioCodecSetProperty)
{
    AudioCodec codec = codec_of(A(c, 0));
    if (!codec) {
        R32(c, (uint32_t)badComponentInstance);
        return;
    }
    AudioCodecPropertyID id = A(c, 1);
    OSStatus s;
    if (codec_cf_property(id)) {
        if (A(c, 2) < 4) {
            R32(c, (uint32_t)kAudioCodecBadPropertySizeError);
            return;
        }
        CFTypeRef value = audio_host_cf(gr32(A(c, 3)));
        s = AudioCodecSetProperty(codec, id, sizeof(value), &value);
    } else if (id == kAudioCodecPropertyFormatInfo && A(c, 2) >= sizeof(struct g_format_info)) {
        struct g_format_info g;
        memcpy(&g, AP(c, 3), sizeof(g));
        AudioFormatInfo info = {g.asbd, gp(g.cookie), g.cookie_size};
        s = AudioCodecSetProperty(codec, id, sizeof(info), &info);
    } else {
        s = AudioCodecSetProperty(codec, id, A(c, 2), AP(c, 3));
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioCodecInitialize)
{
    AudioCodec codec = codec_of(A(c, 0));
    R32(c, codec ? (uint32_t)AudioCodecInitialize(codec, AP(c, 1), AP(c, 2), AP(c, 3), A(c, 4))
                 : (uint32_t)badComponentInstance);
}

BRIDGE(b_AudioCodecUninitialize)
{
    AudioCodec codec = codec_of(A(c, 0));
    R32(c, codec ? (uint32_t)AudioCodecUninitialize(codec) : (uint32_t)badComponentInstance);
}

BRIDGE(b_AudioCodecReset)
{
    AudioCodec codec = codec_of(A(c, 0));
    R32(c, codec ? (uint32_t)AudioCodecReset(codec) : (uint32_t)badComponentInstance);
}

BRIDGE(b_AudioCodecAppendInputData)
{
    AudioCodec codec = codec_of(A(c, 0));
    if (!codec) {
        R32(c, (uint32_t)badComponentInstance);
        return;
    }
    UInt32 bytes = A(c, 2) ? gr32(A(c, 2)) : 0;
    UInt32 packets = A(c, 3) ? gr32(A(c, 3)) : 0;
    OSStatus s = AudioCodecAppendInputData(codec, AP(c, 1), &bytes, A(c, 3) ? &packets : NULL, AP(c, 4));
    if (A(c, 2)) gw32(A(c, 2), bytes);
    if (A(c, 3)) gw32(A(c, 3), packets);
    R32(c, (uint32_t)s);
}

static int decodes(AudioCodec codec)
{
    AudioComponentDescription d;
    return !AudioComponentGetDescription(AudioComponentInstanceGetComponent(codec), &d)
        && d.componentType == kAudioDecoderComponentType;
}

BRIDGE(b_AudioCodecProduceOutputPackets)
{
    AudioCodec codec = codec_of(A(c, 0));
    if (!codec) {
        R32(c, (uint32_t)badComponentInstance);
        return;
    }
    UInt32 bytes = A(c, 2) ? gr32(A(c, 2)) : 0;
    UInt32 packets = A(c, 3) ? gr32(A(c, 3)) : 0;
    UInt32 status = 0;
    OSStatus s = AudioCodecProduceOutputPackets(codec, AP(c, 1), &bytes, &packets, AP(c, 4), &status);
    UInt32 frames = 0, size = sizeof(frames);
    if (decodes(codec) && !AudioCodecGetProperty(codec, kAudioCodecPropertyPacketFrameSize, &size, &frames) && frames)
        packets = (packets + frames - 1) / frames;
    if (A(c, 2)) gw32(A(c, 2), bytes);
    if (A(c, 3)) gw32(A(c, 3), packets);
    if (!s && A(c, 5)) gw32(A(c, 5), status);
    R32(c, (uint32_t)s);
}

static const struct bridge_def defs[] = {
    BFN("_AudioCodecGetPropertyInfo", b_AudioCodecGetPropertyInfo),
    BFN("_AudioCodecGetProperty", b_AudioCodecGetProperty),
    BFN("_AudioCodecSetProperty", b_AudioCodecSetProperty),
    BFN("_AudioCodecInitialize", b_AudioCodecInitialize),
    BFN("_AudioCodecUninitialize", b_AudioCodecUninitialize),
    BFN("_AudioCodecReset", b_AudioCodecReset),
    BFN("_AudioCodecAppendInputData", b_AudioCodecAppendInputData),
    BFN("_AudioCodecProduceOutputPackets", b_AudioCodecProduceOutputPackets),
};

void bridge_audio_codec_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
