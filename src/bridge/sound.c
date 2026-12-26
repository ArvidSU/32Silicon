#include "audio.h"
#include "handles.h"
#include "qt_internal.h"
#include "sound_internal.h"
#include "carbon_files.h"
#include "../log.h"

#include <errno.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/time.h>

#define FOURCC(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

enum {
    nullCmd = 0, quietCmd = 3, flushCmd = 4, reInitCmd = 5, waitCmd = 10, pauseCmd = 11, resumeCmd = 12,
    callBackCmd = 13, syncCmd = 14,
    freqDurationCmd = 40, restCmd = 41, freqCmd = 42, ampCmd = 43, timbreCmd = 44, getAmpCmd = 45, volumeCmd = 46,
    getVolumeCmd = 47, clockComponentCmd = 50, getClockComponentCmd = 51, scheduledSoundCmd = 52,
    linkSoundComponentsCmd = 53, waveTableCmd = 60, soundCmd = 80, bufferCmd = 81, rateCmd = 82, continueCmd = 83,
    doubleBufferCmd = 84, getRateCmd = 85, rateMultiplierCmd = 86, getRateMultiplierCmd = 87,
    dataOffsetFlag = 0x8000,
};

enum {
    noErr_ = 0, badChannel = -205, badFormat = -206, queueFull = -203, memFullErr_ = -108, paramErr_ = -50,
};

enum {
    CHAN_NEXT = 0, CHAN_FIRST_MOD = 4, CHAN_CALLBACK = 8, CHAN_USER_INFO = 12, CHAN_WAIT = 16, CHAN_IN_PROGRESS = 20,
    CHAN_FLAGS = 28, CHAN_QLENGTH = 30, CHAN_QHEAD = 32, CHAN_QTAIL = 34, CHAN_QUEUE = 36, STD_QLENGTH = 128,
    OUTPUT_RATE = 44100, OUTPUT_BITS = 16, FULL_VOLUME = 0x0100, RATE_22KHZ = 0x56ee8ba3,
};

enum {
    squareWaveSynth = 1, waveTableSynth = 3, sampledSynth = 5, kUseOptionalOutputDevice = -1,
    middleC = 60, scheduledSoundDoCallBack = 1 << 1,
};

enum {
    kSoundOutputDeviceType = FOURCC('s', 'd', 'e', 'v'), kMixerType = FOURCC('m', 'i', 'x', 'r'),
    kMixer16SubType = FOURCC('m', 'i', 'x', 'w'), siVolume = FOURCC('v', 'o', 'l', 'u'),
    siRateMultiplier = FOURCC('r', 'm', 'u', 'l'), siClockComponent = FOURCC('s', 'c', 'l', 'k'),
    siUnknownInfoType = -231, kSourcePaused = 1,
    kSoundComponentInitOutputDeviceSelect = 0x0001, kSoundComponentSetSourceSelect = 0x0002,
    kSoundComponentGetSourceSelect = 0x0003, kSoundComponentGetSourceDataSelect = 0x0004,
    kSoundComponentSetOutputSelect = 0x0005, kSoundComponentAddSourceSelect = 0x0101,
    kSoundComponentRemoveSourceSelect = 0x0102, kSoundComponentGetInfoSelect = 0x0103,
    kSoundComponentSetInfoSelect = 0x0104, kSoundComponentStartSourceSelect = 0x0105,
    kSoundComponentStopSourceSelect = 0x0106, kSoundComponentPauseSourceSelect = 0x0107,
    kSoundComponentPlaySourceBufferSelect = 0x0108, kNonPagingMixer = 1 << 10,
    SCD_SIZE = 28, PB_SIZE = 62, MIXER_MAX_FRAMES = 1 << 20, MIXER_MAX_HOOKS = 4096,
    MIXER_MAGIC = 0x6d697872, SOURCE_MAGIC = 0x6d737263,
};

enum {
    PB_DESC = 4, PB_FORMAT = 8, PB_CHANNELS = 12, PB_BITS = 14, PB_RATE = 16, PB_COUNT = 20, PB_BUFFER = 24,
    PB_MULTIPLIER = 32, PB_LEFT = 36, PB_RIGHT = 38, PB_QUALITY = 40, PB_MORE = 48, PB_COMPLETION = 52,
    PB_REFCON = 56,
};

enum sample_format { S_U8, S_S8, S_S16LE, S_S16BE, S_F32BE, S_F32LE, S_F64BE, S_S24BE, S_S32BE };

struct sound {
    uint32_t samples;
    const uint8_t *data;
    uint32_t frames;
    uint32_t channels;
    double rate;
    enum sample_format format;
};

/* What a sound header says, in the terms of a SoundComponentData. */
struct described {
    uint32_t format, rate, count, samples;
    uint16_t channels, bits;
    uint32_t loop_start, loop_end;
    uint8_t base;
};

struct channel {
    uint32_t magic;
    uint32_t guest;
    int owns_memory;
    int disposed;
    int16_t synth;
    struct audio_output out;
    int opened;
    int started;
    struct mixer *mixer;
    pthread_mutex_t lock;
    pthread_cond_t drained;
    uint32_t amplitude;
    uint32_t volume;
    uint32_t rate_multiplier;
    uint32_t sound_rate;
    uint32_t speed;
    struct described voice;
    int has_voice;
    uint32_t serial;
    int playing;
    int holding;
    int looping;
    int scheduled;
    uint8_t scheduled_callback[8];
    unsigned waiting;
    unsigned waits;
    int paused;
    int swallow;
    int advancing;
    pthread_t advancer;
    int chaining;
    uint32_t cells;
    uint32_t device;
    uint32_t source;
    uint32_t pb;
    uint32_t scratch;
    int refs;
    int unlinked;
    struct channel *next;
};

static pthread_mutex_t channels_lock = PTHREAD_MUTEX_INITIALIZER;
static struct channel *channels;
static _Atomic uint32_t next_serial = 1;
static _Atomic uint32_t default_volume = 0x01000100;
static _Atomic int output_muted;

static int16_t chan_q16(uint32_t chan, uint32_t offset)
{
    return (int16_t)gr16(chan + offset);
}

static void chan_w16(uint32_t chan, uint32_t offset, int16_t value)
{
    gw16(chan + offset, (uint16_t)value);
}

static struct channel *channel_acquire(uint32_t guest)
{
    if (!guest) return NULL;
    pthread_mutex_lock(&channels_lock);
    struct channel *c = channels;
    while (c && c->guest != guest) c = c->next;
    if (c) ++c->refs;
    pthread_mutex_unlock(&channels_lock);
    return c;
}

static struct channel *channel_acquire_serial(uint32_t serial)
{
    pthread_mutex_lock(&channels_lock);
    struct channel *c = channels;
    while (c && __atomic_load_n(&c->serial, __ATOMIC_RELAXED) != serial) c = c->next;
    if (c) ++c->refs;
    pthread_mutex_unlock(&channels_lock);
    return c;
}

static int32_t describe_header(uint32_t header, struct described *d)
{
    memset(d, 0, sizeof(*d));
    if (!header || !gmem_is_mapped(header, 22)) return badFormat;
    uint32_t pointer = gr32(header);
    uint8_t encode = gr8(header + 20);
    d->rate = gr32(header + 8);
    d->loop_start = gr32(header + 12);
    d->loop_end = gr32(header + 16);
    d->base = gr8(header + 21);
    if (encode == 0x00) {
        d->format = FOURCC('r', 'a', 'w', ' ');
        d->channels = 1;
        d->bits = 8;
        d->count = gr32(header + 4);
        d->samples = pointer ? pointer : header + 22;
        return noErr_;
    }
    if (encode != 0xff && encode != 0xfe) return siInvalidCompression_;
    if (!gmem_is_mapped(header, 64)) return badFormat;
    uint32_t channels = gr32(header + 4);
    if (!channels || channels > 2) return badFormat;
    d->channels = (uint16_t)channels;
    d->count = gr32(header + 22);
    d->samples = pointer ? pointer : header + 64;
    d->bits = gr16(header + (encode == 0xff ? 48 : 62));
    if (encode == 0xfe) {
        int16_t compression = (int16_t)gr16(header + 56);
        d->format = gr32(header + 40);
        if (compression == 3) d->format = FOURCC('M', 'A', 'C', '3');
        else if (compression == 4) d->format = FOURCC('M', 'A', 'C', '6');
        else if (compression > 0 || compression < -2) return siInvalidCompression_;
        else if (!compression && d->format == FOURCC('r', 'a', 'w', ' ') && d->bits == 16)
            d->format = FOURCC('t', 'w', 'o', 's');
    }
    if (!d->format || d->format == FOURCC('N', 'O', 'N', 'E'))
        d->format = d->bits == 8 ? FOURCC('r', 'a', 'w', ' ') : d->bits == 16 ? FOURCC('s', 'o', 'w', 't')
                                                                              : FOURCC('N', 'O', 'N', 'E');
    struct snd_cinfo ci;
    if (!snd_compression(-1, d->format, (int16_t)d->bits, &ci)) return siInvalidCompression_;
    d->count *= ci.samples_per_packet;
    return noErr_;
}

static uint32_t bytes_per_sample(enum sample_format f)
{
    return f == S_U8 || f == S_S8 ? 1 : f == S_S16LE || f == S_S16BE ? 2 : f == S_S24BE ? 3 : f == S_F64BE ? 8 : 4;
}

static int linear_format(uint32_t format, uint16_t bits, enum sample_format *out)
{
    switch (format) {
    case 0:
    case FOURCC('N', 'O', 'N', 'E'):
        *out = bits == 8 ? S_U8 : bits == 16 ? S_S16LE : S_F32LE;
        return bits == 8 || bits == 16 || bits == 32;
    case FOURCC('r', 'a', 'w', ' '):
        *out = S_U8;
        return bits == 8;
    case FOURCC('t', 'w', 'o', 's'):
        *out = bits == 8 ? S_S8 : bits == 24 ? S_S24BE : bits == 32 ? S_S32BE : S_S16BE;
        return 1;
    case FOURCC('s', 'o', 'w', 't'):
        *out = bits == 8 ? S_S8 : S_S16LE;
        return 1;
    case FOURCC('f', 'l', '3', '2'):
        *out = S_F32BE;
        return 1;
    case FOURCC('f', 'l', '6', '4'):
        *out = S_F64BE;
        return 1;
    case FOURCC('i', 'n', '2', '4'):
        *out = S_S24BE;
        return 1;
    case FOURCC('i', 'n', '3', '2'):
        *out = S_S32BE;
        return 1;
    }
    return 0;
}

