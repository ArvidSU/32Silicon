#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdlib.h>
#include <string.h>

#include "qt_movie.h"
#include "qt_rest.h"

enum {
    ASBD = 40,
    PROCS = 44,
    WINDOW = 12,
    kSCSettingsOut = 0x001b,
    kSCSettingsIn = 0x001c,
    kSCAudioFillBuffer = 0x0082,
    kSCAudioReset = 0x0083,
    SCAUDIO = QT_FOURCC('s', 'c', 'd', 'a'),
    ACLO = QT_PT_LAYOUT,
    scSoundSampleRateType = QT_FOURCC('s', 's', 'r', 't'),
    scSoundSampleSizeType = QT_FOURCC('s', 's', 's', 's'),
    scSoundChannelCountType = QT_FOURCC('s', 's', 'c', 'c'),
    scSoundCompressionType = QT_FOURCC('s', 's', 'c', 't'),
    scPreferenceFlagsType = QT_FOURCC('p', 'r', 'e', 'f'),
    scSettingsStateType = QT_FOURCC('s', 's', 't', 'a'),
    kQTAddComponentPropertyListenerSelect = -14,
    kQTRemoveComponentPropertyListenerSelect = -15,
};

struct listener {
    uint32_t cls, id, proc, refcon;
};

struct blob {
    uint8_t *bytes;
    uint32_t size;
};

struct audio_settings {
    AudioStreamBasicDescription in, out;
    struct blob client_formats, client_rates, client_bits, client_layouts, in_cookie, cookie, in_layout, layout;
    uint8_t procs[PROCS], window[WINDOW], lpcm_flags[8];
    uint8_t constant_only;
    uint32_t quality, preferences, movie, track, codec_settings, converter;
    struct listener *listeners;
    int count;
};

