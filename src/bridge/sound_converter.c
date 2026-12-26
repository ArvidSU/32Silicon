#include "sound_internal.h"
#include "handles.h"
#include "oldcodecs.h"
#include "../log.h"

#include <math.h>
#include <stdlib.h>

#define F SND_FOURCC

enum {
    CONVERTER_MAGIC = 0x73636e76, kExtendedSoundData_ = 1 << 14, kExtendedSoundSampleCountNotValid_ = 1,
    kExtendedSoundBufferSizeValid_ = 2, kSoundConverterDidntFillBuffer_ = 1, kSoundConverterHasLeftOverData_ = 2,
    siCompressionFactor_ = F('c', 'm', 'f', 'a'), siClientAcceptsVBR_ = F('c', 'v', 'b', 'r'),
    notEnoughBufferSpace = -207, cantFindHandler = -2003,
    siCompressionParams_ = F('e', 'v', 'a', 'w'), siDecompressionParams_ = F('w', 'a', 'v', 'e'),
};

enum pcm { P_NONE, P_U8, P_S8, P_S16BE, P_S16LE, P_S24BE, P_S32BE, P_S32LE, P_F32BE, P_F64BE };

struct side {
    uint32_t format;
    uint16_t channels, bits;
    double rate;
    enum pcm pcm;
    struct snd_cinfo ci;
    uint32_t unit_bytes;
};

struct converter {
    uint32_t magic, handle;
    struct side in, out;
    struct snd_decoder decoder;
    struct snd_mp3 mp3;
    struct qdesign *qdesign;
    double phase;
    double previous[2];
    int has_previous;
    int16_t *pending;
    uint32_t pending_frames, pending_room;
    uint8_t *staged;
    uint32_t staged_bytes, staged_at, staged_room;
};

static enum pcm pcm_of(uint32_t format, uint16_t bits)
{
    switch (format) {
    case F('N', 'O', 'N', 'E'): case F('r', 'a', 'w', ' '): case 0: return bits == 8 ? P_U8 : P_S16LE;
    case F('t', 'w', 'o', 's'): return bits == 8 ? P_S8 : P_S16BE;
    case F('s', 'o', 'w', 't'): return bits == 8 ? P_S8 : P_S16LE;
    case F('f', 'l', '3', '2'): return P_F32BE;
    case F('f', 'l', '6', '4'): return P_F64BE;
    case F('i', 'n', '2', '4'): return P_S24BE;
    case F('i', 'n', '3', '2'): return P_S32BE;
    case F('2', '3', 'n', 'i'): return P_S32LE;
    }
    return P_NONE;
}

static uint32_t pcm_bytes(enum pcm p)
{
    switch (p) {
    case P_U8: case P_S8: return 1;
    case P_S16BE: case P_S16LE: return 2;
    case P_S24BE: return 3;
    case P_F64BE: return 8;
    case P_NONE: return 0;
    default: return 4;
    }
}

static int encodable(uint32_t format, uint16_t channels)
{
    AudioStreamBasicDescription c = {0}, p = {0};
    c.mFormatID = format;
    c.mSampleRate = 22050;
    c.mChannelsPerFrame = channels;
    UInt32 n = sizeof(c);
    if (AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, &n, &c)) return 0;
    p.mFormatID = kAudioFormatLinearPCM;
    p.mSampleRate = 22050;
    p.mChannelsPerFrame = channels;
    p.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    p.mBitsPerChannel = 16;
    p.mFramesPerPacket = 1;
    p.mBytesPerFrame = p.mBytesPerPacket = 2 * channels;
    AudioConverterRef a = NULL;
    if (AudioConverterNew(&p, &c, &a)) return 0;
    AudioConverterDispose(a);
    return 1;
}