static float widen8(uint8_t v)
{
    return ((int8_t)v * 256 + v) / 32768.0f;
}

static float sample(const struct sound *s, uint32_t frame, uint32_t channel)
{
    uint32_t bps = bytes_per_sample(s->format);
    const uint8_t *p = s->data + ((size_t)frame * s->channels + channel) * bps;
    switch (s->format) {
    case S_U8:
        return widen8((uint8_t)(p[0] ^ 0x80));
    case S_S8:
        return widen8(p[0]);
    case S_S16LE:
        return (int16_t)(p[0] | (p[1] << 8)) / 32768.0f;
    case S_S16BE:
        return (int16_t)((p[0] << 8) | p[1]) / 32768.0f;
    case S_F32LE: {
        float v;
        memcpy(&v, p, 4);
        return v;
    }
    case S_F32BE: {
        uint32_t bits = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
        float v;
        memcpy(&v, &bits, 4);
        return v;
    }
    case S_F64BE: {
        uint64_t bits = 0;
        for (int k = 0; k < 8; ++k) bits = bits << 8 | p[k];
        double v;
        memcpy(&v, &bits, 8);
        return (float)v;
    }
    case S_S24BE:
        return (int32_t)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8)) / 2147483648.0f;
    case S_S32BE:
        return (int32_t)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]) / 2147483648.0f;
    }
    return 0;
}

struct mix_buffer {
    struct sound sound;
    double position;
    uint32_t loop_start, loop_end;
    int16_t *decoded;
    uint32_t volume, multiplier;
    uint32_t pb, more, completion, refcon;
};

struct mix_source {
    uint32_t magic;
    uint32_t handle;
    struct mixer *mixer;
    struct mix_buffer *current;
    uint32_t volume;
    uint32_t multiplier;
    int paused;
    unsigned gen;
    uint32_t filled;
    struct snd_decoder decoder;
    struct mix_source *next;
};

struct mixer {
    uint32_t magic;
    pthread_mutex_t lock;
    uint32_t format, rate, frames;
    uint16_t channels, bits;
    uint32_t output, data, buffer, buffer_bytes;
    struct mix_source *sources;
    unsigned gen;
    uint32_t filled;
    int refs, closed;
};

static uint32_t mixer_component_handle;

static int sound_completed(uint32_t serial, uint32_t pb);
static void sound_loop(uint32_t serial, struct mix_buffer *b);

static uint32_t completion_routine(void)
{
    static uint32_t routine;
    if (!routine) routine = bridge_lookup("_s32_sound_completion");
    return routine;
}

static void buffer_free(struct mix_buffer *b)
{
    if (!b) return;
    free(b->decoded);
    free(b);
}

static void write_description(uint32_t at, uint32_t format, uint16_t channels, uint16_t bits, uint32_t rate,
                              uint32_t count, uint32_t buffer)
{
    gw32(at, 0);
    gw32(at + 4, format);
    gw16(at + 8, channels);
    gw16(at + 10, bits);
    gw32(at + 12, rate);
    gw32(at + 16, count);
    gw32(at + 20, buffer);
    gw32(at + 24, 0);
}

static int mixer_fit(struct mixer *m, uint32_t bytes)
{
    if (bytes <= m->buffer_bytes && m->buffer) return 1;
    uint32_t buffer = gcalloc(1, bytes ? bytes : 1);
    if (!buffer) return 0;
    if (m->buffer) gfree(m->buffer);
    m->buffer = buffer;
    m->buffer_bytes = bytes;
    return 1;
}

static void mixer_describe(struct mixer *m)
{
    mixer_fit(m, m->frames * m->channels * m->bits / 8);
    write_description(m->output, m->format, m->channels, m->bits, m->rate, m->frames, m->buffer);
}

static int32_t mixer_configure(struct mixer *m, uint32_t desc)
{
    uint32_t format = gr32(desc + 4);
    int16_t channels = (int16_t)gr16(desc + 8);
    uint16_t bits = gr16(desc + 10);
    uint32_t rate = gr32(desc + 12);
    int32_t count = (int32_t)gr32(desc + 16);
    if (bits != 8 && bits != 16) return siInvalidSampleSize_;
    if (format != (bits == 8 ? FOURCC('r', 'a', 'w', ' ') : FOURCC('s', 'o', 'w', 't'))) return badFormat;
    m->format = format;
    m->bits = bits;
    if (channels > 0) m->channels = channels >= 2 ? 2 : 1;
    if (rate) m->rate = rate;
    if (count > 0) m->frames = count < MIXER_MAX_FRAMES ? (uint32_t)count : MIXER_MAX_FRAMES;
    mixer_describe(m);
    return noErr_;
}

static struct mixer *mixer_new(void)
{
    struct mixer *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->magic = MIXER_MAGIC;
    pthread_mutex_init(&m->lock, NULL);
    m->format = FOURCC('s', 'o', 'w', 't');
    m->channels = 2;
    m->bits = OUTPUT_BITS;
    m->rate = (uint32_t)OUTPUT_RATE << 16;
    m->frames = 1024;
    m->output = gcalloc(1, SCD_SIZE);
    m->data = gcalloc(1, SCD_SIZE);
    mixer_describe(m);
    return m;
}

static void source_free(struct mix_source *s)
{
    buffer_free(s->current);
    handle_drop(s->handle);
    s->magic = 0;
    free(s);
}

static void mixer_free(struct mixer *m)
{
    while (m->sources) {
        struct mix_source *s = m->sources;
        m->sources = s->next;
        source_free(s);
    }
    gfree(m->output);
    gfree(m->data);
    if (m->buffer) gfree(m->buffer);
    pthread_mutex_destroy(&m->lock);
    m->magic = 0;
    free(m);
}

static int32_t mixer_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words);

static struct mixer *mixer_of(uint32_t instance)
{
    if (!qt_instance_is(instance, mixer_component)) return NULL;
    struct mixer *m = qt_instance_of(instance)->state;
    return m && m->magic == MIXER_MAGIC ? m : NULL;
}

static struct mix_source *source_of(struct mixer *m, uint32_t handle)
{
    if (!handle || !handle_is(handle)) return NULL;
    struct mix_source *s = handle_host(handle);
    if (!s || s->magic != SOURCE_MAGIC || (m && s->mixer != m)) return NULL;
    return s;
}

static struct mix_source *mixer_add_source(struct mixer *m)
{
    struct mix_source *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->magic = SOURCE_MAGIC;
    s->mixer = m;
    s->volume = FULL_VOLUME << 16 | FULL_VOLUME;
    s->multiplier = 0x10000;
    s->handle = handle_for_opaque(s);
    pthread_mutex_lock(&m->lock);
    struct mix_source **at = &m->sources;
    while (*at) at = &(*at)->next;
    *at = s;
    pthread_mutex_unlock(&m->lock);
    return s;
}

static uint32_t mix_render(struct mix_source *s, float *out, uint32_t room, uint32_t channels, uint32_t rate)
{
    struct mix_buffer *b = s->current;
    struct sound *snd = &b->sound;
    double out_rate = rate / 65536.0, in_rate = snd->rate > 0 ? snd->rate : out_rate;
    double step = out_rate > 0 ? in_rate * (s->multiplier / 65536.0) / out_rate : 1;
    if (snd->samples &&
        !gmem_is_mapped(snd->samples, snd->frames * snd->channels * bytes_per_sample(snd->format)))
        snd->frames = b->loop_end = 0;
    if (step <= 0) return snd->frames ? room : 0;
    uint32_t end = b->loop_end ? b->loop_end : snd->frames, n = 0;
    float left = (s->volume & 0xffff) / 256.0f, right = (s->volume >> 16) / 256.0f;
    for (; n < room; ++n, b->position += step) {
        if (b->position >= end) {
            if (!b->loop_end) break;
            b->position = b->loop_start + fmod(b->position - end, b->loop_end - b->loop_start);
        }
        uint32_t i = (uint32_t)b->position, next = i + 1 < end ? i + 1 : b->loop_end ? b->loop_start : i;
        float frac = (float)(b->position - i);
        float l = sample(snd, i, 0), r = snd->channels > 1 ? sample(snd, i, 1) : l;
        if (frac > 0) {
            float l2 = sample(snd, next, 0), r2 = snd->channels > 1 ? sample(snd, next, 1) : l2;
            l += (l2 - l) * frac;
            r += (r2 - r) * frac;
        }
        l *= left;
        r *= right;
        if (channels == 1) {
            out[n] += (l + r) / 2;
        } else {
            out[2 * n] += l;
            out[2 * n + 1] += r;
        }
    }
    return n;
}

static int32_t mixer_play(struct mixer *m, uint32_t handle, uint32_t pb, uint32_t actions);

static int completion_call(uint32_t routine, uint32_t *pb)
{
    uint32_t cell = gcalloc(1, 4);
    gw32(cell, *pb);
    int again = (audio_guest_call(routine, &cell, 1) & 0xff) != 0;
    *pb = gr32(cell);
    gfree(cell);
    return again;
}

static void buffer_finished(struct mixer *m, uint32_t handle, struct mix_buffer *b)
{
    uint32_t pb = b->pb;
    if (b->completion == completion_routine()) sound_completed(b->refcon, 0);
    else if ((b->more && completion_call(b->more, &pb)) || (b->completion && completion_call(b->completion, &pb)))
        mixer_play(m, handle, pb, 0);
}

static void mix_fill(struct mixer *m, float *mix, uint32_t frames, uint32_t channels, uint32_t rate)
{
    unsigned gen = ++m->gen, hooks = 0;
    m->filled = 0;
restart:
    for (struct mix_source *s = m->sources; s; s = s->next) {
        if (s->gen != gen) {
            s->gen = gen;
            s->filled = 0;
        }
        while (!s->paused && s->filled < frames && s->current && hooks < MIXER_MAX_HOOKS) {
            struct mix_buffer *b = s->current;
            s->filled += mix_render(s, mix + (size_t)s->filled * channels, frames - s->filled, channels, rate);
            if (s->filled > m->filled) m->filled = s->filled;
            if (b->loop_end || b->position < b->sound.frames) continue;
            uint32_t handle = s->handle;
            s->current = NULL;
            if (b->more || b->completion) {
                ++hooks;
                pthread_mutex_unlock(&m->lock);
                buffer_finished(m, handle, b);
                buffer_free(b);
                pthread_mutex_lock(&m->lock);
                if (m->closed) return;
                goto restart;
            }
            buffer_free(b);
        }
    }
}