static const struct property {
    uint32_t id, type, size, flags;
} properties[] = {
    {QT_FOURCC('c', 'r', 'f', '#'), QT_FOURCC('c', 'o', 'd', '#'), 0, 0x106}, {QT_FOURCC('a', 'c', 'f', '#'), QT_FOURCC('c', 'o', 'd', '#'), 0, 0x108},
    {QT_FOURCC('c', 'n', 'm', '#'), QT_FOURCC('c', 'f', 'a', 'r'), 4, 0x68},  {QT_FOURCC('o', 'p', 'n', '?'), QT_PT_BOOL, 1, 0x108},
    {QT_FOURCC('!', 'v', 'b', 'r'), QT_PT_BOOL, 1, 0x10a},                    {QT_FOURCC('c', 'r', 'r', '#'), QT_FOURCC('a', 'v', 'r', '#'), 0, 0x106},
    {QT_FOURCC('a', 'v', 'r', '#'), QT_FOURCC('a', 'v', 'r', '#'), 0, 0x108}, {QT_FOURCC('a', 'p', 'r', '#'), QT_FOURCC('a', 'v', 'r', '#'), 0, 0x108},
    {QT_FOURCC('r', 'e', 'c', 'o'), QT_PT_BOOL, 1, 0x108},                    {QT_FOURCC('i', 'k', 'k', 'i'), QT_FOURCC('o', 'p', 'a', 'q'), 0, 0x106},
    {QT_FOURCC('k', 'u', 'k', 'i'), QT_FOURCC('o', 'p', 'a', 'q'), 0, 0x106}, {QT_FOURCC('c', 'r', 'b', '#'), QT_FOURCC('u', '3', '2', '#'), 0, 0x106},
    {QT_FOURCC('a', 'v', 'b', '#'), QT_FOURCC('u', '3', '2', '#'), 0, 0x108}, {QT_FOURCC('a', 'p', 'b', '#'), QT_FOURCC('u', '3', '2', '#'), 0, 0x108},
    {QT_FOURCC('i', 'c', 'l', 'y'), ACLO, 0, 0x106},                          {QT_FOURCC('i', 'c', 'l', 'n'), QT_PT_CF, 4, 0x68},
    {QT_FOURCC('c', 'l', 'a', 'y'), ACLO, 0, 0x10a},                          {QT_FOURCC('c', 'l', 'y', 'n'), QT_FOURCC('c', 'f', 's', 't'), 4, 0x168},
    {QT_FOURCC('c', 'r', 'l', '#'), QT_FOURCC('a', 'l', 't', '#'), 0, 0x106}, {QT_FOURCC('a', 'v', 'l', '#'), QT_FOURCC('a', 'l', 't', '#'), 0, 0x10a},
    {QT_FOURCC('a', 'p', 'l', '#'), QT_FOURCC('a', 'l', 't', '#'), 0, 0x108}, {QT_FOURCC('c', 'r', 'l', 'p'), QT_PT_UI64, 8, 0x10a},
    {QT_FOURCC('i', 's', 'd', 'h'), QT_FOURCC('s', 'n', 'd', 's'), 4, 0x2a},  {QT_FOURCC('o', 's', 'd', 'h'), QT_FOURCC('s', 'n', 'd', 's'), 4, 0x2a},
    {QT_FOURCC('i', 's', 'b', 'd'), QT_PT_ASBD, ASBD, 0x10a},                 {QT_FOURCC('o', 's', 'b', 'd'), QT_PT_ASBD, ASBD, 0x10a},
    {QT_FOURCC('c', 'd', 's', 't'), QT_FOURCC('c', 'f', 'm', 'a'), 4, 0x16a}, {QT_FOURCC('b', 'r', 'a', 't'), QT_PT_UI32, 4, 0x8},
    {scSettingsStateType, QT_PT_HANDLE, 4, 0x2a},                             {QT_FOURCC('x', 'o', 'p', 's'), QT_PT_UI32, 4, 0x8},
    {QT_FOURCC('f', 'e', 'x', 'f'), QT_PT_BOOL, 1, 0x8},                      {QT_FOURCC('q', 'l', 't', 'y'), QT_PT_UI32, 4, 0x10a},
    {QT_FOURCC('x', 'p', 'r', 'c'), QT_FOURCC('o', 'p', 'a', 'q'), PROCS, 0x10a}, {scPreferenceFlagsType, QT_PT_LONG, 4, 0x10a},
    {QT_FOURCC('s', 'h', 'e', 'e'), QT_FOURCC('o', 'p', 'a', 'q'), WINDOW, 0x10a}, {QT_FOURCC('p', 'r', 'm', 'v'), QT_FOURCC('m', 'o', 'o', 'v'), 4, 0x10a},
    {QT_FOURCC('p', 'r', 't', 'k'), QT_FOURCC('t', 'r', 'a', 'k'), 4, 0x10a},
};

static const struct property *property_of(uint32_t id)
{
    for (size_t k = 0; k < sizeof(properties) / sizeof(properties[0]); ++k)
        if (properties[k].id == id) return &properties[k];
    return NULL;
}

static void put_blob(struct blob *b, const void *bytes, uint32_t size)
{
    free(b->bytes);
    b->bytes = size ? malloc(size) : NULL;
    b->size = size;
    if (size) memcpy(b->bytes, bytes, size);
}

static struct blob *blob_of(struct audio_settings *s, uint32_t id)
{
    switch (id) {
    case QT_FOURCC('c', 'r', 'f', '#'): return &s->client_formats;
    case QT_FOURCC('c', 'r', 'r', '#'): return &s->client_rates;
    case QT_FOURCC('c', 'r', 'b', '#'): return &s->client_bits;
    case QT_FOURCC('c', 'r', 'l', '#'): return &s->client_layouts;
    case QT_FOURCC('i', 'k', 'k', 'i'): return &s->in_cookie;
    case QT_FOURCC('k', 'u', 'k', 'i'): return &s->cookie;
    case QT_FOURCC('i', 'c', 'l', 'y'): return &s->in_layout;
    case QT_FOURCC('c', 'l', 'a', 'y'): return &s->layout;
    }
    return NULL;
}