static int16_t describe(uint32_t desc, struct side *s, int output)
{
    memset(s, 0, sizeof(*s));
    s->format = gr32(desc + 4);
    int16_t channels = (int16_t)gr16(desc + 8);
    s->bits = gr16(desc + 10);
    s->rate = gr32(desc + 12) / 65536.0;
    if (channels < 1 || channels > 2) return snd_paramErr;
    s->channels = (uint16_t)channels;
    s->pcm = pcm_of(s->format, s->bits);
    if (s->pcm != P_NONE) {
        if (output && s->pcm == P_S8 && s->format == F('t', 'w', 'o', 's')) return snd_badFormat;
        if (!snd_compression(-1, s->format ? s->format : F('N', 'O', 'N', 'E'), (int16_t)s->bits, &s->ci))
            s->ci = (struct snd_cinfo){s->format, -1, 1, (uint16_t)pcm_bytes(s->pcm), 2};
        s->unit_bytes = pcm_bytes(s->pcm) * s->channels;
        return snd_noErr;
    }
    if (!snd_compression(-1, s->format, (int16_t)s->bits, &s->ci)) return siInvalidCompression_;
    int qdesign = qdesign_knows(s->format) && s32_oldcodecs();
    if (!snd_is_compressed(s->format) &&
        (output || (!snd_is_wave_adpcm(s->format) && !snd_is_mp3(s->format) && !qdesign)))
        return cantFindHandler;
    s->unit_bytes = (uint32_t)s->ci.bytes_per_packet * s->channels;
    if (snd_is_wave_adpcm(s->format) || snd_is_mp3(s->format) || qdesign) return snd_noErr;
    if (output) return encodable(s->format, s->channels) ? snd_noErr : cantFindHandler;
    uint8_t probe[68] = {0};
    uint32_t frames = 0;
    struct snd_decoder fresh = {0};
    int16_t *decoded = snd_decode(&fresh, s->format, s->channels, 22050, probe, 1, &frames);
    free(decoded);
    return decoded ? snd_noErr : cantFindHandler;
}

static struct converter *converter_of(uint32_t handle)
{
    if (!handle || !handle_is(handle)) return NULL;
    struct converter *v = handle_host(handle);
    return v && v->magic == CONVERTER_MAGIC ? v : NULL;
}

static double read_float(const uint8_t *p, int bytes)
{
    uint64_t bits = 0;
    for (int k = 0; k < bytes; ++k) bits = bits << 8 | p[k];
    if (bytes == 8) {
        double v;
        memcpy(&v, &bits, 8);
        return v;
    }
    uint32_t low = (uint32_t)bits;
    float v;
    memcpy(&v, &low, 4);
    return v;
}

static int is_byte(enum pcm f)
{
    return f == P_U8 || f == P_S8;
}

/* 8-bit samples keep their size until the output needs more; everything else goes through 16 bits. */
static int32_t read_sample(const uint8_t *p, enum pcm f)
{
    switch (f) {
    case P_U8: return (int)p[0] - 128;
    case P_S8: return (int8_t)p[0];
    case P_S16LE: return (int16_t)(p[1] << 8 | p[0]);
    case P_S32LE: return (int16_t)(p[3] << 8 | p[2]);
    case P_F32BE: case P_F64BE: {
        double v = read_float(p, f == P_F32BE ? 4 : 8) * 32767;
        return v >= 32767 ? 32767 : v <= -32768 ? -32768 : v == v ? (int32_t)v : 0;
    }
    default: return (int16_t)(p[0] << 8 | p[1]);
    }
}

static int32_t widened(int32_t v)
{
    return (int16_t)(v * 256 | (v & 0xff));
}

static int32_t narrowed(int32_t v, enum pcm from)
{
    if (from == P_F32BE || from == P_F64BE) return (int32_t)floor(v * 127.5 / 32767 + 127.5) - 128;
    if (from != P_S24BE && from != P_S32BE && from != P_S32LE) v += 128;
    v >>= 8;
    return v > 127 ? 127 : v;
}

