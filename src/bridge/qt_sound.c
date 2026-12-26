#include <AudioToolbox/AudioToolbox.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>

#include "oldcodecs.h"
#include "qt_movie.h"
#include "qt_music.h"
#include "sound_internal.h"

enum {
    HISTORY = 16384,
    CHUNK = 4096,
    RUN_UP = 4096,
};

struct packet {
    int64_t frame;
    int64_t offset;
    uint32_t frames;
    uint32_t packets;
    uint32_t bytes;
    uint32_t dref;
};

struct qt_sound {
    struct qt_media *md;
    AudioConverterRef converter;
    struct snd_decoder mace;
    struct qdesign *qdesign;
    AudioStreamBasicDescription in;
    int channels;
    double rate;
    struct packet *packets;
    size_t count, next;
    uint32_t fed;
    uint8_t *data;
    uint32_t capacity;
    AudioStreamPacketDescription description;
    int64_t pos;
    int eof;
    float *history;
    uint32_t held;
    const float *music;
    uint32_t music_frames;
};

static pthread_mutex_t music_lock = PTHREAD_MUTEX_INITIALIZER;

static const uint8_t *find_atom(const uint8_t *p, uint32_t n, uint32_t type, uint32_t *size)
{
    uint32_t at = 0;
    while (at + 8 <= n) {
        uint32_t s = qt_be32(p + at), t = qt_be32(p + at + 4);
        if (s < 8 || at + s > n) break;
        if (t == type) {
            *size = s - 8;
            return p + at + 8;
        }
        at += s;
    }
    return NULL;
}

static uint32_t base_size(const uint8_t *d, uint32_t size)
{
    int16_t version;
    memcpy(&version, d + 16, 2);
    uint32_t base = 36;
    if (version == 1) base = 52;
    if (version == 2) {
        uint32_t own;
        memcpy(&own, d + 36, 4);
        base = own >= 72 ? own : 72;
    }
    return base <= size ? base : size;
}

static const uint8_t *cookie_of(uint32_t format, const uint8_t *ext, uint32_t n, uint32_t *size)
{
    uint32_t wn;
    const uint8_t *wave = find_atom(ext, n, QT_FOURCC('w', 'a', 'v', 'e'), &wn);
    const uint8_t *in = wave ? wave : ext;
    uint32_t in_n = wave ? wn : n;
    if (format == kAudioFormatMPEG4AAC) {
        uint32_t en;
        const uint8_t *esds = find_atom(in, in_n, QT_FOURCC('e', 's', 'd', 's'), &en);
        if (!esds && wave) esds = find_atom(ext, n, QT_FOURCC('e', 's', 'd', 's'), &en);
        if (!esds || en <= 4) return NULL;
        *size = en - 4;
        return esds + 4;
    }
    if (format == kAudioFormatAppleLossless) {
        uint32_t an;
        const uint8_t *alac = find_atom(in, in_n, QT_FOURCC('a', 'l', 'a', 'c'), &an);
        if (!alac && wave) alac = find_atom(ext, n, QT_FOURCC('a', 'l', 'a', 'c'), &an);
        if (!alac || an <= 4) return NULL;
        *size = an - 4;
        return alac + 4;
    }
    return NULL;
}

static uint32_t enda(const uint8_t *d, uint32_t size)
{
    uint32_t at = 36;
    int16_t version;
    memcpy(&version, d + 16, 2);
    if (version == 1) at = 52;
    while (at + 8 <= size) {
        uint32_t n = qt_be32(d + at), type = qt_be32(d + at + 4);
        if (n < 8 || at + n > size) break;
        if (type == QT_FOURCC('e', 'n', 'd', 'a') && n >= 10) return qt_be16(d + at + 8);
        if (type == QT_FOURCC('w', 'a', 'v', 'e')) {
            uint32_t in = at + 8;
            while (in + 8 <= at + n) {
                uint32_t m = qt_be32(d + in), t = qt_be32(d + in + 4);
                if (m < 8 || in + m > at + n) break;
                if (t == QT_FOURCC('e', 'n', 'd', 'a') && m >= 10) return qt_be16(d + in + 8);
                in += m;
            }
        }
        at += n;
    }
    return 0;
}