static void mix_store(uint8_t *p, const float *mix, size_t count, uint32_t format)
{
    for (size_t k = 0; k < count; ++k) {
        float v = mix[k];
        if (format == FOURCC('r', 'a', 'w', ' ')) {
            long x = lrintf(v * 128.0f) + 128;
            p[k] = (uint8_t)(x < 0 ? 0 : x > 255 ? 255 : x);
        } else if (format == FOURCC('f', 'l', '3', '2')) {
            v = v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v;
            uint32_t bits;
            memcpy(&bits, &v, 4);
            bits = __builtin_bswap32(bits);
            memcpy(p + 4 * k, &bits, 4);
        } else {
            long x = (long)floorf(v * 32768.0f);
            uint16_t y = (uint16_t)(int16_t)(x < -32768 ? -32768 : x > 32767 ? 32767 : x);
            if (format == FOURCC('t', 'w', 'o', 's')) y = (uint16_t)(y << 8 | y >> 8);
            memcpy(p + 2 * k, &y, 2);
        }
    }
}

static int32_t mixer_pull(struct mixer *m, uint32_t out)
{
    pthread_mutex_lock(&m->lock);
    uint32_t frames = m->frames, format = m->format, rate = m->rate;
    uint16_t channels = m->channels, bits = m->bits;
    int sounding = 0;
    for (struct mix_source *s = m->sources; s && !sounding; s = s->next) sounding = !s->paused && s->current;
    uint32_t produced = 0;
    if (sounding) {
        float *mix = calloc((size_t)frames * channels, sizeof(float));
        if (mix) {
            ++m->refs;
            mix_fill(m, mix, frames, channels, rate);
            --m->refs;
            if (!m->closed && mixer_fit(m, frames * channels * bits / 8)) {
                produced = m->filled;
                mix_store(g2h(m->buffer), mix, (size_t)produced * channels, format);
            }
            free(mix);
        }
    }
    int gone = m->closed;
    if (!gone) {
        write_description(m->data, format, produced ? channels : 0, bits, rate, produced, m->buffer);
        gw32(m->data + 24, produced);
    }
    int dead = gone && !m->refs;
    uint32_t data = gone ? 0 : m->data;
    pthread_mutex_unlock(&m->lock);
    if (dead) mixer_free(m);
    if (audio_trace()) audio_log("mixer pull %u frames", produced);
    if (out) gw32(out, data);
    return gone ? badComponentInstance : noErr_;
}

static int32_t buffer_load(struct snd_decoder *decoder, struct mix_buffer *b, uint32_t pb)
{
    struct sound *s = &b->sound;
    uint32_t format = gr32(pb + PB_FORMAT);
    uint16_t bits = gr16(pb + PB_BITS);
    s->channels = gr16(pb + PB_CHANNELS);
    s->rate = gr32(pb + PB_RATE) / 65536.0;
    s->frames = gr32(pb + PB_COUNT);
    s->samples = gr32(pb + PB_BUFFER);
    if (s->channels < 1 || s->channels > 2) return badFormat;
    if (s->frames && !s->samples) return paramErr_;
    if (decoder->format != format) memset(decoder, 0, sizeof(*decoder));
    decoder->format = format;
    if (linear_format(format, bits, &s->format)) {
        s->data = g2h(s->samples);
    } else if (snd_is_compressed(format)) {
        struct snd_cinfo ci;
        snd_compression(-1, format, (int16_t)bits, &ci);
        uint32_t frames = 0, packets = (uint32_t)(((uint64_t)s->frames + ci.samples_per_packet - 1) / ci.samples_per_packet);
        uint64_t bytes = (uint64_t)packets * ci.bytes_per_packet * s->channels;
        if (bytes > 0x40000000u || (bytes && !gmem_is_mapped(s->samples, (uint32_t)bytes))) return badFormat;
        if (packets) b->decoded = snd_decode(decoder, format, s->channels, s->rate, g2h(s->samples), packets, &frames);
        if (packets && !b->decoded) return badFormat;
        if (frames < s->frames) s->frames = frames;
        s->data = (const uint8_t *)b->decoded;
        s->samples = 0;
        s->format = S_S16LE;
    } else {
        return siInvalidCompression_;
    }
    b->multiplier = gr32(pb + PB_MULTIPLIER);
    b->volume = (uint32_t)gr16(pb + PB_RIGHT) << 16 | gr16(pb + PB_LEFT);
    b->pb = pb;
    b->more = gr32(pb + PB_MORE);
    b->completion = gr32(pb + PB_COMPLETION);
    b->refcon = gr32(pb + PB_REFCON);
    if (b->completion && b->completion == completion_routine()) sound_loop(b->refcon, b);
    return noErr_;
}

static int32_t mixer_play(struct mixer *m, uint32_t handle, uint32_t pb, uint32_t actions)
{
    if (!pb || !gmem_is_mapped(pb, PB_SIZE)) return paramErr_;
    struct mix_buffer *b = calloc(1, sizeof(*b));
    if (!b) return memFullErr_;
    struct snd_decoder decoder = {0};
    pthread_mutex_lock(&m->lock);
    struct mix_source *s = source_of(m, handle);
    if (s) decoder = s->decoder;
    pthread_mutex_unlock(&m->lock);
    int32_t err = buffer_load(&decoder, b, pb);
    if (err) {
        buffer_free(b);
        return err;
    }
    pthread_mutex_lock(&m->lock);
    s = source_of(m, handle);
    if (s) {
        s->decoder = decoder;
        struct mix_buffer *old = s->current;
        s->current = b;
        s->volume = b->volume;
        s->multiplier = b->multiplier;
        s->paused = (actions & kSourcePaused) != 0;
        b = old;
    }
    pthread_mutex_unlock(&m->lock);
    buffer_free(b);
    return s ? noErr_ : paramErr_;
}

static int32_t mixer_sources(struct mixer *m, uint16_t selector, int16_t count, uint32_t list)
{
    if (count <= 0) return noErr_;
    if (!list || !gmem_is_mapped(list, 4 * (uint32_t)count)) return paramErr_;
    pthread_mutex_lock(&m->lock);
    for (int16_t k = 0; k < count; ++k) {
        struct mix_source *s = source_of(m, gr32(list + 4 * (uint32_t)k));
        if (!s) continue;
        if (selector == kSoundComponentStopSourceSelect) {
            s->decoder.format = 0;
            buffer_free(s->current);
            s->current = NULL;
            s->paused = 0;
        } else {
            s->paused = selector == kSoundComponentPauseSourceSelect;
        }
    }
    pthread_mutex_unlock(&m->lock);
    return noErr_;
}

static int32_t mixer_info(struct mixer *m, uint32_t handle, uint32_t selector, uint32_t value, int set)
{
    pthread_mutex_lock(&m->lock);
    int32_t err = noErr_;
    struct mix_source *s = source_of(m, handle);
    uint32_t *field = !s ? NULL : selector == siVolume ? &s->volume : selector == siRateMultiplier ? &s->multiplier : NULL;
    if (!s) err = badChannel;
    else if (!field) err = selector == siClockComponent ? cantFindHandler : siUnknownInfoType;
    else if (set) *field = value;
    else if (value) gw32(value, *field);
    pthread_mutex_unlock(&m->lock);
    return err;
}

static int32_t mixer_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    uint32_t a0 = words > 0 ? args[0] : 0, a1 = words > 1 ? args[1] : 0, a2 = words > 2 ? args[2] : 0;
    struct mixer *m = self->state;
    switch (selector) {
    case kComponentOpenSelect:
        self->state = mixer_new();
        return self->state ? noErr_ : memFullErr_;
    case kComponentCloseSelect:
        self->state = NULL;
        if (m) {
            pthread_mutex_lock(&m->lock);
            m->closed = 1;
            int dead = !m->refs;
            pthread_mutex_unlock(&m->lock);
            if (dead) mixer_free(m);
        }
        return noErr_;
    case kComponentVersionSelect:
        return 0x00030000;
    case kComponentCanDoSelect: {
        int16_t asked = (int16_t)a0;
        return (asked >= kComponentVersionSelect && asked <= kComponentOpenSelect) ||
               (asked >= kSoundComponentInitOutputDeviceSelect && asked <= kSoundComponentSetOutputSelect) ||
               (asked >= kSoundComponentAddSourceSelect && asked <= kSoundComponentPlaySourceBufferSelect);
    }
    }
    if (!m) return badComponentInstance;
    switch (selector) {
    case kSoundComponentInitOutputDeviceSelect:
    case kSoundComponentSetSourceSelect:
        return noErr_;
    case kSoundComponentGetSourceSelect:
        if (a1) gw32(a1, 0);
        return noErr_;
    case kSoundComponentGetSourceDataSelect:
        return mixer_pull(m, a0);
    case kSoundComponentSetOutputSelect: {
        if (!a0) return paramErr_;
        pthread_mutex_lock(&m->lock);
        int32_t err = mixer_configure(m, a0);
        pthread_mutex_unlock(&m->lock);
        if (audio_trace()) {
            char f[16];
            audio_log("mixer output %s %u ch %u bits %.0f Hz %u frames: %d", audio_fourcc(m->format, f), m->channels,
                      m->bits, m->rate / 65536.0, m->frames, err);
        }
        if (a1) gw32(a1, m->output);
        return err;
    }
    case kSoundComponentAddSourceSelect: {
        struct mix_source *s = mixer_add_source(m);
        if (s && a0) gw32(a0, s->handle);
        return s ? noErr_ : memFullErr_;
    }
    case kSoundComponentRemoveSourceSelect: {
        pthread_mutex_lock(&m->lock);
        struct mix_source *s = source_of(m, a0);
        if (s) {
            for (struct mix_source **at = &m->sources; *at; at = &(*at)->next) {
                if (*at == s) {
                    *at = s->next;
                    break;
                }
            }
            source_free(s);
        }
        pthread_mutex_unlock(&m->lock);
        return s ? noErr_ : paramErr_;
    }
    case kSoundComponentGetInfoSelect:
    case kSoundComponentSetInfoSelect:
        return mixer_info(m, a0, a1, a2, selector == kSoundComponentSetInfoSelect);
    case kSoundComponentStartSourceSelect:
    case kSoundComponentStopSourceSelect:
    case kSoundComponentPauseSourceSelect:
        return mixer_sources(m, (uint16_t)selector, (int16_t)a0, a1);
    case kSoundComponentPlaySourceBufferSelect:
        return mixer_play(m, a0, a1, a2);
    default:
        return badComponentSelector;
    }
}