static void notify(struct qt_instance *self, uint32_t id)
{
    const struct audio_settings *s = self->state;
    int count = s->count;
    struct listener *copy = malloc((size_t)(count + 1) * sizeof(*copy));
    if (count) memcpy(copy, s->listeners, (size_t)count * sizeof(*copy));
    for (int k = 0; k < count; ++k) {
        if (copy[k].cls != SCAUDIO || copy[k].id != id) continue;
        const uint32_t args[] = {self->handle, SCAUDIO, id, copy[k].refcon};
        cpu_call(copy[k].proc, args, 4);
    }
    free(copy);
}

static void complete(AudioStreamBasicDescription *a)
{
    UInt32 size = sizeof(*a);
    if (a->mFormatID != kAudioFormatLinearPCM) AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, &size, a);
}

static AudioConverterRef host_converter(const struct audio_settings *s)
{
    UInt32 channels = s->out.mChannelsPerFrame ? s->out.mChannelsPerFrame : 2;
    const AudioStreamBasicDescription from = {s->out.mSampleRate, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, 4 * channels, 1, 4 * channels, channels, 32, 0};
    AudioConverterRef converter = NULL;
    return AudioConverterNew(&from, &s->out, &converter) ? NULL : converter;
}

static uint32_t converter_number(const struct audio_settings *s, AudioConverterPropertyID id)
{
    UInt32 value = 0, size = sizeof(value);
    AudioConverterRef converter = host_converter(s);
    if (converter) {
        if (AudioConverterGetProperty(converter, id, &size, &value)) value = 0;
        AudioConverterDispose(converter);
    }
    return value;
}

static uint32_t bit_rate(const struct audio_settings *s)
{
    if (s->out.mFormatID == kAudioFormatLinearPCM) return (uint32_t)(s->out.mSampleRate * s->out.mBytesPerFrame * 8);
    uint32_t rate = converter_number(s, kAudioConverterEncodeBitRate);
    if (!rate && s->out.mFramesPerPacket) rate = (uint32_t)(s->out.mSampleRate / s->out.mFramesPerPacket * s->out.mBytesPerPacket * 8);
    return rate;
}

static uint32_t format_list(const struct audio_settings *s, uint32_t *out, uint32_t room)
{
    if (s->client_formats.size) {
        uint32_t n = s->client_formats.size / 4;
        memcpy(out, s->client_formats.bytes, 4 * (n < room ? n : room));
        return n < room ? n : room;
    }
    UInt32 size = 0;
    if (AudioFormatGetPropertyInfo(kAudioFormatProperty_EncodeFormatIDs, 0, NULL, &size) || size > 4 * (room - 1) ||
        AudioFormatGetProperty(kAudioFormatProperty_EncodeFormatIDs, 0, NULL, &size, out)) size = 0;
    uint32_t n = size / 4;
    for (uint32_t k = 0; k < n; ++k)
        if (out[k] == kAudioFormatLinearPCM) return n;
    out[n] = kAudioFormatLinearPCM;
    return n + 1;
}

static uint32_t rate_list(const struct audio_settings *s, AudioValueRange *out, uint32_t room)
{
    static const double usual[] = {8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000};
    UInt32 size = 0;
    uint32_t n = 0;
    if (s->out.mFormatID != kAudioFormatLinearPCM &&
        !AudioFormatGetPropertyInfo(kAudioFormatProperty_AvailableEncodeSampleRates, sizeof(UInt32), &s->out.mFormatID, &size) &&
        size <= room * sizeof(*out) &&
        !AudioFormatGetProperty(kAudioFormatProperty_AvailableEncodeSampleRates, sizeof(UInt32), &s->out.mFormatID, &size, out))
        n = size / sizeof(*out);
    for (size_t k = 0; !n && k < sizeof(usual) / sizeof(usual[0]); ++k) out[k] = (AudioValueRange){usual[k], usual[k]};
    return n ? n : sizeof(usual) / sizeof(usual[0]);
}

static const char *format_name(uint32_t id)
{
    static const struct {
        uint32_t id;
        const char *name;
    } names[] = {{kAudioFormatLinearPCM, "Linear PCM"}, {kAudioFormatMPEG4AAC, "AAC"},      {kAudioFormatAppleIMA4, "IMA 4:1"},
                 {kAudioFormatULaw, "\xc2\xb5Law 2:1"}, {kAudioFormatALaw, "aLaw 2:1"},     {kAudioFormatAppleLossless, "Apple Lossless"}};
    for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); ++k)
        if (names[k].id == id) return names[k].name;
    return NULL;
}