static int lpcm_format(const uint8_t *d, int *channels, int *bytes, double *rate)
{
    uint32_t ch, bits, flags;
    memcpy(rate, d + 40, 8);
    memcpy(&ch, d + 48, 4);
    memcpy(&bits, d + 56, 4);
    memcpy(&flags, d + 60, 4);
    int big = (flags & kAudioFormatFlagIsBigEndian) != 0, is_signed = (flags & kAudioFormatFlagIsSignedInteger) != 0;
    *channels = ch ? (int)ch : 1;
    *bytes = (int)(bits + 7) / 8;
    if (flags & kAudioFormatFlagIsFloat)
        return bits == 64 ? (big ? QT_PCM_F64BE : QT_PCM_F64LE) : bits == 32 ? (big ? QT_PCM_F32BE : QT_PCM_F32LE) : -1;
    switch (bits) {
    case 8: return is_signed ? QT_PCM_S8 : QT_PCM_U8;
    case 16: return big ? QT_PCM_S16BE : QT_PCM_S16LE;
    case 24: return big ? QT_PCM_S24BE : QT_PCM_S24LE;
    case 32: return big ? QT_PCM_S32BE : QT_PCM_S32LE;
    }
    return -1;
}

int qt_pcm_format(const struct qt_blob *d, int *channels, int *bytes, double *rate)
{
    if (d->size < 36) return -1;
    uint32_t type, sr;
    int16_t ch, bits;
    memcpy(&type, d->bytes + 4, 4);
    memcpy(&ch, d->bytes + 24, 2);
    memcpy(&bits, d->bytes + 26, 2);
    memcpy(&sr, d->bytes + 32, 4);
    *channels = ch > 0 ? ch : 1;
    *rate = sr / 65536.0;
    if (type == QT_FOURCC('l', 'p', 'c', 'm') && d->size >= 72) return lpcm_format(d->bytes, channels, bytes, rate);
    int little = enda(d->bytes, d->size) != 0;
    switch (type) {
    case QT_FOURCC('t', 'w', 'o', 's'):
    case QT_FOURCC('N', 'O', 'N', 'E'):
        *bytes = bits > 8 ? 2 : 1;
        return bits > 8 ? QT_PCM_S16BE : QT_PCM_S8;
    case QT_FOURCC('r', 'a', 'w', ' '): *bytes = 1; return QT_PCM_U8;
    case QT_FOURCC('s', 'o', 'w', 't'):
        *bytes = bits > 8 ? 2 : 1;
        return bits > 8 ? QT_PCM_S16LE : QT_PCM_S8;
    case QT_FOURCC('i', 'n', '2', '4'): *bytes = 3; return little ? QT_PCM_S24LE : QT_PCM_S24BE;
    case QT_FOURCC('i', 'n', '3', '2'): *bytes = 4; return little ? QT_PCM_S32LE : QT_PCM_S32BE;
    case QT_FOURCC('f', 'l', '3', '2'): *bytes = 4; return little ? QT_PCM_F32LE : QT_PCM_F32BE;
    case QT_FOURCC('f', 'l', '6', '4'): *bytes = 8; return little ? QT_PCM_F64LE : QT_PCM_F64BE;
    }
    return -1;
}

float qt_pcm_value(const uint8_t *s, int format)
{
    uint32_t u;
    uint64_t w;
    float f;
    double g;
    switch (format) {
    case QT_PCM_S8: return (int8_t)s[0] / 128.0f;
    case QT_PCM_U8: return (s[0] - 128) / 128.0f;
    case QT_PCM_S16BE: return (int16_t)qt_be16(s) / 32768.0f;
    case QT_PCM_S16LE: return (int16_t)(s[0] | s[1] << 8) / 32768.0f;
    case QT_PCM_S24BE:
        return (float)((int32_t)((uint32_t)s[0] << 24 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8) / 2147483648.0);
    case QT_PCM_S24LE:
        return (float)((int32_t)((uint32_t)s[2] << 24 | (uint32_t)s[1] << 16 | (uint32_t)s[0] << 8) / 2147483648.0);
    case QT_PCM_S32BE: return (float)((int32_t)qt_be32(s) / 2147483648.0);
    case QT_PCM_S32LE: memcpy(&u, s, 4); return (float)((int32_t)u / 2147483648.0);
    case QT_PCM_F32BE: u = qt_be32(s); memcpy(&f, &u, 4); return f;
    case QT_PCM_F32LE:
    case QT_PCM_F32: memcpy(&f, s, 4); return f;
    case QT_PCM_F64BE: w = qt_be64(s); memcpy(&g, &w, 8); return (float)g;
    case QT_PCM_F64LE: memcpy(&g, s, 8); return (float)g;
    }
    return 0;
}