static int32_t decompressor_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    (void)self;
    switch (selector) {
    case kComponentOpenSelect:
    case kComponentCloseSelect:
        return noErr_;
    case kComponentVersionSelect:
        return 0x00030000;
    case kComponentCanDoSelect: {
        int16_t asked = words ? (int16_t)args[0] : 0;
        return asked >= kComponentVersionSelect && asked <= kComponentOpenSelect;
    }
    }
    return badComponentSelector;
}

static void register_decompressors(void)
{
    UInt32 size = 0;
    if (AudioFormatGetPropertyInfo(kAudioFormatProperty_DecodeFormatIDs, 0, NULL, &size) || !size) return;
    UInt32 *ids = malloc(size);
    if (!ids) return;
    if (!AudioFormatGetProperty(kAudioFormatProperty_DecodeFormatIDs, 0, NULL, &size, ids)) {
        for (UInt32 k = 0; k < size / sizeof(*ids); ++k) {
            if (ids[k] == kAudioFormatLinearPCM) continue;
            qt_register_builtin(FOURCC('s', 'd', 'e', 'c'), ids[k], FOURCC('a', 'p', 'p', 'l'), 0, "Sound Decompressor",
                                "Decodes compressed sound", decompressor_component);
        }
    }
    free(ids);
}

void qt_sound_mixer_init(void)
{
    register_decompressors();
    mixer_component_handle = qt_register_builtin(kMixerType, kMixer16SubType, FOURCC('a', 'p', 'p', 'l'),
                                                 0x200c0d, "Apple Mixer", "Mixes sound sources", mixer_component);
}

static OSStatus render(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                       UInt32 frames, AudioBufferList *io)
{
    struct mixer *m = ((struct channel *)refcon)->mixer;
    float *out = io->mBuffers[0].mData;
    memset(out, 0, io->mBuffers[0].mDataByteSize);
    pthread_mutex_lock(&m->lock);
    mix_fill(m, out, frames, 2, (uint32_t)OUTPUT_RATE << 16);
    pthread_mutex_unlock(&m->lock);
    uint32_t master = atomic_load(&output_muted) ? 0 : atomic_load(&default_volume);
    if (master != 0x01000100) {
        float left = (master & 0xffff) / 256.0f, right = (master >> 16) / 256.0f;
        for (UInt32 k = 0; k < frames; ++k) {
            out[2 * k] *= left;
            out[2 * k + 1] *= right;
        }
    }
    return noErr;
}

static int ensure_output(struct channel *c)
{
    if (c->opened) return 0;
    AudioStreamBasicDescription f = {0};
    f.mSampleRate = OUTPUT_RATE;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    f.mBitsPerChannel = 32;
    f.mChannelsPerFrame = 2;
    f.mFramesPerPacket = 1;
    f.mBytesPerFrame = f.mBytesPerPacket = 8;
    OSStatus s = audio_output_open(&c->out, &f, render, c, "sound");
    if (s) {
        s32_warn("audio: could not open an output for a sound channel (%d)", (int)s);
        return -1;
    }
    c->opened = 1;
    return 0;
}

static void ensure_started(struct channel *ch)
{
    static pthread_mutex_t starting = PTHREAD_MUTEX_INITIALIZER;
    if (!ch->mixer || __atomic_load_n(&ch->started, __ATOMIC_ACQUIRE)) return;
    pthread_mutex_unlock(&ch->lock);
    pthread_mutex_lock(&starting);
    if (!ch->started && !ensure_output(ch) && audio_output_start(&ch->out) == noErr)
        __atomic_store_n(&ch->started, 1, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&starting);
    pthread_mutex_lock(&ch->lock);
}

static void channel_free(struct channel *ch)
{
    if (ch->mixer) mixer_free(ch->mixer);
    if (ch->owns_memory) gfree(ch->guest);
    gfree(ch->cells);
    gfree(ch->pb);
    gfree(ch->scratch);
    pthread_cond_destroy(&ch->drained);
    pthread_mutex_destroy(&ch->lock);
    free(ch);
}

static void channel_release(struct channel *ch)
{
    pthread_mutex_lock(&channels_lock);
    int dead = --ch->refs == 0 && ch->unlinked;
    pthread_mutex_unlock(&channels_lock);
    if (dead) channel_free(ch);
}

static void channel_unlink(struct channel *ch)
{
    pthread_mutex_lock(&channels_lock);
    for (struct channel **p = &channels; *p; p = &(*p)->next) {
        if (*p == ch) {
            *p = ch->next;
            break;
        }
    }
    ch->unlinked = 1;
    int dead = !ch->refs;
    pthread_mutex_unlock(&channels_lock);
    if (dead) channel_free(ch);
}

/* A channel without a device of its own has a private mixer, which is called with the channel locked. */
static int32_t source_call(struct channel *ch, int16_t selector, uint32_t a, uint32_t b, uint32_t c, unsigned words)
{
    uint32_t args[3] = {a, b, c};
    if (ch->mixer) {
        if (selector == kSoundComponentStopSourceSelect) return mixer_sources(ch->mixer, (uint16_t)selector, (int16_t)a, b);
        return mixer_info(ch->mixer, a, b, c, selector == kSoundComponentSetInfoSelect);
    }
    pthread_mutex_unlock(&ch->lock);
    int32_t err = qt_component_call(ch->device, selector, args, words);
    pthread_mutex_lock(&ch->lock);
    return err;
}

static int32_t source_set(struct channel *ch, uint32_t selector, uint32_t value)
{
    return source_call(ch, kSoundComponentSetInfoSelect, ch->source, selector, value, 3);
}

static int32_t source_get(struct channel *ch, uint32_t selector, uint32_t *value)
{
    gw32(ch->scratch, 0);
    int32_t err = source_call(ch, kSoundComponentGetInfoSelect, ch->source, selector, ch->scratch, 3);
    *value = gr32(ch->scratch);
    return err;
}

static int32_t source_stop(struct channel *ch)
{
    ch->serial = 0;
    ch->playing = ch->holding = ch->looping = ch->scheduled = 0;
    gw32(ch->scratch, ch->source);
    return source_call(ch, kSoundComponentStopSourceSelect, 1, ch->scratch, 0, 2);
}

static uint32_t source_volume(const struct channel *ch)
{
    uint32_t amplitude = ch->amplitude ? ch->amplitude + 1 : 0;
    return ((ch->volume >> 16) * amplitude >> 8) << 16 | ((ch->volume & 0xffff) * amplitude >> 8 & 0xffff);
}

static void sound_loop(uint32_t serial, struct mix_buffer *b)
{
    struct channel *ch = serial ? channel_acquire_serial(serial) : NULL;
    if (!ch) return;
    const struct described *v = &ch->voice;
    if (ch->looping && v->loop_start < v->loop_end && v->loop_end <= b->sound.frames) {
        b->loop_start = v->loop_start;
        b->loop_end = v->loop_end;
    }
    channel_release(ch);
}

static int32_t play_described(struct channel *ch, const struct described *d, uint32_t multiplier, int held,
                              uint32_t actions)
{
    uint32_t pb = ch->pb, volume = source_volume(ch), serial = atomic_fetch_add(&next_serial, 1);
    if (!serial) serial = atomic_fetch_add(&next_serial, 1);
    memset(g2h(pb), 0, PB_SIZE);
    gw32(pb, PB_SIZE);
    write_description(pb + PB_DESC, d->format, d->channels, d->bits, d->rate, d->count, d->samples);
    gw32(pb + PB_MULTIPLIER, multiplier);
    gw16(pb + PB_LEFT, (uint16_t)volume);
    gw16(pb + PB_RIGHT, (uint16_t)(volume >> 16));
    gw32(pb + PB_QUALITY, 1);
    gw32(pb + PB_COMPLETION, completion_routine());
    gw32(pb + PB_REFCON, serial);
    if (audio_trace()) {
        char f[16];
        audio_log("snd channel 0x%08x: buffer %s %u ch %u bits %.0f Hz %u samples, rate 0x%x", ch->guest,
                  audio_fourcc(d->format, f), d->channels, d->bits, d->rate / 65536.0, d->count, multiplier);
    }
    __atomic_store_n(&ch->serial, serial, __ATOMIC_RELAXED);
    ch->playing = !(actions & kSourcePaused);
    ch->holding = held;
    ch->scheduled = 0;
    if (held) ch->waiting = 0;
    ch->sound_rate = d->rate;
    ch->speed = multiplier;
    int32_t err = noErr_;
    struct mix_source *s = ch->mixer || ch->chaining == 1 ? source_of(ch->mixer, ch->source) : NULL;
    if (s) {
        err = mixer_play(s->mixer, ch->source, pb, actions);
    } else if (ch->chaining) {
        ch->chaining = 3;
    } else {
        uint32_t args[3] = {ch->source, pb, actions};
        pthread_mutex_unlock(&ch->lock);
        err = qt_component_call(ch->device, kSoundComponentPlaySourceBufferSelect, args, 3);
        pthread_mutex_lock(&ch->lock);
    }
    if (err && ch->serial == serial) ch->playing = ch->holding = 0;
    if (!err && !(actions & kSourcePaused)) ensure_started(ch);
    return err;
}