static uint32_t name_list(const struct audio_settings *s)
{
    uint32_t formats[64], n = format_list(s, formats, 64);
    CFMutableArrayRef names = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (uint32_t k = 0; k < n; ++k) {
        const char *known = format_name(formats[k]);
        char code[5] = {(char)(formats[k] >> 24), (char)(formats[k] >> 16), (char)(formats[k] >> 8), (char)formats[k], 0};
        CFStringRef name = CFStringCreateWithCString(NULL, known ? known : code, known ? kCFStringEncodingUTF8 : kCFStringEncodingMacRoman);
        CFArrayAppendValue(names, name);
        CFRelease(name);
    }
    return s32_cf_to_guest(names);
}

static uint32_t sound_description(const struct audio_settings *s, int input)
{
    int32_t err = noErr;
    const struct blob *layout = input ? &s->in_layout : &s->layout, *cookie = input ? &s->in_cookie : &s->cookie;
    return qt_sound_desc_create((const uint8_t *)(input ? &s->in : &s->out), layout->bytes, layout->size, cookie->bytes, cookie->size, QT_FOURCC('m', 'v', 'l', 'o'), &err);
}

static void swap_asbd(const AudioStreamBasicDescription *a, uint8_t out[ASBD])
{
    uint64_t bits;
    memcpy(&bits, &a->mSampleRate, 8);
    qt_put32(out, (uint32_t)(bits >> 32));
    qt_put32(out + 4, (uint32_t)bits);
    for (int k = 2; k < ASBD / 4; ++k) {
        uint32_t v;
        memcpy(&v, (const uint8_t *)a + 4 * k, 4);
        qt_put32(out + 4 * k, v);
    }
}

static int read_asbd(uint32_t container, uint32_t parent, uint32_t type, AudioStreamBasicDescription *a)
{
    uint32_t block = gcalloc(1, ASBD + 4);
    const uint32_t find[] = {container, parent, type, 1, 0};
    uint32_t atom = qt_toolbox("_QTFindChildByID", find, 5);
    const uint32_t copy[] = {container, atom, 0, ASBD, block + 4, block};
    int found = atom && !qt_toolbox("_QTCopyAtomDataToPtr", copy, 6) && gr32(block) == ASBD;
    if (found) {
        uint8_t *p = g2h(block + 4);
        uint64_t rate = (uint64_t)qt_be32(p) << 32 | qt_be32(p + 4);
        memcpy(&a->mSampleRate, &rate, 8);
        for (int k = 2; k < ASBD / 4; ++k) {
            uint32_t v = qt_be32(p + 4 * k);
            memcpy((uint8_t *)a + 4 * k, &v, 4);
        }
    }
    gfree(block);
    return found;
}

static uint32_t insert(uint32_t container, uint32_t parent, uint32_t type, const void *bytes, uint32_t size)
{
    uint32_t block = gcalloc(1, size + 4);
    if (size) memcpy(g2h(block + 4), bytes, size);
    const uint32_t args[] = {container, parent, type, 1, 0, size, size ? block + 4 : 0, block};
    qt_toolbox("_QTInsertChild", args, 8);
    uint32_t atom = gr32(block);
    gfree(block);
    return atom;
}