static uint32_t format_id(uint32_t type)
{
    switch (type) {
    case QT_FOURCC('m', 'p', '4', 'a'): return kAudioFormatMPEG4AAC;
    case QT_FOURCC('m', 's', 0, 'U'): return kAudioFormatMPEGLayer3;
    }
    return type;
}

int qt_sound_compressed(uint32_t type)
{
    switch (type) {
    case QT_FOURCC('t', 'w', 'o', 's'):
    case QT_FOURCC('s', 'o', 'w', 't'):
    case QT_FOURCC('r', 'a', 'w', ' '):
    case QT_FOURCC('N', 'O', 'N', 'E'):
    case QT_FOURCC('i', 'n', '2', '4'):
    case QT_FOURCC('i', 'n', '3', '2'):
    case QT_FOURCC('f', 'l', '3', '2'):
    case QT_FOURCC('f', 'l', '6', '4'):
    case QT_FOURCC('l', 'p', 'c', 'm'):
    case 0: return 0;
    }
    return 1;
}

static void add_packet(struct qt_sound *s, size_t *capacity, const struct packet *p)
{
    if (s->count == *capacity) {
        *capacity = *capacity ? *capacity * 2 : 256;
        s->packets = realloc(s->packets, *capacity * sizeof(*s->packets));
    }
    s->packets[s->count++] = *p;
}

static void index_packets(struct qt_sound *s, uint32_t desc)
{
    struct qt_media *md = s->md;
    double per = s->rate / (md->scale > 0 ? md->scale : s->rate);
    uint32_t fpp = s->in.mFramesPerPacket ? s->in.mFramesPerPacket : 1, bpp = s->in.mBytesPerPacket;
    size_t capacity = 0;
    for (int k = 0; k < md->nruns; ++k) {
        const struct qt_run *r = &md->runs[k];
        if (r->desc != desc || !r->count) continue;
        if (!bpp) {
            uint32_t split = r->each > fpp && r->each % fpp == 0 && r->size % (r->each / fpp) == 0 ? r->each / fpp : 1;
            for (uint32_t i = 0; i < r->count * split; ++i) {
                struct packet p = {llround((r->start + (double)((int64_t)i * r->duration) / split) * per),
                                   r->offset + (int64_t)(r->size / split) * i,
                                   (uint32_t)llround(r->duration * per / split),
                                   1,
                                   r->size / split,
                                   r->dref};
                add_packet(s, &capacity, &p);
            }
            continue;
        }
        struct packet p = {llround((double)r->start * per), r->offset,
                           (uint32_t)llround((double)r->count * r->duration * per), 0, 0, r->dref};
        if (r->size >= bpp) {
            p.bytes = r->count * r->size;
            p.packets = p.bytes / bpp;
        } else {
            p.packets = (p.frames + fpp - 1) / fpp;
            p.bytes = p.packets * bpp;
        }
        if (p.packets) add_packet(s, &capacity, &p);
    }
}

static struct qt_sound *open_music(struct qt_media *md)
{
    pthread_mutex_lock(&music_lock);
    if (!md->music || md->music_samples != md->samples) {
        free(md->music);
        md->music = qt_music_render(md, &md->music_frames);
        md->music_samples = md->samples;
    }
    pthread_mutex_unlock(&music_lock);
    if (!md->music) return NULL;
    struct qt_sound *s = calloc(1, sizeof(*s));
    *s = (struct qt_sound){.md = md, .channels = 2, .rate = QT_MUSIC_RATE, .music = md->music, .music_frames = md->music_frames};
    return s;
}