static void call_callback(struct channel *c, uint16_t cmd, int16_t param1, uint32_t param2)
{
    uint32_t callback = gr32(c->guest + CHAN_CALLBACK);
    if (!callback) return;
    uint32_t cell = gcalloc(1, 8);
    gw16(cell, cmd);
    gw16(cell + 2, (uint16_t)param1);
    gw32(cell + 4, param2);
    uint32_t args[2] = {c->guest, cell};
    pthread_mutex_unlock(&c->lock);
    audio_guest_call(callback, args, 2);
    gfree(cell);
    pthread_mutex_lock(&c->lock);
}

static void reply16(uint32_t address, uint16_t value)
{
    if (address && gmem_is_mapped(address, 2)) gw16(address, value);
}

static void reply32(uint32_t address, uint32_t value)
{
    if (address && gmem_is_mapped(address, 4)) gw32(address, value);
}

static int pop_command(struct channel *c, uint16_t *cmd, int16_t *param1, uint32_t *param2)
{
    int16_t length = chan_q16(c->guest, CHAN_QLENGTH);
    int16_t head = chan_q16(c->guest, CHAN_QHEAD);
    int16_t tail = chan_q16(c->guest, CHAN_QTAIL);
    if (length <= 0 || head < 0 || head >= length) return 0;
    uint32_t slot = c->guest + CHAN_QUEUE + (uint32_t)head * 8;
    *cmd = gr16(slot);
    *param1 = (int16_t)gr16(slot + 2);
    *param2 = gr32(slot + 4);
    int16_t next = (int16_t)((head + 1) % length);
    chan_w16(c->guest, CHAN_QHEAD, next == tail ? -1 : next);
    return 1;
}

static int32_t advance(struct channel *ch);

struct pending_wait {
    uint32_t guest;
    unsigned id;
    dispatch_source_t timer;
};

static void wait_over(void *context)
{
    struct pending_wait *w = context;
    struct channel *ch = channel_acquire(w->guest);
    if (ch) {
        pthread_mutex_lock(&ch->lock);
        if (ch->waiting == w->id) {
            ch->waiting = 0;
            if (ch->looping && ch->playing) source_stop(ch);
            advance(ch);
        }
        pthread_mutex_unlock(&ch->lock);
        channel_release(ch);
    }
    dispatch_source_cancel(w->timer);
    dispatch_release(w->timer);
    free(w);
}

static void start_wait(struct channel *ch, uint16_t half_milliseconds)
{
    static _Atomic unsigned ids = 1;
    struct pending_wait *w = half_milliseconds ? calloc(1, sizeof(*w)) : NULL;
    if (!w) return;
    w->guest = ch->guest;
    w->id = ch->waiting = atomic_fetch_add(&ids, 1);
    w->timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, DISPATCH_TIMER_STRICT,
                                      dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0));
    dispatch_set_context(w->timer, w);
    dispatch_source_set_event_handler_f(w->timer, wait_over);
    dispatch_source_set_timer(w->timer, dispatch_time(DISPATCH_TIME_NOW, half_milliseconds * (int64_t)NSEC_PER_MSEC / 2),
                              DISPATCH_TIME_FOREVER, 0);
    dispatch_activate(w->timer);
}

static int32_t play_note(struct channel *ch, uint32_t note)
{
    if (!ch->has_voice) return noErr_;
    double pitch = note > 127 ? 1 : pow(2, ((int)note - (ch->voice.base ? ch->voice.base : middleC)) / 12.0);
    struct described d = ch->voice;
    if (d.loop_start < d.loop_end && d.loop_end < d.count) d.count = d.loop_end;
    ch->looping = 1;
    return play_described(ch, &d, (uint32_t)llround(ch->rate_multiplier * pitch), 0, 0);
}

/* Ending a buffer runs the queue up to the next one, which is lost; what follows it waits for another command. */
static int32_t quiet(struct channel *ch)
{
    int held = ch->holding;
    ch->holding = 0;
    ch->serial = 0;
    ch->waiting = 0;
    if (ch->advancing) {
        ch->swallow = !pthread_equal(ch->advancer, pthread_self());
    } else if (held) {
        ch->swallow = 1;
        advance(ch);
    }
    return source_stop(ch);
}

static int32_t execute(struct channel *ch, uint16_t cmd, int16_t param1, uint32_t param2, int immediate)
{
    if (audio_trace()) audio_log("snd channel 0x%08x %s cmd %u param1 %d param2 0x%08x", ch->guest,
                                 immediate ? "immediate" : "queued", cmd, param1, param2);
    gw16(ch->guest + CHAN_IN_PROGRESS, cmd);
    gw16(ch->guest + CHAN_IN_PROGRESS + 2, (uint16_t)param1);
    gw32(ch->guest + CHAN_IN_PROGRESS + 4, param2);
    struct described d;
    uint32_t value;
    int32_t err;
    switch (cmd & 0x7fff) {
    case nullCmd:
    case reInitCmd:
    case syncCmd:
    case clockComponentCmd:
    case linkSoundComponentsCmd:
    case doubleBufferCmd:
        return noErr_;
    case getClockComponentCmd:
        return cantFindHandler;
    case bufferCmd:
    case continueCmd:
        err = describe_header(param2, &d);
        if (!err) ch->looping = 0;
        return err ? err : play_described(ch, &d, ch->rate_multiplier, 1, 0);
    case scheduledSoundCmd:
        err = param2 && gmem_is_mapped(param2, 78) ? describe_header(param2, &d) : badFormat;
        if (!err) ch->looping = 0;
        if (!err) err = play_described(ch, &d, ch->rate_multiplier, 1, 0);
        if (!err && (gr32(param2 + 66) & scheduledSoundDoCallBack)) {
            uint16_t callback = callBackCmd;
            memcpy(ch->scheduled_callback, &callback, 2);
            memcpy(ch->scheduled_callback + 2, g2h(param2 + 72), 6);
            ch->scheduled = 1;
        }
        return err;
    case soundCmd:
        err = describe_header(param2, &d);
        if (err) return err;
        source_stop(ch);
        ch->voice = d;
        ch->has_voice = 1;
        return play_described(ch, &d, ch->rate_multiplier, 0, kSourcePaused);
    case freqDurationCmd:
        err = play_note(ch, param2);
        start_wait(ch, (uint16_t)param1);
        return err;
    case freqCmd:
        return play_note(ch, param2);
    case restCmd:
    case waitCmd:
        start_wait(ch, (uint16_t)param1);
        return noErr_;
    case quietCmd:
        return quiet(ch);
    case flushCmd:
        chan_w16(ch->guest, CHAN_QHEAD, -1);
        chan_w16(ch->guest, CHAN_QTAIL, 0);
        return noErr_;
    case pauseCmd:
        ch->paused = 1;
        return noErr_;
    case resumeCmd:
        ch->paused = 0;
        return noErr_;
    case callBackCmd:
        call_callback(ch, cmd, param1, param2);
        return noErr_;
    case ampCmd:
        ch->amplitude = (uint8_t)param1;
        return source_set(ch, siVolume, source_volume(ch));
    case getAmpCmd:
        reply16(param2, (uint16_t)ch->amplitude);
        return noErr_;
    case volumeCmd:
        ch->volume = param2;
        return source_set(ch, siVolume, source_volume(ch));
    case getVolumeCmd:
        reply32(param2, ch->volume);
        return noErr_;
    case rateMultiplierCmd:
        ch->rate_multiplier = ch->speed = param2;
        return source_set(ch, siRateMultiplier, param2);
    case getRateMultiplierCmd:
        reply32(param2, ch->rate_multiplier);
        return noErr_;
    case rateCmd:
        if (!ch->sound_rate) return noErr_;
        ch->speed = (uint32_t)((uint64_t)param2 * RATE_22KHZ / ch->sound_rate);
        return source_set(ch, siRateMultiplier, ch->speed);
    case getRateCmd:
        err = ch->sound_rate ? source_get(ch, siRateMultiplier, &value) : noErr_;
        if (!ch->sound_rate || err) value = ch->sound_rate ? ch->speed : 0;
        reply32(param2, (uint32_t)((uint64_t)value * ch->sound_rate / RATE_22KHZ));
        return noErr_;
    case timbreCmd:
        return ch->synth == squareWaveSynth ? noErr_ : badChannel;
    case waveTableCmd:
        return ch->synth == waveTableSynth ? noErr_ : badChannel;
    default:
        return paramErr_;
    }
}

static int blocked(const struct channel *ch)
{
    return ch->holding || ch->waiting || ch->paused || ch->disposed;
}

static int32_t advance(struct channel *ch)
{
    if (ch->advancing) return noErr_;
    ch->advancing = 1;
    ch->advancer = pthread_self();
    int32_t err = noErr_;
    uint16_t cmd;
    int16_t param1;
    uint32_t param2;
    while (!blocked(ch) && pop_command(ch, &cmd, &param1, &param2)) {
        pthread_cond_broadcast(&ch->drained);
        if (ch->swallow && (cmd & 0x7fff) == bufferCmd) break;
        err = execute(ch, cmd, param1, param2, 0);
    }
    ch->swallow = 0;
    ch->advancing = 0;
    pthread_cond_broadcast(&ch->drained);
    return err;
}

static int sound_completed(uint32_t serial, uint32_t pb)
{
    struct channel *ch = serial ? channel_acquire_serial(serial) : NULL;
    if (!ch) return 0;
    int again = 0;
    pthread_mutex_lock(&ch->lock);
    if (ch->serial == serial) {
        int held = ch->holding, scheduled = ch->scheduled;
        uint8_t callback[8];
        memcpy(callback, ch->scheduled_callback, 8);
        ch->serial = 0;
        ch->playing = ch->holding = ch->scheduled = 0;
        if (scheduled) {
            uint16_t cmd, param1;
            uint32_t param2;
            memcpy(&cmd, callback, 2);
            memcpy(&param1, callback + 2, 2);
            memcpy(&param2, callback + 4, 4);
            call_callback(ch, cmd, (int16_t)param1, param2);
        }
        if (held) {
            ch->chaining = pb ? 2 : 1;
            advance(ch);
            again = ch->chaining == 3;
            ch->chaining = 0;
        }
        if (again && pb != ch->pb) memcpy(g2h(pb), g2h(ch->pb), PB_SIZE);
    }
    pthread_mutex_unlock(&ch->lock);
    channel_release(ch);
    return again;
}