static uint32_t settings_out(const struct audio_settings *s)
{
    uint32_t cell = gcalloc(1, 4), container;
    qt_toolbox("_QTNewAtomContainer", &cell, 1);
    container = gr32(cell);
    gfree(cell);
    if (!container) return 0;
    uint8_t v[ASBD];
    uint32_t sound = insert(container, 0, QT_FOURCC('s', 'o', 'u', 'n'), NULL, 0), audio;
    qt_put32(v, s->out.mFormatID == kAudioFormatLinearPCM ? QT_FOURCC('s', 'o', 'w', 't') : s->out.mFormatID);
    insert(container, sound, scSoundCompressionType, v, 4);
    qt_put32(v, s->out.mSampleRate < 65536 ? (uint32_t)(s->out.mSampleRate * 65536) : 0);
    insert(container, sound, scSoundSampleRateType, v, 4);
    qt_put16(v, (uint16_t)(s->out.mBitsPerChannel ? s->out.mBitsPerChannel : 16));
    insert(container, sound, scSoundSampleSizeType, v, 2);
    qt_put16(v, (uint16_t)s->out.mChannelsPerFrame);
    insert(container, sound, scSoundChannelCountType, v, 2);
    audio = insert(container, sound, QT_FOURCC('a', 'u', 'd', 'i'), NULL, 0);
    swap_asbd(&s->in, v);
    insert(container, audio, QT_FOURCC('i', 's', 'b', 'd'), v, ASBD);
    swap_asbd(&s->out, v);
    insert(container, audio, QT_FOURCC('o', 's', 'b', 'd'), v, ASBD);
    return container;
}

static void drop_converter(struct audio_settings *s)
{
    if (s->converter) qt_toolbox("_AudioConverterDispose", &s->converter, 1);
    s->converter = 0;
}

static int32_t settings_in(struct qt_instance *self, uint32_t container)
{
    struct audio_settings *s = self->state;
    if (!container) return paramErr;
    const uint32_t sound[] = {container, 0, QT_FOURCC('s', 'o', 'u', 'n'), 1, 0};
    uint32_t at = qt_toolbox("_QTFindChildByID", sound, 5);
    const uint32_t audio[] = {container, at, QT_FOURCC('a', 'u', 'd', 'i'), 1, 0};
    uint32_t inner = at ? qt_toolbox("_QTFindChildByID", audio, 5) : 0;
    if (inner && read_asbd(container, inner, QT_FOURCC('o', 's', 'b', 'd'), &s->out)) {
        read_asbd(container, inner, QT_FOURCC('i', 's', 'b', 'd'), &s->in);
    } else {
        struct qt_compression c = {0};
        qt_compression_read(container, &c);
        if (!c.has_sound) return noErr;
        if (c.rate > 0) s->out.mSampleRate = c.rate;
        if (c.channels > 0) s->out.mChannelsPerFrame = (UInt32)c.channels;
    }
    drop_converter(s);
    notify(self, QT_FOURCC('o', 's', 'b', 'd'));
    return noErr;
}

static uint32_t list_property(const struct audio_settings *s, uint32_t id, uint8_t *out, uint32_t room)
{
    switch (id) {
    case QT_FOURCC('a', 'c', 'f', '#'): return 4 * format_list(s, (uint32_t *)(void *)out, room / 4);
    case QT_FOURCC('a', 'v', 'r', '#'):
    case QT_FOURCC('a', 'p', 'r', '#'): return (uint32_t)sizeof(AudioValueRange) * rate_list(s, (AudioValueRange *)(void *)out, room / sizeof(AudioValueRange));
    case QT_FOURCC('a', 'v', 'b', '#'):
    case QT_FOURCC('a', 'p', 'b', '#'): {
        static const uint32_t bits[] = {8, 16, 24, 32, 64};
        memcpy(out, bits, sizeof(bits));
        return sizeof(bits);
    }
    case QT_FOURCC('a', 'v', 'l', '#'):
    case QT_FOURCC('a', 'p', 'l', '#'): {
        static const uint32_t tags[] = {kAudioChannelLayoutTag_Mono, kAudioChannelLayoutTag_Stereo};
        memcpy(out, tags, sizeof(tags));
        return sizeof(tags);
    }
    }
    return 0;
}