struct qt_sound *qt_sound_open(struct qt_media *md, uint32_t desc)
{
    if (!md || !desc || (int)desc > md->ndescs) return NULL;
    if (md->type == QT_FOURCC('m', 'u', 's', 'i')) return open_music(md);
    const uint8_t *d = md->descs[desc - 1].bytes;
    uint32_t size = md->descs[desc - 1].size;
    if (size < 36) return NULL;
    uint32_t type;
    int16_t version, channels;
    uint32_t sr;
    memcpy(&type, d + 4, 4);
    memcpy(&version, d + 16, 2);
    memcpy(&channels, d + 24, 2);
    memcpy(&sr, d + 32, 4);
    if (!qt_sound_compressed(type)) return NULL;
    AudioStreamBasicDescription in = {0};
    in.mFormatID = format_id(type);
    in.mSampleRate = sr / 65536.0;
    in.mChannelsPerFrame = channels > 0 ? (UInt32)channels : 1;
    if (version == 2 && size >= 72) {
        double rate;
        uint32_t ch, bytes, frames;
        memcpy(&rate, d + 40, 8);
        memcpy(&ch, d + 48, 4);
        memcpy(&bytes, d + 64, 4);
        memcpy(&frames, d + 68, 4);
        in.mSampleRate = rate;
        if (ch) in.mChannelsPerFrame = ch;
        in.mBytesPerPacket = bytes;
        in.mFramesPerPacket = frames;
    } else if (version == 1 && size >= 52) {
        uint32_t frames;
        memcpy(&frames, d + 36, 4);
        in.mFramesPerPacket = frames;
    }
    uint32_t base = base_size(d, size), cookie_size = 0;
    const uint8_t *cookie = cookie_of(in.mFormatID, d + base, size - base, &cookie_size);
    AudioStreamBasicDescription filled = in;
    UInt32 n = sizeof(filled);
    struct qdesign *qdesign = NULL;
    if (qdesign_knows(type)) {
        if (!(qdesign = qdesign_open(type, d + base, size - base))) return NULL;
        in.mSampleRate = qdesign->format.rate;
        in.mChannelsPerFrame = (UInt32)qdesign->format.channels;
        in.mFramesPerPacket = qdesign->format.packet_frames;
        in.mBytesPerPacket = qdesign->format.packet_bytes;
    } else if (snd_is_mace(type)) {
        if (in.mChannelsPerFrame > 2) return NULL;
        in.mFramesPerPacket = 6;
        in.mBytesPerPacket = (type == QT_FOURCC('M', 'A', 'C', '3') ? 2 : 1) * in.mChannelsPerFrame;
    } else if (!AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, cookie_size, cookie, &n, &filled)) {
        if (!filled.mSampleRate) filled.mSampleRate = in.mSampleRate;
        if (!filled.mChannelsPerFrame) filled.mChannelsPerFrame = in.mChannelsPerFrame;
        in = filled;
    }
    if (in.mSampleRate <= 0 || !in.mChannelsPerFrame) return NULL;
    AudioStreamBasicDescription out = {0};
    out.mSampleRate = in.mSampleRate;
    out.mFormatID = kAudioFormatLinearPCM;
    out.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    out.mChannelsPerFrame = in.mChannelsPerFrame;
    out.mBitsPerChannel = 32;
    out.mFramesPerPacket = 1;
    out.mBytesPerFrame = out.mBytesPerPacket = 4 * out.mChannelsPerFrame;
    AudioConverterRef converter = NULL;
    if (!qdesign && !snd_is_mace(type) && (AudioConverterNew(&in, &out, &converter) || !converter)) return NULL;
    if (cookie && converter)
        AudioConverterSetProperty(converter, kAudioConverterDecompressionMagicCookie, cookie_size, cookie);
    struct qt_sound *s = calloc(1, sizeof(*s));
    s->md = md;
    s->converter = converter;
    s->qdesign = qdesign;
    s->in = in;
    s->channels = (int)in.mChannelsPerFrame;
    s->rate = in.mSampleRate;
    s->history = malloc(sizeof(float) * (size_t)(2 * HISTORY) * (size_t)s->channels);
    index_packets(s, desc);
    return s;
}