static void write_big(uint8_t *p, uint64_t v, int bytes)
{
    for (int k = 0; k < bytes; ++k) p[k] = (uint8_t)(v >> (8 * (bytes - 1 - k)));
}

static void write_sample(uint8_t *p, enum pcm f, int32_t v)
{
    switch (f) {
    case P_U8: p[0] = (uint8_t)(v + 128); return;
    case P_S8: p[0] = (uint8_t)v; return;
    case P_S16BE: write_big(p, (uint16_t)v, 2); return;
    case P_S16LE: p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); return;
    case P_S24BE: write_big(p, (uint32_t)(uint16_t)v << 8 | (uint8_t)(v >> 8), 3); return;
    case P_S32BE: write_big(p, (uint32_t)(uint16_t)v << 16 | (uint16_t)v, 4); return;
    case P_S32LE:
        p[0] = p[2] = (uint8_t)v;
        p[1] = p[3] = (uint8_t)(v >> 8);
        return;
    case P_F32BE: {
        float x = (float)v / 32768;
        uint32_t bits;
        memcpy(&bits, &x, 4);
        write_big(p, bits, 4);
        return;
    }
    case P_F64BE: {
        double x = v / 32768.0;
        uint64_t bits;
        memcpy(&bits, &x, 8);
        write_big(p, bits, 8);
        return;
    }
    case P_NONE: return;
    }
}

static int grow(uint8_t **buffer, uint32_t *room, uint32_t need)
{
    if (need <= *room) return 1;
    uint32_t bigger = *room ? *room : 4096;
    while (bigger < need) bigger *= 2;
    uint8_t *p = realloc(*buffer, bigger);
    if (!p) return 0;
    *buffer = p;
    *room = bigger;
    return 1;
}

struct produced {
    uint8_t *bytes;
    uint32_t size, room, units;
};

struct encode_feed {
    const int16_t *pcm;
    uint32_t frames, channels;
    int done;
};

static OSStatus encode_input(AudioConverterRef converter, UInt32 *packets, AudioBufferList *io,
                             AudioStreamPacketDescription **descriptions, void *refcon)
{
    struct encode_feed *f = refcon;
    if (f->done) {
        *packets = 0;
        io->mBuffers[0].mData = NULL;
        io->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }
    f->done = 1;
    *packets = f->frames;
    io->mBuffers[0].mData = (void *)f->pcm;
    io->mBuffers[0].mDataByteSize = f->frames * 2 * f->channels;
    io->mBuffers[0].mNumberChannels = f->channels;
    return noErr;
}

static void encode_pending(struct converter *v, struct produced *out, int flush)
{
    uint32_t spp = v->out.ci.samples_per_packet ? v->out.ci.samples_per_packet : 1;
    uint32_t ch = v->out.channels;
    if (flush && v->pending_frames % spp) {
        uint32_t padded = (v->pending_frames / spp + 1) * spp;
        if (grow((uint8_t **)&v->pending, &v->pending_room, padded * 2 * ch)) {
            memset(v->pending + (size_t)v->pending_frames * ch, 0, (size_t)(padded - v->pending_frames) * 2 * ch);
            v->pending_frames = padded;
        }
    }
    uint32_t packets = v->pending_frames / spp;
    if (!packets) return;
    AudioStreamBasicDescription c = {0}, p = {0};
    c.mFormatID = v->out.format;
    c.mSampleRate = v->out.rate > 0 ? v->out.rate : 22050;
    c.mChannelsPerFrame = ch;
    UInt32 n = sizeof(c);
    AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, &n, &c);
    p.mFormatID = kAudioFormatLinearPCM;
    p.mSampleRate = c.mSampleRate;
    p.mChannelsPerFrame = ch;
    p.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    p.mBitsPerChannel = 16;
    p.mFramesPerPacket = 1;
    p.mBytesPerFrame = p.mBytesPerPacket = 2 * ch;
    AudioConverterRef a = NULL;
    uint32_t bytes = packets * v->out.unit_bytes;
    if (!AudioConverterNew(&p, &c, &a) && grow(&out->bytes, &out->room, out->size + bytes)) {
        struct encode_feed feed = {v->pending, packets * spp, ch, 0};
        UInt32 got = packets;
        AudioBufferList list = {1, {{ch, bytes, out->bytes + out->size}}};
        if (!AudioConverterFillComplexBuffer(a, encode_input, &feed, &got, &list, NULL) || got) {
            out->size += got * v->out.unit_bytes;
            out->units += got;
        }
    }
    if (a) AudioConverterDispose(a);
    uint32_t used = packets * spp;
    memmove(v->pending, v->pending + (size_t)used * ch, (size_t)(v->pending_frames - used) * 2 * ch);
    v->pending_frames -= used;
}