static uint32_t value_of(const struct audio_settings *s, uint32_t id, uint8_t out[2048])
{
    uint32_t v = 0;
    memset(out, 0, 64);
    switch (id) {
    case QT_FOURCC('i', 's', 'b', 'd'): memcpy(out, &s->in, ASBD); return ASBD;
    case QT_FOURCC('o', 's', 'b', 'd'): memcpy(out, &s->out, ASBD); return ASBD;
    case QT_FOURCC('!', 'v', 'b', 'r'): out[0] = s->constant_only; return 1;
    case QT_FOURCC('o', 'p', 'n', '?'): return 1;
    case QT_FOURCC('r', 'e', 'c', 'o'): out[0] = 1; return 1;
    case QT_FOURCC('f', 'e', 'x', 'f'): out[0] = !s->out.mBytesPerPacket; return 1;
    case QT_FOURCC('c', 'r', 'l', 'p'): memcpy(out, s->lpcm_flags, 8); return 8;
    case QT_FOURCC('x', 'p', 'r', 'c'): memcpy(out, s->procs, PROCS); return PROCS;
    case QT_FOURCC('s', 'h', 'e', 'e'): memcpy(out, s->window, WINDOW); return WINDOW;
    case QT_FOURCC('c', 'l', 'y', 'n'):
        v = s32_cf_to_guest(CFStringCreateWithCString(NULL, s->out.mChannelsPerFrame == 1 ? "Mono" : s->out.mChannelsPerFrame == 2 ? "Stereo (L R)" : "Discrete", kCFStringEncodingASCII));
        break;
    case QT_FOURCC('i', 'c', 'l', 'n'): break;
    case QT_FOURCC('c', 'n', 'm', '#'): v = name_list(s); break;
    case QT_FOURCC('i', 's', 'd', 'h'):
    case QT_FOURCC('o', 's', 'd', 'h'): v = sound_description(s, id == QT_FOURCC('i', 's', 'd', 'h')); break;
    case QT_FOURCC('c', 'd', 's', 't'):
        v = s->codec_settings;
        if (v) CFRetain(s32_cf_from_guest(v));
        break;
    case QT_FOURCC('b', 'r', 'a', 't'): v = bit_rate(s); break;
    case QT_FOURCC('x', 'o', 'p', 's'): v = s->out.mBytesPerPacket ? s->out.mBytesPerPacket : converter_number(s, kAudioConverterPropertyMaximumOutputPacketSize); break;
    case scSettingsStateType: v = settings_out(s); break;
    case QT_FOURCC('q', 'l', 't', 'y'): v = s->quality; break;
    case scPreferenceFlagsType: v = s->preferences; break;
    case QT_FOURCC('p', 'r', 'm', 'v'): v = s->movie; break;
    case QT_FOURCC('p', 'r', 't', 'k'): v = s->track; break;
    default: return list_property(s, id, out, 2048);
    }
    memcpy(out, &v, 4);
    return 4;
}

static uint32_t size_of(struct audio_settings *s, const struct property *p)
{
    const struct blob *b = blob_of(s, p->id);
    uint8_t scratch[2048];
    if (b) return b->size || p->id != QT_FOURCC('c', 'l', 'a', 'y') ? b->size : 32;
    return p->size ? p->size : list_property(s, p->id, scratch, sizeof(scratch));
}

static int32_t property_info(struct audio_settings *s, const uint32_t *a)
{
    const struct property *p = a[0] == SCAUDIO ? property_of(a[1]) : NULL;
    if (!p) return kQTPropertyNotSupportedErr;
    if (a[2]) gw32(a[2], p->type);
    if (a[3]) gw32(a[3], size_of(s, p));
    if (a[4]) gw32(a[4], p->flags);
    return noErr;
}

static int32_t property_get(struct audio_settings *s, const uint32_t *a)
{
    const struct property *p = a[0] == SCAUDIO ? property_of(a[1]) : NULL;
    if (!p) return kQTPropertyNotSupportedErr;
    uint32_t size = size_of(s, p);
    if (!a[3] || a[2] < size) return kQTPropertyBadValueSizeErr;
    const struct blob *b = blob_of(s, p->id);
    uint8_t value[2048];
    if (b && b->size) {
        memcpy(g2h(a[3]), b->bytes, b->size);
    } else if (b) {
        const uint32_t tag = s->out.mChannelsPerFrame == 1 ? kAudioChannelLayoutTag_Mono : kAudioChannelLayoutTag_Stereo;
        if (size) memset(g2h(a[3]), 0, size);
        if (size) gw32(a[3], tag);
    } else {
        size = value_of(s, p->id, value);
        memcpy(g2h(a[3]), value, size);
    }
    if (a[4]) gw32(a[4], size);
    return noErr;
}