BRIDGE(b_sound_completion)
{
    uint32_t pb = A(c, 0) ? gr32(A(c, 0)) : 0;
    R32(c, pb ? (uint32_t)sound_completed(gr32(pb + PB_REFCON), pb) : 0);
}

static void wait_drained(struct channel *c, double seconds)
{
    struct timeval now;
    gettimeofday(&now, NULL);
    double deadline = now.tv_sec + now.tv_usec / 1e6 + seconds;
    while (!c->disposed && !c->paused && (c->holding || c->waiting || c->advancing) &&
           !(c->advancing && pthread_equal(c->advancer, pthread_self()))) {
        gettimeofday(&now, NULL);
        double t = now.tv_sec + now.tv_usec / 1e6;
        if (t >= deadline) break;
        double wake = t + 0.05 < deadline ? t + 0.05 : deadline;
        struct timespec ts = {(time_t)wake, (long)((wake - (time_t)wake) * 1e9)};
        pthread_cond_timedwait(&c->drained, &c->lock, &ts);
    }
}

static int32_t enqueue(struct channel *c, const uint8_t command[8], int no_wait)
{
    pthread_mutex_lock(&c->lock);
    for (int tries = 0;; ++tries) {
        int16_t length = chan_q16(c->guest, CHAN_QLENGTH);
        int16_t head = chan_q16(c->guest, CHAN_QHEAD);
        int16_t tail = chan_q16(c->guest, CHAN_QTAIL);
        if (length <= 0) length = STD_QLENGTH;
        if (tail < 0 || tail >= length) tail = 0;
        if (head != tail) {
            memcpy(g2h(c->guest + CHAN_QUEUE + (uint32_t)tail * 8), command, 8);
            if (head < 0) chan_w16(c->guest, CHAN_QHEAD, tail);
            chan_w16(c->guest, CHAN_QTAIL, (int16_t)((tail + 1) % length));
            break;
        }
        if (no_wait || c->paused || tries == 60 || (c->advancing && pthread_equal(c->advancer, pthread_self()))) {
            pthread_mutex_unlock(&c->lock);
            return queueFull;
        }
        struct timeval now;
        gettimeofday(&now, NULL);
        struct timespec ts = {now.tv_sec + 1, now.tv_usec * 1000};
        pthread_cond_timedwait(&c->drained, &c->lock, &ts);
    }
    int32_t err = advance(c);
    pthread_mutex_unlock(&c->lock);
    return err;
}

struct output_device {
    uint32_t component;
    uint32_t instance;
    int channels;
    struct output_device *next;
};

static pthread_mutex_t devices_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct output_device *devices;

static void device_release(uint32_t instance)
{
    pthread_mutex_lock(&devices_lock);
    for (struct output_device **p = &devices; *p; p = &(*p)->next) {
        struct output_device *d = *p;
        if (d->instance != instance) continue;
        if (--d->channels <= 0) {
            *p = d->next;
            qt_close_component(d->instance);
            free(d);
        }
        break;
    }
    pthread_mutex_unlock(&devices_lock);
}

static void device_drop(uint32_t instance, uint32_t source)
{
    qt_component_call(instance, kSoundComponentRemoveSourceSelect, &source, 1);
    device_release(instance);
}

static int32_t device_open(uint32_t component, uint32_t *instance, uint32_t *source)
{
    uint32_t desc[5];
    *instance = *source = 0;
    if (!component) return paramErr_;
    if (!qt_component_description(component, desc) || desc[0] != kSoundOutputDeviceType) return cantOpenHandler;
    pthread_mutex_lock(&devices_lock);
    struct output_device *d = devices;
    while (d && d->component != component) d = d->next;
    int32_t err = noErr_;
    if (!d) {
        uint32_t opened = 0;
        err = qt_open_component(component, &opened);
        if (!err) {
            uint32_t actions = kNonPagingMixer;
            err = qt_component_call(opened, kSoundComponentInitOutputDeviceSelect, &actions, 1);
            if (err) qt_close_component(opened);
        }
        if (!err && !(d = calloc(1, sizeof(*d)))) {
            qt_close_component(opened);
            err = memFullErr_;
        }
        if (!err) {
            d->component = component;
            d->instance = opened;
            d->next = devices;
            devices = d;
        }
    }
    if (!err) {
        ++d->channels;
        uint32_t cell = gcalloc(1, 4);
        err = qt_component_call(d->instance, kSoundComponentAddSourceSelect, &cell, 1);
        *source = gr32(cell);
        gfree(cell);
        *instance = d->instance;
        if (err) {
            device_release(d->instance);
            *instance = *source = 0;
        }
    }
    pthread_mutex_unlock(&devices_lock);
    return err;
}

static int32_t channel_new(uint32_t guest, int16_t synth, uint32_t init, uint32_t callback, struct channel **made)
{
    uint32_t device = 0, source = 0;
    *made = NULL;
    if (synth != 0 && synth != squareWaveSynth && synth != waveTableSynth && synth != sampledSynth &&
        synth != kUseOptionalOutputDevice)
        return paramErr_;
    if (guest && chan_q16(guest, CHAN_QLENGTH) <= 0) return paramErr_;
    if (synth == kUseOptionalOutputDevice) {
        int32_t err = device_open(init, &device, &source);
        if (audio_trace()) audio_log("SndNewChannel on device 0x%08x: instance 0x%08x source 0x%08x err %d", init,
                                     device, source, err);
        if (err) return err;
    }
    if (gmem_share_hook) gmem_share_hook();
    struct channel *ch = calloc(1, sizeof(*ch));
    struct mixer *mixer = ch && !device ? mixer_new() : NULL;
    struct mix_source *own = mixer ? mixer_add_source(mixer) : NULL;
    uint32_t memory = guest || !ch ? guest : gcalloc(1, CHAN_QUEUE + STD_QLENGTH * 8);
    if (!memory || (!device && !own)) {
        if (memory && !guest) gfree(memory);
        if (mixer) mixer_free(mixer);
        free(ch);
        if (device) device_drop(device, source);
        return memFullErr_;
    }
    if (!guest) {
        ch->owns_memory = 1;
        chan_w16(memory, CHAN_QLENGTH, STD_QLENGTH);
    }
    gw32(memory + CHAN_NEXT, 0);
    gw32(memory + CHAN_FIRST_MOD, 0);
    gw32(memory + CHAN_CALLBACK, callback);
    gw32(memory + CHAN_WAIT, 0);
    memset(g2h(memory + CHAN_IN_PROGRESS), 0, 8);
    chan_w16(memory, CHAN_FLAGS, 0);
    chan_w16(memory, CHAN_QHEAD, -1);
    chan_w16(memory, CHAN_QTAIL, 0);
    ch->magic = 0x736e6463;
    ch->guest = memory;
    ch->synth = synth;
    ch->amplitude = 255;
    ch->volume = FULL_VOLUME << 16 | FULL_VOLUME;
    ch->rate_multiplier = ch->speed = 0x10000;
    ch->mixer = mixer;
    ch->device = device;
    ch->source = device ? source : own->handle;
    ch->pb = gcalloc(1, PB_SIZE);
    ch->scratch = gcalloc(1, 4);
    pthread_mutex_init(&ch->lock, NULL);
    pthread_cond_init(&ch->drained, NULL);
    pthread_mutex_lock(&channels_lock);
    ch->refs = 1;
    ch->next = channels;
    channels = ch;
    pthread_mutex_unlock(&channels_lock);
    if (audio_trace()) audio_log("SndNewChannel 0x%08x synth %d callback 0x%08x", memory, synth, callback);
    *made = ch;
    return noErr_;
}

BRIDGE(b_SndNewChannel)
{
    struct channel *ch;
    uint32_t out = A(c, 0);
    int32_t err = out ? channel_new(gr32(out), (int16_t)A(c, 1), A(c, 2), A(c, 3), &ch) : paramErr_;
    if (!err) {
        gw32(out, ch->guest);
        channel_release(ch);
    }
    R32(c, (uint32_t)err);
}

static void dispose_channel(struct channel *ch, int quiet_now)
{
    pthread_mutex_lock(&ch->lock);
    if (!quiet_now) wait_drained(ch, 30);
    ch->disposed = 1;
    ch->waiting = 0;
    chan_w16(ch->guest, CHAN_QHEAD, -1);
    chan_w16(ch->guest, CHAN_QTAIL, 0);
    source_stop(ch);
    pthread_mutex_unlock(&ch->lock);
    if (ch->device) device_drop(ch->device, ch->source);
    if (ch->opened) audio_output_close(&ch->out);
    channel_unlink(ch);
}

BRIDGE(b_SndDisposeChannel)
{
    struct channel *ch = channel_acquire(A(c, 0));
    if (!ch) {
        R32(c, (uint32_t)badChannel);
        return;
    }
    int disposed;
    pthread_mutex_lock(&ch->lock);
    disposed = ch->disposed;
    pthread_mutex_unlock(&ch->lock);
    if (!disposed) dispose_channel(ch, A(c, 1) & 0xff);
    channel_release(ch);
    R32(c, disposed ? (uint32_t)badChannel : 0);
}

BRIDGE(b_SndDoCommand)
{
    struct channel *ch = channel_acquire(A(c, 0));
    if (!ch || !A(c, 1)) {
        if (ch) channel_release(ch);
        R32(c, (uint32_t)badChannel);
        return;
    }
    uint8_t command[8];
    memcpy(command, AP(c, 1), 8);
    int32_t err = enqueue(ch, command, A(c, 2) & 0xff);
    channel_release(ch);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SndDoImmediate)
{
    struct channel *ch = channel_acquire(A(c, 0));
    if (!ch || !A(c, 1)) {
        if (ch) channel_release(ch);
        R32(c, (uint32_t)badChannel);
        return;
    }
    uint16_t cmd = gr16(A(c, 1));
    pthread_mutex_lock(&ch->lock);
    int32_t err = execute(ch, cmd, (int16_t)gr16(A(c, 1) + 2), gr32(A(c, 1) + 4), 1);
    if (cmd == resumeCmd) advance(ch);
    pthread_mutex_unlock(&ch->lock);
    channel_release(ch);
    R32(c, (uint32_t)err);
}