static int32_t *resampled(struct converter *v, int32_t *y, uint32_t *count)
{
    uint32_t ch = v->out.channels, frames = *count;
    double step = v->in.rate / v->out.rate;
    uint32_t n = (uint32_t)llround(frames * v->out.rate / v->in.rate);
    int32_t *z = malloc(((size_t)n + 1) * ch * sizeof(*z));
    if (!z) return NULL;
    for (uint32_t k = 0; k < n; ++k) {
        double p = v->phase + k * step;
        for (uint32_t c = 0; c < ch; ++c) {
            double value;
            if (p < 0) {
                double before = v->has_previous ? v->previous[c] : y[c];
                value = before + (y[c] - before) * (p + 1);
            } else {
                uint32_t i = (uint32_t)p;
                if (i + 1 < frames) value = y[i * ch + c] + (double)(y[(i + 1) * ch + c] - y[i * ch + c]) * (p - i);
                else value = y[(frames - 1) * ch + c];
            }
            z[k * ch + c] = (int32_t)floor(value);
        }
    }
    v->phase += n * step - frames;
    if (v->phase < -1) v->phase = -1;
    if (v->phase > 1) v->phase = 1;
    for (uint32_t c = 0; c < ch; ++c) v->previous[c] = y[(frames - 1) * ch + c];
    v->has_previous = 1;
    *count = n;
    return z;
}

/* Without parameters there is nothing to decode with, and packets come out as silence. */
static int16_t *decode_qdesign(struct converter *v, const uint8_t *in, uint32_t units, uint32_t *frames)
{
    uint32_t each = v->in.ci.samples_per_packet, ch = v->in.channels;
    if ((uint64_t)units * each > 0x10000000) return NULL;
    int16_t *out = calloc((size_t)units * each + 1, 2 * ch);
    *frames = units * each;
    if (!out || !v->qdesign) return out;
    uint32_t from = (uint32_t)v->qdesign->format.channels;
    for (uint32_t u = 0; u < units; ++u) {
        const int16_t *samples = qdesign_decode(v->qdesign, in + (size_t)u * v->in.unit_bytes);
        for (size_t f = 0; f < each; ++f)
            for (uint32_t c = 0; c < ch; ++c) out[(u * (size_t)each + f) * ch + c] = samples[f * from + (c < from ? c : 0)];
    }
    return out;
}