static void set_output(struct qt_instance *self, const AudioStreamBasicDescription *a)
{
    struct audio_settings *s = self->state;
    s->out = *a;
    complete(&s->out);
    notify(self, QT_FOURCC('o', 's', 'b', 'd'));
}

static int32_t property_set(struct qt_instance *self, const uint32_t *a)
{
    struct audio_settings *s = self->state;
    const struct property *p = a[0] == SCAUDIO ? property_of(a[1]) : NULL;
    if (!p) return kQTPropertyNotSupportedErr;
    if (!(p->flags & 2) && !(p->flags & 4)) return kQTPropertyReadOnlyErr;
    struct blob *b = blob_of(s, p->id);
    if (!b && a[2] != p->size) return kQTPropertyBadValueSizeErr;
    if (a[2] && !a[3]) return paramErr;
    const uint8_t *from = a[3] ? g2h(a[3]) : NULL;
    uint32_t v = a[2] == 4 ? gr32(a[3]) : 0;
    if (p->id != QT_FOURCC('q', 'l', 't', 'y')) drop_converter(s);
    if (b) {
        put_blob(b, from, a[2]);
        notify(self, p->id);
        return noErr;
    }
    AudioStreamBasicDescription d;
    switch (p->id) {
    case QT_FOURCC('o', 's', 'b', 'd'):
        memcpy(&d, from, ASBD);
        set_output(self, &d);
        return noErr;
    case QT_FOURCC('i', 's', 'b', 'd'):
        memcpy(&s->in, from, ASBD);
        if (s->in.mChannelsPerFrame && s->in.mChannelsPerFrame < s->out.mChannelsPerFrame) {
            d = s->out;
            d.mChannelsPerFrame = s->in.mChannelsPerFrame;
            if (d.mFormatID == kAudioFormatLinearPCM) d.mBytesPerFrame = d.mBytesPerPacket = d.mBitsPerChannel / 8 * d.mChannelsPerFrame;
            set_output(self, &d);
        }
        break;
    case QT_FOURCC('i', 's', 'd', 'h'):
    case QT_FOURCC('o', 's', 'd', 'h'): {
        uint32_t block = gcalloc(1, ASBD + 4);
        const uint32_t args[] = {v, QT_FOURCC('s', 'd', 'e', 's'), QT_PT_ASBD, ASBD, block + 4, block};
        int32_t err = (int32_t)qt_toolbox("_QTSoundDescriptionGetProperty", args, 6);
        memcpy(&d, g2h(block + 4), ASBD);
        gfree(block);
        if (err) return err;
        if (p->id == QT_FOURCC('o', 's', 'd', 'h')) set_output(self, &d);
        else s->in = d;
        return noErr;
    }
    case QT_FOURCC('!', 'v', 'b', 'r'): s->constant_only = from[0]; break;
    case QT_FOURCC('c', 'r', 'l', 'p'): memcpy(s->lpcm_flags, from, 8); break;
    case QT_FOURCC('x', 'p', 'r', 'c'): memcpy(s->procs, from, PROCS); break;
    case QT_FOURCC('s', 'h', 'e', 'e'): memcpy(s->window, from, WINDOW); break;
    case QT_FOURCC('c', 'd', 's', 't'):
        if (v) CFRetain(s32_cf_from_guest(v));
        if (s->codec_settings) CFRelease(s32_cf_from_guest(s->codec_settings));
        s->codec_settings = v;
        break;
    case scSettingsStateType: return settings_in(self, v);
    case QT_FOURCC('q', 'l', 't', 'y'): s->quality = v; break;
    case scPreferenceFlagsType: s->preferences = v; break;
    case QT_FOURCC('p', 'r', 'm', 'v'): s->movie = v; break;
    case QT_FOURCC('p', 'r', 't', 'k'): s->track = v; break;
    }
    notify(self, p->id);
    return noErr;
}