static int32_t play_resource(struct channel *ch, uint32_t data, uint32_t size)
{
    if (size < 6) return badFormat;
    int16_t format = (int16_t)gr16(data);
    uint32_t at;
    if (format == 1) at = 4 + 6u * gr16(data + 2);
    else if (format == 2) at = 4;
    else return badFormat;
    if (at + 2 > size) return badFormat;
    uint32_t count = gr16(data + at);
    at += 2;
    for (uint32_t k = 0; k < count && at + 8 <= size; ++k, at += 8) {
        uint8_t command[8];
        memcpy(command, g2h(data + at), 8);
        uint16_t cmd = gr16(data + at), op = cmd & 0x7fff;
        if ((cmd & dataOffsetFlag) && (op == soundCmd || op == bufferCmd)) {
            uint32_t offset = gr32(data + at + 4);
            if (offset > size || size - offset < 22) return badFormat;
            uint32_t header = data + offset;
            int only = format == 2;
            if (only) op = bufferCmd;
            memcpy(command, &op, 2);
            memcpy(command + 4, &header, 4);
            if (only) return enqueue(ch, command, 0);
        }
        int32_t err = enqueue(ch, command, 0);
        if (err) return err;
    }
    return noErr_;
}

BRIDGE(b_SndPlay)
{
    uint32_t handle = A(c, 1);
    if (!handle || !gr32(handle)) {
        R32(c, (uint32_t)snd_resProblem);
        return;
    }
    uint32_t data = gr32(handle), size = gr32(handle + 4);
    struct channel *ch = channel_acquire(A(c, 0));
    int temporary = !A(c, 0);
    int32_t err = ch ? noErr_ : temporary ? channel_new(0, 0, 0, 0, &ch) : badChannel;
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    err = play_resource(ch, data, size);
    if (temporary || !(A(c, 2) & 0xff)) {
        pthread_mutex_lock(&ch->lock);
        wait_drained(ch, 60);
        pthread_mutex_unlock(&ch->lock);
    }
    if (temporary) dispose_channel(ch, 1);
    channel_release(ch);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SndChannelStatus)
{
    struct channel *ch = channel_acquire(A(c, 0));
    uint32_t status = A(c, 2);
    if (!ch) {
        R32(c, (uint32_t)badChannel);
        return;
    }
    if (!status || (int16_t)A(c, 1) < 24) {
        channel_release(ch);
        R32(c, (uint32_t)paramErr_);
        return;
    }
    uint8_t s[24] = {0};
    pthread_mutex_lock(&ch->lock);
    s[12] = ch->playing != 0;
    s[13] = ch->disposed != 0;
    s[14] = ch->paused != 0;
    pthread_mutex_unlock(&ch->lock);
    channel_release(ch);
    memcpy(g2h(status), s, sizeof(s));
    R32(c, 0);
}

BRIDGE(b_SndManagerStatus)
{
    uint32_t status = A(c, 1);
    uint32_t length = (int16_t)A(c, 0) > 0 ? (uint32_t)(int16_t)A(c, 0) : 0;
    if (!status || length < 6) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    unsigned count = 0;
    pthread_mutex_lock(&channels_lock);
    for (struct channel *ch = channels; ch; ch = ch->next) ++count;
    pthread_mutex_unlock(&channels_lock);
    uint8_t s[6] = {100, 0, 0, 0, 0, 0};
    uint16_t n = (uint16_t)count;
    memcpy(s + 2, &n, 2);
    memcpy(g2h(status), s, 6);
    R32(c, 0);
}

BRIDGE(b_SndSoundManagerVersion) { R32(c, 0x03800000); }

BRIDGE(b_GetDefaultOutputVolume)
{
    if (A(c, 0)) gw32(A(c, 0), atomic_load(&default_volume));
    R32(c, 0);
}

static void set_default_volume(uint32_t volume)
{
    uint32_t right = volume >> 16, left = volume & 0xffff;
    if (right > FULL_VOLUME) right = FULL_VOLUME;
    if (left > FULL_VOLUME) left = FULL_VOLUME;
    atomic_store(&default_volume, right << 16 | left);
}

BRIDGE(b_SetDefaultOutputVolume)
{
    set_default_volume(A(c, 0));
    R32(c, 0);
}

enum {
    siHardwareVolume = FOURCC('h', 'v', 'o', 'l'), siSpeakerVolume = FOURCC('s', 'v', 'o', 'l'),
    siHeadphoneVolume = FOURCC('p', 'v', 'o', 'l'), siHardwareMute = FOURCC('h', 'm', 'u', 't'),
    siSpeakerMute = FOURCC('s', 'm', 'u', 't'), siHeadphoneMute = FOURCC('p', 'm', 'u', 't'),
    siSampleRate = FOURCC('s', 'r', 'a', 't'), siNumberChannels = FOURCC('c', 'h', 'a', 'n'),
    siSampleRateAvailable = FOURCC('s', 'r', 'a', 'v'), siSampleSizeAvailable = FOURCC('s', 's', 'a', 'v'),
    siChannelAvailable = FOURCC('c', 'h', 'a', 'v'), siQuality = FOURCC('q', 'u', 'a', 'l'),
    siSampleSize = FOURCC('s', 's', 'i', 'z'), siHardwareFormat = FOURCC('h', 'w', 'f', 'm'),
    siHardwareBusy = FOURCC('h', 'w', 'b', 's'), siOutputDeviceName = FOURCC('o', 'n', 'a', 'm'),
    siOutputLatency = FOURCC('o', 'l', 't', 'e'), siHardwareVolumeSteps = FOURCC('h', 's', 't', 'p'),
    siHeadphoneVolumeSteps = FOURCC('h', 'd', 's', 't'), siSupportedExtendedFlags = FOURCC('e', 'x', 'f', 'l'),
};

static void reply_list(uint32_t out, const void *values, uint16_t count, uint32_t size)
{
    if (!out || !gmem_is_mapped(out, 6)) return;
    uint32_t h = s32_handle_new(count * size, 0);
    if (h) memcpy(g2h(gr32(h)), values, count * size);
    gw16(out, count);
    gw32(out + 2, h);
}

static int output_info(uint32_t selector, uint32_t out)
{
    static const uint32_t rates[] = {16000u << 16, 22050u << 16, 32000u << 16, 44100u << 16, 48000u << 16};
    static const uint16_t sizes[] = {OUTPUT_BITS};
    switch (selector) {
    case siSampleRate:
        reply32(out, (uint32_t)OUTPUT_RATE << 16);
        return 1;
    case siSampleRateAvailable:
        reply_list(out, rates, 5, 4);
        return 1;
    case siSampleSizeAvailable:
        reply_list(out, sizes, 1, 2);
        return 1;
    case siNumberChannels:
    case siChannelAvailable:
        reply16(out, 2);
        return 1;
    case siSampleSize:
        reply16(out, OUTPUT_BITS);
        return 1;
    case siHardwareFormat:
        if (out && gmem_is_mapped(out, SCD_SIZE))
            write_description(out, FOURCC('s', 'o', 'w', 't'), 2, OUTPUT_BITS, (uint32_t)OUTPUT_RATE << 16, 512, 0);
        return 1;
    case siHardwareVolume:
    case siSpeakerVolume:
    case siHeadphoneVolume:
        reply32(out, atomic_load(&default_volume));
        return 1;
    case siHardwareMute:
    case siSpeakerMute:
    case siHeadphoneMute:
        reply16(out, (uint16_t)(atomic_load(&output_muted) ? 1 : 0));
        return 1;
    }
    return 0;
}

static int32_t set_output_info(uint32_t selector, uint32_t value)
{
    switch (selector) {
    case siHardwareVolume:
    case siSpeakerVolume:
    case siHeadphoneVolume:
        set_default_volume(value);
        return noErr_;
    case siHardwareMute:
    case siSpeakerMute:
    case siHeadphoneMute:
        atomic_store(&output_muted, (int16_t)value != 0);
        return noErr_;
    case siSampleSize: return (int16_t)value == OUTPUT_BITS ? noErr_ : siInvalidSampleSize_;
    case siSampleRate: return value == (uint32_t)OUTPUT_RATE << 16 ? noErr_ : siInvalidSampleRate_;
    case siNumberChannels: return (int16_t)value == 2 ? noErr_ : snd_notEnoughHardwareErr;
    case siQuality: return noErr_;
    }
    return siUnknownInfoType;
}

BRIDGE(b_SndGetInfo)
{
    struct channel *ch = channel_acquire(A(c, 0));
    if (!ch) {
        R32(c, (uint32_t)badChannel);
        return;
    }
    uint32_t selector = A(c, 1), out = A(c, 2);
    int32_t err = noErr_;
    if (selector == siVolume || selector == siRateMultiplier) {
        uint32_t value;
        pthread_mutex_lock(&ch->lock);
        err = source_get(ch, selector, &value);
        pthread_mutex_unlock(&ch->lock);
        if (!err) reply32(out, value);
    } else if (!output_info(selector, out)) {
        err = siUnknownInfoType;
    }
    channel_release(ch);
    R32(c, (uint32_t)err);
}

BRIDGE(b_SndSetInfo)
{
    struct channel *ch = channel_acquire(A(c, 0));
    if (!ch) {
        R32(c, (uint32_t)badChannel);
        return;
    }
    uint32_t selector = A(c, 1), value = A(c, 2);
    int32_t err = noErr_;
    if (selector == siVolume || selector == siRateMultiplier) {
        pthread_mutex_lock(&ch->lock);
        err = source_set(ch, selector, value);
        pthread_mutex_unlock(&ch->lock);
    } else {
        err = set_output_info(selector, value);
    }
    channel_release(ch);
    R32(c, (uint32_t)err);
}

static int any_channel_busy(void)
{
    int busy = 0;
    pthread_mutex_lock(&channels_lock);
    for (struct channel *ch = channels; ch && !busy; ch = ch->next) {
        pthread_mutex_lock(&ch->lock);
        busy = !ch->disposed && ch->playing;
        pthread_mutex_unlock(&ch->lock);
    }
    pthread_mutex_unlock(&channels_lock);
    return busy;
}