static int run(struct converter *v, const uint8_t *in, uint32_t units, struct produced *out)
{
    const struct side *a = &v->in, *b = &v->out;
    uint32_t frames = units, ch = b->channels, size = pcm_bytes(a->pcm);
    int resample = a->rate > 0 && b->rate > 0 && a->rate != b->rate;
    int mace = snd_is_mace(a->format), bytes_in = mace || is_byte(a->pcm), bytes_out = is_byte(b->pcm);
    int narrow = bytes_in && bytes_out && !resample;
    int16_t *decoded = NULL;
    int8_t *small = NULL;
    if (mace) {
        frames = units * a->ci.samples_per_packet;
        small = malloc((size_t)frames * a->channels + 1);
        if (!small) return 0;
        snd_mace_decode(v->decoder.mace, a->format, a->channels, in, units, small);
    } else if (snd_is_mp3(a->format)) {
        decoded = snd_mp3_decode(&v->mp3, a->channels, in, units, &frames);
        if (!decoded) return 0;
    } else if (qdesign_knows(a->format)) {
        decoded = decode_qdesign(v, in, units, &frames);
        if (!decoded) return 0;
    } else if (a->pcm == P_NONE && units) {
        double rate = a->rate > 0 ? a->rate : 22050;
        decoded = snd_is_wave_adpcm(a->format)
                      ? snd_decode_blocks(a->format, a->channels, rate, in, units, a->unit_bytes, a->ci.samples_per_packet, &frames)
                      : snd_decode(&v->decoder, a->format, a->channels, rate, in, units, &frames);
        if (!decoded) return 0;
    }
    int32_t *y = malloc(((size_t)frames + 1) * ch * sizeof(*y));
    if (!y) {
        free(decoded);
        free(small);
        return 0;
    }
    for (uint32_t f = 0; f < frames; ++f) {
        int32_t s[2];
        for (uint32_t c = 0; c < a->channels; ++c) {
            size_t at = (size_t)f * a->channels + c;
            s[c] = small ? small[at] : decoded ? decoded[at] : read_sample(in + at * size, a->pcm);
        }
        if (a->channels == 1) s[1] = s[0];
        else if (ch == 1) s[0] = (s[0] + s[1]) >> 1;
        for (uint32_t c = 0; c < ch; ++c) y[f * ch + c] = bytes_in && !narrow ? widened(s[c]) : s[c];
    }
    free(decoded);
    free(small);
    uint32_t count = frames;
    int32_t *z = resample && frames ? resampled(v, y, &count) : y;
    if (z != y) free(y);
    if (!z) return 0;
    int ok = 1;
    if (b->pcm != P_NONE) {
        size = pcm_bytes(b->pcm);
        uint32_t bytes = count * ch * size;
        if (grow(&out->bytes, &out->room, out->size + bytes)) {
            for (size_t k = 0; k < (size_t)count * ch; ++k)
                write_sample(out->bytes + out->size + k * size, b->pcm, bytes_out && !narrow ? narrowed(z[k], a->pcm) : z[k]);
            out->size += bytes;
            out->units += count;
        } else {
            ok = 0;
        }
    } else if (grow((uint8_t **)&v->pending, &v->pending_room, (v->pending_frames + count) * 2 * ch)) {
        for (size_t k = 0; k < (size_t)count * ch; ++k)
            v->pending[(size_t)v->pending_frames * ch + k] = (int16_t)z[k];
        v->pending_frames += count;
        encode_pending(v, out, 0);
    } else {
        ok = 0;
    }
    free(z);
    return ok;
}

static void reset(struct converter *v)
{
    memset(&v->decoder, 0, sizeof(v->decoder));
    snd_mp3_reset(&v->mp3);
    qdesign_reset(v->qdesign);
    v->phase = 0;
    v->has_previous = 0;
    v->pending_frames = 0;
    v->staged_bytes = v->staged_at = 0;
}

BRIDGE(b_SoundConverterOpen)
{
    uint32_t in = A(c, 0), out = A(c, 1), result = A(c, 2);
    if (!in || !out || !result) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    gw32(result, 0);
    struct converter *v = calloc(1, sizeof(*v));
    if (!v) {
        R32(c, (uint32_t)(int32_t)snd_memFullErr);
        return;
    }
    int16_t err = describe(in, &v->in, 0);
    if (!err) err = describe(out, &v->out, 1);
    if (err) {
        free(v);
        R32(c, (uint32_t)(int32_t)err);
        return;
    }
    v->magic = CONVERTER_MAGIC;
    v->handle = handle_for_opaque(v);
    gw32(result, v->handle);
    R32(c, 0);
}