void qt_sound_format(const struct qt_sound *s, double *rate, int *channels)
{
    *rate = s->rate;
    *channels = s->channels;
}

void qt_sound_close(struct qt_sound *s)
{
    if (!s) return;
    if (s->converter) AudioConverterDispose(s->converter);
    qdesign_close(s->qdesign);
    free(s->packets);
    free(s->data);
    free(s->history);
    free(s);
}

static OSStatus feed(AudioConverterRef converter, UInt32 *count, AudioBufferList *list,
                     AudioStreamPacketDescription **descriptions, void *refcon)
{
    struct qt_sound *s = refcon;
    while (s->next < s->count && s->fed >= s->packets[s->next].packets) {
        ++s->next;
        s->fed = 0;
    }
    list->mBuffers[0].mNumberChannels = (UInt32)s->channels;
    if (s->next >= s->count) {
        *count = 0;
        list->mBuffers[0].mData = NULL;
        list->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }
    const struct packet *p = &s->packets[s->next];
    uint32_t bpp = s->in.mBytesPerPacket, take = 1, bytes = p->bytes;
    int64_t offset = p->offset;
    if (bpp) {
        take = *count ? *count : 1;
        if (take > p->packets - s->fed) take = p->packets - s->fed;
        offset += (int64_t)s->fed * bpp;
        bytes = take * bpp;
    }
    if (bytes > s->capacity) {
        s->capacity = bytes;
        s->data = realloc(s->data, bytes);
    }
    if (qt_media_read(s->md, p->dref, offset, s->data, bytes)) memset(s->data, 0, bytes);
    list->mBuffers[0].mData = s->data;
    list->mBuffers[0].mDataByteSize = bytes;
    if (descriptions) {
        s->description.mStartOffset = 0;
        s->description.mVariableFramesInPacket = 0;
        s->description.mDataByteSize = bytes;
        *descriptions = &s->description;
    }
    s->fed += take;
    *count = take;
    return noErr;
}

static void seek(struct qt_sound *s, int64_t frame)
{
    if (s->converter) AudioConverterReset(s->converter);
    memset(&s->mace, 0, sizeof(s->mace));
    qdesign_reset(s->qdesign);
    size_t low = 0, high = s->count;
    while (low < high) {
        size_t mid = (low + high) / 2;
        if (s->packets[mid].frame + s->packets[mid].frames <= frame) low = mid + 1;
        else high = mid;
    }
    s->held = 0;
    s->eof = 0;
    if (low >= s->count) {
        s->next = s->count;
        s->fed = 0;
        s->pos = frame;
        s->eof = 1;
        return;
    }
    if (s->in.mBytesPerPacket) {
        const struct packet *p = &s->packets[low];
        uint32_t fpp = s->in.mFramesPerPacket ? s->in.mFramesPerPacket : 1;
        int64_t into = frame > p->frame ? (frame - p->frame) / fpp : 0;
        if (into >= p->packets) into = p->packets - 1;
        if (!s->converter) {
            int64_t back = s->qdesign ? 2 : RUN_UP;
            for (; back > into && low; p = &s->packets[--low], into = p->packets) back -= into;
            into = into > back ? into - back : 0;
        }
        s->next = low;
        s->fed = (uint32_t)into;
        s->pos = p->frame + into * fpp;
        return;
    }
    s->next = low > 2 ? low - 2 : 0;
    s->fed = 0;
    s->pos = s->packets[s->next].frame;
}