static int32_t fill_buffer(struct audio_settings *s, const uint32_t *a)
{
    if (!a[0] || !a[2] || !a[3]) return paramErr;
    if (!s->converter) {
        uint32_t block = gcalloc(1, 2 * ASBD + 4);
        memcpy(g2h(block), &s->in, ASBD);
        memcpy(g2h(block + ASBD), &s->out, ASBD);
        const uint32_t args[] = {block, block + ASBD, block + 2 * ASBD};
        int32_t err = (int32_t)qt_toolbox("_AudioConverterNew", args, 3);
        s->converter = err ? 0 : gr32(block + 2 * ASBD);
        gfree(block);
        if (err) return err;
    }
    const uint32_t args[] = {s->converter, a[0], a[1], a[2], a[3], a[4]};
    return (int32_t)qt_toolbox("_AudioConverterFillComplexBuffer", args, 6);
}

int32_t qt_sc_audio_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    struct audio_settings *s = self->state;
    uint32_t a[5] = {0};
    for (unsigned k = 0; k < words && k < 5; ++k) a[k] = args[k];
    switch (selector) {
    case kComponentOpenSelect:
        self->state = s = calloc(1, sizeof(*s));
        s->in = (AudioStreamBasicDescription){384000, kAudioFormatLinearPCM, 0x29, 4, 1, 4, 128, 32, 0};
        s->out = (AudioStreamBasicDescription){44100, kAudioFormatLinearPCM, 0xc, 4, 1, 4, 2, 16, 0};
        s->quality = kAudioConverterQuality_Medium;
        return noErr;
    case kComponentCloseSelect: {
        if (!s) return noErr;
        drop_converter(s);
        static const uint32_t blobs[] = {QT_FOURCC('c', 'r', 'f', '#'), QT_FOURCC('c', 'r', 'r', '#'), QT_FOURCC('c', 'r', 'b', '#'), QT_FOURCC('c', 'r', 'l', '#'),
                                         QT_FOURCC('i', 'k', 'k', 'i'), QT_FOURCC('k', 'u', 'k', 'i'), QT_FOURCC('i', 'c', 'l', 'y'), QT_FOURCC('c', 'l', 'a', 'y')};
        for (int k = 0; k < 8; ++k) free(blob_of(s, blobs[k])->bytes);
        if (s->codec_settings) CFRelease(s32_cf_from_guest(s->codec_settings));
        free(s->listeners);
        free(s);
        self->state = NULL;
        return noErr;
    }
    case kComponentTargetSelect: return noErr;
    case kComponentVersionSelect: return 0x00010000;
    case kComponentCanDoSelect:
        switch ((int16_t)a[0]) {
        case kSCSettingsOut:
        case kSCSettingsIn:
        case kSCAudioFillBuffer:
        case kSCAudioReset: return 1;
        }
        return (int16_t)a[0] < 0;
    }
    if (!s) return badComponentInstance;
    switch (selector) {
    case kQTGetComponentPropertyInfoSelect: return property_info(s, a);
    case kQTGetComponentPropertySelect: return property_get(s, a);
    case kQTSetComponentPropertySelect: return property_set(self, a);
    case kQTAddComponentPropertyListenerSelect:
        if (!a[2]) return paramErr;
        s->listeners = realloc(s->listeners, (size_t)(s->count + 1) * sizeof(*s->listeners));
        s->listeners[s->count++] = (struct listener){a[0], a[1], a[2], a[3]};
        return noErr;
    case kQTRemoveComponentPropertyListenerSelect:
        for (int k = 0; k < s->count; ++k) {
            if (memcmp(&s->listeners[k], a, sizeof(*s->listeners))) continue;
            memmove(&s->listeners[k], &s->listeners[k + 1], (size_t)(--s->count - k) * sizeof(*s->listeners));
            return noErr;
        }
        return paramErr;
    case kSCSettingsOut:
        if (!a[0]) return paramErr;
        gw32(a[0], settings_out(s));
        return noErr;
    case kSCSettingsIn: return settings_in(self, a[0]);
    case kSCAudioFillBuffer: return fill_buffer(s, a);
    case kSCAudioReset:
        drop_converter(s);
        return noErr;
    }
    return badComponentSelector;
}