BRIDGE(b_SoundConverterClose)
{
    struct converter *v = converter_of(A(c, 0));
    if (!v) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    v->magic = 0;
    handle_drop(v->handle);
    snd_mp3_reset(&v->mp3);
    qdesign_close(v->qdesign);
    free(v->pending);
    free(v->staged);
    free(v);
    R32(c, 0);
}

BRIDGE(b_SoundConverterGetBufferSizes)
{
    struct converter *v = converter_of(A(c, 0));
    if (!v) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    uint32_t target = A(c, 1), in_frames = v->in.ci.samples_per_packet, out_frames = v->out.ci.samples_per_packet;
    double in_rate = v->in.rate, out_rate = v->out.rate;
    if (in_rate <= 0 || out_rate <= 0) in_rate = out_rate = 1;
    uint64_t frames = (uint64_t)(target / v->out.unit_bytes * (uint64_t)out_frames * in_rate / out_rate);
    uint64_t most = target / v->in.unit_bytes * (uint64_t)in_frames;
    if (frames > most) frames = most;
    if (out_frames > 1) frames -= frames % out_frames;
    uint64_t units = frames / in_frames;
    if (!units) {
        R32(c, (uint32_t)(int32_t)notEnoughBufferSpace);
        return;
    }
    double made = units * in_frames * out_rate / in_rate;
    uint64_t packets = ((uint64_t)(fmod(in_rate, out_rate) ? ceil(made) : floor(made)) + out_frames - 1) / out_frames;
    if (A(c, 2)) gw32(A(c, 2), (uint32_t)units);
    if (A(c, 3)) gw32(A(c, 3), (uint32_t)(units * v->in.unit_bytes));
    if (A(c, 4)) gw32(A(c, 4), (uint32_t)((packets + 2) * v->out.unit_bytes));
    R32(c, 0);
}

BRIDGE(b_SoundConverterBeginConversion)
{
    struct converter *v = converter_of(A(c, 0));
    if (v) reset(v);
    R32(c, v ? 0 : (uint32_t)(int32_t)snd_paramErr);
}

static void deliver(struct produced *p, uint32_t out, uint32_t frames_out, uint32_t bytes_out)
{
    if (out && p->size) memcpy(g2h(out), p->bytes, p->size);
    if (frames_out) gw32(frames_out, p->units);
    if (bytes_out) gw32(bytes_out, p->size);
    free(p->bytes);
}

BRIDGE(b_SoundConverterConvertBuffer)
{
    struct converter *v = converter_of(A(c, 0));
    uint32_t in = A(c, 1), units = A(c, 2), out = A(c, 3);
    if (!v || (units && (!in || !out))) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    uint64_t size = (uint64_t)units * v->in.unit_bytes;
    struct produced p = {0};
    if (size > 0x40000000u || (units && !gmem_is_mapped(in, (uint32_t)size)) ||
        !run(v, units ? g2h(in) : NULL, snd_is_mp3(v->in.format) ? (uint32_t)size : units, &p)) {
        free(p.bytes);
        R32(c, (uint32_t)(int32_t)(units && !gmem_is_mapped(in, (uint32_t)size) ? snd_paramErr : snd_memFullErr));
        return;
    }
    deliver(&p, out, A(c, 4), A(c, 5));
    R32(c, 0);
}

BRIDGE(b_SoundConverterEndConversion)
{
    struct converter *v = converter_of(A(c, 0));
    if (!v) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    struct produced p = {0};
    if (v->out.pcm == P_NONE) encode_pending(v, &p, 1);
    deliver(&p, A(c, 1), A(c, 2), A(c, 3));
    R32(c, 0);
}

static void store_factor(const struct side *s, uint32_t info)
{
    gw32(info, 20);
    gw32(info + 4, s->ci.format);
    gw16(info + 8, (uint16_t)s->ci.id);
    gw16(info + 10, s->ci.samples_per_packet);
    gw16(info + 12, s->ci.bytes_per_packet);
    gw16(info + 14, (uint16_t)(s->ci.bytes_per_packet * s->channels));
    gw16(info + 16, s->ci.bytes_per_sample);
    gw16(info + 18, 0);
}