static uint32_t decode(struct qt_sound *s)
{
    size_t ch = (size_t)s->channels;
    if (s->held > HISTORY) {
        memmove(s->history, s->history + (s->held - HISTORY) * ch, HISTORY * ch * sizeof(float));
        s->held = HISTORY;
    }
    AudioBufferList list;
    list.mNumberBuffers = 1;
    list.mBuffers[0].mNumberChannels = (UInt32)ch;
    list.mBuffers[0].mDataByteSize = (UInt32)(CHUNK * ch * sizeof(float));
    list.mBuffers[0].mData = s->history + (size_t)s->held * ch;
    UInt32 frames = CHUNK;
    if (s->qdesign) {
        UInt32 packets = 1;
        AudioBufferList input = {.mNumberBuffers = 1};
        feed(NULL, &packets, &input, NULL, s);
        float *samples = list.mBuffers[0].mData;
        const int16_t *whole = packets ? qdesign_decode(s->qdesign, input.mBuffers[0].mData) : NULL;
        frames = packets * s->in.mFramesPerPacket;
        for (size_t k = 0; k < frames * ch; ++k) samples[k] = whole[k] / 32768.0f;
        if (!frames) s->eof = 1;
        s->held += frames;
        s->pos += frames;
        return frames;
    }
    if (!s->converter) {
        UInt32 packets = CHUNK / s->in.mFramesPerPacket;
        AudioBufferList input = {.mNumberBuffers = 1};
        feed(NULL, &packets, &input, NULL, s);
        int8_t *bytes = (int8_t *)list.mBuffers[0].mData;
        float *samples = list.mBuffers[0].mData;
        frames = packets * s->in.mFramesPerPacket;
        snd_mace_decode(s->mace.mace, s->in.mFormatID, (uint32_t)ch, input.mBuffers[0].mData, packets, bytes);
        for (size_t k = frames * ch; k--;) samples[k] = (int16_t)(bytes[k] * 256 | (uint8_t)bytes[k]) / 32768.0f;
        if (!frames) s->eof = 1;
        s->held += frames;
        s->pos += frames;
        return frames;
    }
    OSStatus status = AudioConverterFillComplexBuffer(s->converter, feed, s, &frames, &list, NULL);
    if (status && !frames) {
        s->eof = 1;
        return 0;
    }
    if (!frames) s->eof = 1;
    s->held += frames;
    s->pos += frames;
    return frames;
}

void qt_mix_gains(int from, int to, float balance, float *gains)
{
    float b = balance < -1 ? -1 : balance > 1 ? 1 : balance;
    memset(gains, 0, sizeof(float) * (size_t)from * (size_t)to);
    if (from == 1) {
        gains[0] = to == 1 ? 1 : cosf((1 + b) * (float)M_PI_4);
        if (to > 1) gains[1] = sinf((1 + b) * (float)M_PI_4);
        return;
    }
    float side[2] = {b > 0 ? 1 - b : 1, b < 0 ? 1 + b : 1};
    for (int i = 0; i < from; ++i) {
        float g = i < 2 ? side[i] : 1;
        if (to == 1) {
            gains[i] = g * (float)M_SQRT1_2;
        } else if (i < to) {
            gains[i * to + i] = g;
        } else {
            gains[i * to + (i & 1)] = g * (float)M_SQRT1_2;
        }
    }
}

void qt_sound_read(struct qt_sound *s, int64_t frame, uint32_t count, float *out)
{
    size_t ch = (size_t)s->channels;
    memset(out, 0, (size_t)count * ch * sizeof(float));
    if (frame + count <= 0) return;
    if (s->music) {
        for (uint32_t k = 0; k < count; ++k)
            if (frame + k >= 0 && frame + k < s->music_frames) memcpy(out + 2 * k, s->music + 2 * (frame + k), 2 * sizeof(float));
        return;
    }
    uint32_t done = frame < 0 ? (uint32_t)-frame : 0;
    int64_t want = frame + done;
    if (want < s->pos - s->held || want > s->pos + (int64_t)s->rate) seek(s, want);
    while (done < count) {
        want = frame + done;
        int64_t low = s->pos - s->held;
        if (want < low) break;
        if (want < s->pos) {
            uint32_t take = (uint32_t)(s->pos - want);
            if (take > count - done) take = count - done;
            memcpy(out + (size_t)done * ch, s->history + (size_t)(want - low) * ch, (size_t)take * ch * sizeof(float));
            done += take;
            continue;
        }
        if (s->eof || !decode(s)) break;
    }
}