static void output_name(uint32_t out)
{
    uint8_t name[256] = {0};
    AudioObjectPropertyAddress where = {kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal,
                                        kAudioObjectPropertyElementMain};
    AudioDeviceID device = 0;
    UInt32 size = sizeof(device);
    CFStringRef text = NULL;
    if (!AudioObjectGetPropertyData(kAudioObjectSystemObject, &where, 0, NULL, &size, &device) && device) {
        where.mSelector = kAudioObjectPropertyName;
        size = sizeof(text);
        if (AudioObjectGetPropertyData(device, &where, 0, NULL, &size, &text)) text = NULL;
    }
    if (text) {
        CFIndex used = 0;
        CFStringGetBytes(text, CFRangeMake(0, CFStringGetLength(text)), kCFStringEncodingMacRoman, '?', false,
                         name + 1, 255, &used);
        name[0] = (uint8_t)used;
        CFRelease(text);
    }
    if (out) memcpy(g2h(out), name, (size_t)name[0] + 1);
}

static uint32_t output_latency(void)
{
    AudioObjectPropertyAddress where = {kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal,
                                        kAudioObjectPropertyElementMain};
    AudioDeviceID device = 0;
    UInt32 size = sizeof(device), frames = 0, value = 0;
    Float64 rate = 0;
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &where, 0, NULL, &size, &device) || !device) return 0;
    static const AudioObjectPropertySelector parts[] = {kAudioDevicePropertyLatency, kAudioDevicePropertySafetyOffset,
                                                        kAudioDevicePropertyBufferFrameSize};
    for (unsigned k = 0; k < 3; ++k) {
        where.mSelector = parts[k];
        where.mScope = k < 2 ? kAudioObjectPropertyScopeOutput : kAudioObjectPropertyScopeGlobal;
        size = sizeof(value);
        if (!AudioObjectGetPropertyData(device, &where, 0, NULL, &size, &value)) frames += value;
    }
    where.mSelector = kAudioDevicePropertyNominalSampleRate;
    where.mScope = kAudioObjectPropertyScopeGlobal;
    size = sizeof(rate);
    if (AudioObjectGetPropertyData(device, &where, 0, NULL, &size, &rate) || rate <= 0) return 0;
    return (uint32_t)llround(frames / rate * 65536.0);
}

static int32_t output_component(uint32_t component)
{
    uint32_t desc[5];
    return !component || (qt_component_description(component, desc) && desc[0] == kSoundOutputDeviceType) ? noErr_
                                                                                                         : cantOpenHandler;
}

BRIDGE(b_GetSoundOutputInfo)
{
    uint32_t selector = A(c, 1), out = A(c, 2);
    int32_t err = output_component(A(c, 0));
    if (err) {
        R32(c, (uint32_t)err);
        return;
    }
    switch (selector) {
    case siVolume:
        reply32(out, atomic_load(&default_volume));
        break;
    case siHardwareBusy:
        reply16(out, (uint16_t)any_channel_busy());
        break;
    case siOutputDeviceName:
        output_name(out);
        break;
    case siOutputLatency:
        reply32(out, output_latency());
        break;
    case siHardwareVolumeSteps:
    case siHeadphoneVolumeSteps:
        reply16(out, 256);
        break;
    default:
        if (!output_info(selector, out)) err = siUnknownInfoType;
    }
    R32(c, (uint32_t)err);
}

BRIDGE(b_SetSoundOutputInfo)
{
    int32_t err = output_component(A(c, 0));
    if (!err) err = set_output_info(A(c, 1) == siVolume ? siHardwareVolume : A(c, 1), A(c, 2));
    R32(c, (uint32_t)err);
}

BRIDGE(b_SoundManagerGetInfo)
{
    if (A(c, 0) != siSupportedExtendedFlags) {
        R32(c, (uint32_t)siUnknownInfoType);
        return;
    }
    reply32(A(c, 1), 0xf);
    R32(c, 0);
}

BRIDGE(b_SoundManagerSetInfo) { R32(c, (uint32_t)siUnknownInfoType); }

BRIDGE(b_identity_upp) { R32(c, A(c, 0)); }
BRIDGE(b_dispose_upp) { (void)c; }
BRIDGE(b_OpenMixerSoundComponent)
{
    uint32_t out = A(c, 2), instance = 0;
    qt_ensure_builtins();
    int32_t err = mixer_component_handle ? qt_open_component(mixer_component_handle, &instance) : invalidComponentID;
    struct mixer *m = err ? NULL : mixer_of(instance);
    if (m && A(c, 0)) {
        pthread_mutex_lock(&m->lock);
        err = mixer_configure(m, A(c, 0));
        pthread_mutex_unlock(&m->lock);
    }
    if (audio_trace() && m) {
        char f[16];
        audio_log("OpenMixerSoundComponent 0x%08x: %s %u ch %u bits %.0f Hz %u frames, flags 0x%x", instance,
                  audio_fourcc(m->format, f), m->channels, m->bits, m->rate / 65536.0, m->frames, A(c, 1));
    }
    if (err && instance) {
        qt_close_component(instance);
        instance = 0;
    }
    if (out) gw32(out, instance);
    R32(c, (uint32_t)err);
}

BRIDGE(b_CloseMixerSoundComponent) { R32(c, (uint32_t)qt_close_component(A(c, 0))); }

static void sound_component_call(struct gcall *c, int16_t selector, unsigned words)
{
    uint32_t args[3];
    for (unsigned k = 0; k < words; ++k) args[k] = A(c, k + 1);
    if (selector >= kSoundComponentStartSourceSelect && selector <= kSoundComponentPauseSourceSelect)
        args[0] = (uint32_t)(int32_t)(int16_t)args[0];
    R32(c, (uint32_t)qt_component_call(A(c, 0), selector, args, words));
}

#define SOUND_COMPONENT_CALL(name, selector, words) \
    BRIDGE(b_##name) { sound_component_call(c, selector, words); }

SOUND_COMPONENT_CALL(SoundComponentInitOutputDevice, kSoundComponentInitOutputDeviceSelect, 1)
SOUND_COMPONENT_CALL(SoundComponentSetSource, kSoundComponentSetSourceSelect, 2)
SOUND_COMPONENT_CALL(SoundComponentGetSource, kSoundComponentGetSourceSelect, 2)
SOUND_COMPONENT_CALL(SoundComponentGetSourceData, kSoundComponentGetSourceDataSelect, 1)
SOUND_COMPONENT_CALL(SoundComponentSetOutput, kSoundComponentSetOutputSelect, 2)
SOUND_COMPONENT_CALL(SoundComponentAddSource, kSoundComponentAddSourceSelect, 1)
SOUND_COMPONENT_CALL(SoundComponentRemoveSource, kSoundComponentRemoveSourceSelect, 1)
SOUND_COMPONENT_CALL(SoundComponentGetInfo, kSoundComponentGetInfoSelect, 3)
SOUND_COMPONENT_CALL(SoundComponentSetInfo, kSoundComponentSetInfoSelect, 3)
SOUND_COMPONENT_CALL(SoundComponentStartSource, kSoundComponentStartSourceSelect, 2)
SOUND_COMPONENT_CALL(SoundComponentStopSource, kSoundComponentStopSourceSelect, 2)
SOUND_COMPONENT_CALL(SoundComponentPauseSource, kSoundComponentPauseSourceSelect, 2)
SOUND_COMPONENT_CALL(SoundComponentPlaySourceBuffer, kSoundComponentPlaySourceBufferSelect, 3)

static const struct bridge_def defs[] = {
    BFN("_SndNewChannel", b_SndNewChannel),
    BFN("_SndDisposeChannel", b_SndDisposeChannel),
    BFN("_SndDoCommand", b_SndDoCommand),
    BFN("_SndDoImmediate", b_SndDoImmediate),
    BFN("_SndPlay", b_SndPlay),
    BFN("_SndChannelStatus", b_SndChannelStatus),
    BFN("_SndManagerStatus", b_SndManagerStatus),
    BFN("_SndSoundManagerVersion", b_SndSoundManagerVersion),
    BFN("_GetDefaultOutputVolume", b_GetDefaultOutputVolume),
    BFN("_SetDefaultOutputVolume", b_SetDefaultOutputVolume),
    BFN("_SndGetInfo", b_SndGetInfo),
    BFN("_SndSetInfo", b_SndSetInfo),
    BFN("_GetSoundOutputInfo", b_GetSoundOutputInfo),
    BFN("_SetSoundOutputInfo", b_SetSoundOutputInfo),
    BFN("_SoundManagerGetInfo", b_SoundManagerGetInfo),
    BFN("_SoundManagerSetInfo", b_SoundManagerSetInfo),
    BFN("_NewSndCallBackUPP", b_identity_upp),
    BFN("_DisposeSndCallBackUPP", b_dispose_upp),
    BFN("_NewSICompletionUPP", b_identity_upp),
    BFN("_DisposeSICompletionUPP", b_dispose_upp),
    BFN("_NewSIInterruptUPP", b_identity_upp),
    BFN("_DisposeSIInterruptUPP", b_dispose_upp),
    BFN("_NewFilePlayCompletionUPP", b_identity_upp),
    BFN("_DisposeFilePlayCompletionUPP", b_dispose_upp),
    BFN("_OpenMixerSoundComponent", b_OpenMixerSoundComponent),
    BFN("_CloseMixerSoundComponent", b_CloseMixerSoundComponent),
    BFN("_s32_sound_completion", b_sound_completion),
    BFN("_SoundComponentInitOutputDevice", b_SoundComponentInitOutputDevice),
    BFN("_SoundComponentSetSource", b_SoundComponentSetSource),
    BFN("_SoundComponentGetSource", b_SoundComponentGetSource),
    BFN("_SoundComponentGetSourceData", b_SoundComponentGetSourceData),
    BFN("_SoundComponentSetOutput", b_SoundComponentSetOutput),
    BFN("_SoundComponentAddSource", b_SoundComponentAddSource),
    BFN("_SoundComponentRemoveSource", b_SoundComponentRemoveSource),
    BFN("_SoundComponentGetInfo", b_SoundComponentGetInfo),
    BFN("_SoundComponentSetInfo", b_SoundComponentSetInfo),
    BFN("_SoundComponentStartSource", b_SoundComponentStartSource),
    BFN("_SoundComponentStopSource", b_SoundComponentStopSource),
    BFN("_SoundComponentPauseSource", b_SoundComponentPauseSource),
    BFN("_SoundComponentPlaySourceBuffer", b_SoundComponentPlaySourceBuffer),
};

void bridge_sound_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