BRIDGE(b_SoundConverterGetInfo)
{
    struct converter *v = converter_of(A(c, 0));
    if (!v) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    if (A(c, 1) != siCompressionFactor_) {
        R32(c, (uint32_t)(int32_t)siUnknownInfoType_);
        return;
    }
    if (A(c, 2)) store_factor(&v->out, A(c, 2));
    R32(c, 0);
}

static uint32_t big32(uint32_t at)
{
    const uint8_t *p = g2h(at);
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int16_t wave_block(struct side *s, uint32_t atoms)
{
    if (!atoms) return siInvalidCompression_;
    for (uint32_t at = atoms, k = 0; k < 16 && gmem_is_mapped(at, 8); ++k) {
        uint32_t size = big32(at);
        if (big32(at + 4) == s->format && size >= 8 + 18 && gmem_is_mapped(at, size)) {
            uint32_t block = gr16(at + 8 + 12), each = block / s->channels, frames = 0;
            uint32_t head = s->format == 0x6d730002 ? 7 : 4;
            if (each <= head) return siInvalidCompression_;
            if (size >= 8 + 20) frames = gr16(at + 8 + 18);
            if (!frames) frames = (each - head) * 2 + (head == 7 ? 2 : 1);
            s->ci.bytes_per_packet = (uint16_t)each;
            s->ci.samples_per_packet = (uint16_t)frames;
            s->unit_bytes = each * s->channels;
            return snd_noErr;
        }
        if (size < 8 || !big32(at + 4)) break;
        at += size;
    }
    return siInvalidCompression_;
}

static int16_t qdesign_block(struct converter *v, uint32_t atoms)
{
    uint32_t size = 0;
    for (int k = 0; atoms && k < 16 && gmem_is_mapped(atoms + size, 8); ++k) {
        uint32_t n = big32(atoms + size), type = big32(atoms + size + 4);
        if (n < 8 || n > 0x10000 || !gmem_is_mapped(atoms + size, n)) break;
        size += n;
        if (!type) break;
    }
    struct qdesign *q = size ? qdesign_open(v->in.format, g2h(atoms), size) : NULL;
    if (!q || q->format.packet_bytes / v->in.channels > 0xffff) {
        qdesign_close(q);
        return snd_badFormat;
    }
    qdesign_close(v->qdesign);
    v->qdesign = q;
    v->in.ci.bytes_per_packet = (uint16_t)(q->format.packet_bytes / v->in.channels);
    v->in.ci.samples_per_packet = (uint16_t)q->format.packet_frames;
    v->in.unit_bytes = q->format.packet_bytes;
    return snd_noErr;
}

BRIDGE(b_SoundConverterSetInfo)
{
    struct converter *v = converter_of(A(c, 0));
    uint32_t selector = A(c, 1);
    if (!v) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    if (selector == siDecompressionParams_ && snd_is_wave_adpcm(v->in.format)) {
        R32(c, (uint32_t)(int32_t)wave_block(&v->in, A(c, 2)));
        return;
    }
    if (selector == siDecompressionParams_ && qdesign_knows(v->in.format)) {
        R32(c, (uint32_t)(int32_t)qdesign_block(v, A(c, 2)));
        return;
    }
    int known = selector == F('s', 'r', 'a', 't') || (selector == siClientAcceptsVBR_ && v->in.format == F('m', 'p', '4', 'a')) ||
                ((selector == siCompressionParams_ || selector == siDecompressionParams_) &&
                 (v->in.format == F('m', 'p', '4', 'a') || qdesign_knows(v->in.format) || v->in.format == 0x6d730055));
    R32(c, known ? 0 : (uint32_t)(int32_t)siUnknownInfoType_);
}

BRIDGE(b_SoundConverterFillBuffer)
{
    struct converter *v = converter_of(A(c, 0));
    uint32_t proc = A(c, 1), refcon = A(c, 2), out = A(c, 3), room = A(c, 4);
    uint32_t bytes_out = A(c, 5), frames_out = A(c, 6), flags_out = A(c, 7);
    if (!v || !proc || (room && !out)) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    uint32_t unit = v->out.unit_bytes ? v->out.unit_bytes : 1, written = 0, flags = 0;
    room -= room % unit;
    uint32_t cell = gcalloc(1, 4);
    for (;;) {
        uint32_t take = v->staged_bytes - v->staged_at;
        if (take > room - written) take = room - written;
        take -= take % unit;
        if (take) {
            memcpy(g2h(out + written), v->staged + v->staged_at, take);
            written += take;
            v->staged_at += take;
        }
        if (v->staged_at >= v->staged_bytes) v->staged_at = v->staged_bytes = 0;
        if (written + unit > room) {
            if (v->staged_bytes > v->staged_at) flags |= kSoundConverterHasLeftOverData_;
            break;
        }
        gw32(cell, 0);
        uint32_t args[2] = {cell, refcon};
        int got = (uint8_t)cpu_call(proc, args, 2) != 0;
        uint32_t desc = gr32(cell);
        if (!got || !desc) {
            flags |= kSoundConverterDidntFillBuffer_;
            break;
        }
        uint32_t frames = gr32(desc + 16), buffer = gr32(desc + 20);
        if (v->in.pcm == P_NONE) frames /= v->in.ci.samples_per_packet;
        if ((gr32(desc) & kExtendedSoundData_) && gmem_is_mapped(desc, 68)) {
            uint32_t extended = gr32(desc + 32);
            if ((extended & kExtendedSoundBufferSizeValid_) && (extended & kExtendedSoundSampleCountNotValid_) &&
                v->in.unit_bytes)
                frames = gr32(desc + 36) / v->in.unit_bytes;
        }
        uint64_t size = (uint64_t)frames * v->in.unit_bytes;
        if (snd_is_mp3(v->in.format)) {
            if ((gr32(desc) & kExtendedSoundData_) && gmem_is_mapped(desc, 68) &&
                (gr32(desc + 32) & kExtendedSoundBufferSizeValid_))
                size = gr32(desc + 36);
            frames = (uint32_t)size;
        }
        struct produced p = {v->staged, 0, v->staged_room, 0};
        if (!frames) continue;
        if (!buffer || size > 0x40000000u || !gmem_is_mapped(buffer, (uint32_t)size) || !run(v, g2h(buffer), frames, &p)) {
            v->staged = p.bytes;
            v->staged_room = p.room;
            flags |= kSoundConverterDidntFillBuffer_;
            break;
        }
        v->staged = p.bytes;
        v->staged_room = p.room;
        v->staged_bytes = p.size;
        v->staged_at = 0;
    }
    gfree(cell);
    if (bytes_out) gw32(bytes_out, written);
    if (frames_out) gw32(frames_out, written / unit);
    if (flags_out) gw32(flags_out, flags);
    R32(c, 0);
}

static const struct bridge_def defs[] = {
    BFN("_SoundConverterOpen", b_SoundConverterOpen),
    BFN("_SoundConverterClose", b_SoundConverterClose),
    BFN("_SoundConverterGetBufferSizes", b_SoundConverterGetBufferSizes),
    BFN("_SoundConverterBeginConversion", b_SoundConverterBeginConversion),
    BFN("_SoundConverterConvertBuffer", b_SoundConverterConvertBuffer),
    BFN("_SoundConverterEndConversion", b_SoundConverterEndConversion),
    BFN("_SoundConverterGetInfo", b_SoundConverterGetInfo),
    BFN("_SoundConverterSetInfo", b_SoundConverterSetInfo),
    BFN("_SoundConverterFillBuffer", b_SoundConverterFillBuffer),
};

void bridge_sound_converter_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
