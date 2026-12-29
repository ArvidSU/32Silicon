#include "audio.h"
#include "handles.h"
#include "sound_internal.h"
#include "window.h"
#include "../host.h"
#include "../log.h"

#include <stdarg.h>
#include <stdlib.h>

void gabl_free(struct gabl *g)
{
    for (unsigned k = 0; k < AUDIO_MAX_BUFFERS; ++k) {
        if (g->data[k]) gfree(g->data[k]);
    }
    if (g->list) gfree(g->list);
    memset(g, 0, sizeof(*g));
}

static uint32_t gabl_reserve(struct gabl *g, uint32_t count)
{
    if (g->list && g->capacity >= count) return g->list;
    uint32_t capacity = count < 2 ? 2 : count;
    uint32_t list = gcalloc(1, g_abl_size(capacity));
    if (!list) return 0;
    if (g->list) gfree(g->list);
    g->list = list;
    g->capacity = capacity;
    return list;
}

static uint32_t gabl_buffer(struct gabl *g, unsigned index, uint32_t size)
{
    if (g->data[index] && g->data_capacity[index] >= size) return g->data[index];
    uint32_t capacity = (size + 4095) & ~4095u;
    if (!capacity) capacity = 4096;
    uint32_t data = gmalloc(capacity);
    if (!data) return 0;
    if (g->data[index]) gfree(g->data[index]);
    g->data[index] = data;
    g->data_capacity[index] = capacity;
    return data;
}

uint32_t gabl_from_host(struct gabl *g, const AudioBufferList *host, int copy)
{
    uint32_t count = host->mNumberBuffers;
    if (count > AUDIO_MAX_BUFFERS) count = AUDIO_MAX_BUFFERS;
    if (!gabl_reserve(g, count)) return 0;
    gw32(g->list, count);
    g->count = count;
    for (uint32_t k = 0; k < count; ++k) {
        const AudioBuffer *b = &host->mBuffers[k];
        uint32_t data = 0;
        if (b->mData && h_in_guest(b->mData)) {
            data = h2g(b->mData);
        } else if (b->mData) {
            data = gabl_buffer(g, k, b->mDataByteSize);
            if (data) {
                if (copy) memcpy(g2h(data), b->mData, b->mDataByteSize);
                else memset(g2h(data), 0, b->mDataByteSize);
            }
        }
        g->sent_data[k] = data;
        g->sent_size[k] = b->mDataByteSize;
        struct g_audio_buffer gb = {b->mNumberChannels, b->mDataByteSize, data};
        memcpy(g2h(g->list + G_ABL_HEADER + k * 12), &gb, sizeof(gb));
    }
    return g->list;
}

void gabl_to_host(struct gabl *g, AudioBufferList *host)
{
    uint32_t count = g->count < host->mNumberBuffers ? g->count : host->mNumberBuffers;
    for (uint32_t k = 0; k < count; ++k) {
        struct g_audio_buffer gb;
        memcpy(&gb, g2h(g->list + G_ABL_HEADER + k * 12), sizeof(gb));
        AudioBuffer *b = &host->mBuffers[k];
        uint32_t sent = g->sent_data[k];
        uint32_t sent_size = g->sent_size[k];
        if (!gb.data) continue;
        if (sent && gb.data >= sent && gb.data <= sent + sent_size) {
            uint32_t produced = gb.data == sent && gb.size < sent_size ? gb.size : sent_size;
            if (b->mData != g2h(sent)) {
                if (produced > b->mDataByteSize) produced = b->mDataByteSize;
                memcpy(b->mData, g2h(sent), produced);
                if (produced < b->mDataByteSize) memset((uint8_t *)b->mData + produced, 0, b->mDataByteSize - produced);
            } else if (produced < b->mDataByteSize) {
                memset((uint8_t *)b->mData + produced, 0, b->mDataByteSize - produced);
            }
            continue;
        }
        if (b->mData) {
            uint32_t n = gb.size < b->mDataByteSize ? gb.size : b->mDataByteSize;
            memmove(b->mData, g2h(gb.data), n);
            if (n < b->mDataByteSize) memset((uint8_t *)b->mData + n, 0, b->mDataByteSize - n);
        } else {
            b->mData = g2h(gb.data);
            b->mDataByteSize = gb.size;
            b->mNumberChannels = gb.channels;
        }
    }
}

AudioBufferList *habl_from_guest(struct habl *h, uint32_t guest_list)
{
    h->heap = NULL;
    if (!guest_list) return h->list = NULL;
    uint32_t count = gr32(guest_list);
    if (count > AUDIO_MAX_BUFFERS) count = AUDIO_MAX_BUFFERS;
    size_t bytes = offsetof(AudioBufferList, mBuffers) + (count ? count : 1) * sizeof(AudioBuffer);
    if (bytes <= sizeof(h->storage)) {
        h->list = (AudioBufferList *)(void *)h->storage;
    } else {
        h->heap = calloc(1, bytes);
        h->list = h->heap;
        if (!h->list) return NULL;
    }
    h->list->mNumberBuffers = count;
    for (uint32_t k = 0; k < count; ++k) {
        struct g_audio_buffer gb;
        memcpy(&gb, g2h(guest_list + G_ABL_HEADER + k * 12), sizeof(gb));
        h->list->mBuffers[k].mNumberChannels = gb.channels;
        h->list->mBuffers[k].mDataByteSize = gb.size;
        h->list->mBuffers[k].mData = gp(gb.data);
    }
    return h->list;
}

void habl_to_guest(struct habl *h, uint32_t guest_list, struct gabl *scratch)
{
    if (!h->list || !guest_list) return;
    uint32_t count = h->list->mNumberBuffers;
    gw32(guest_list, count);
    for (uint32_t k = 0; k < count; ++k) {
        const AudioBuffer *b = &h->list->mBuffers[k];
        uint32_t data = 0;
        if (b->mData && h_in_guest(b->mData)) {
            data = h2g(b->mData);
        } else if (b->mData && scratch) {
            data = gabl_buffer(scratch, k, b->mDataByteSize);
            if (data) memcpy(g2h(data), b->mData, b->mDataByteSize);
        }
        struct g_audio_buffer gb = {b->mNumberChannels, b->mDataByteSize, data};
        memcpy(g2h(guest_list + G_ABL_HEADER + k * 12), &gb, sizeof(gb));
    }
}

void habl_free(struct habl *h)
{
    free(h->heap);
    h->heap = NULL;
    h->list = NULL;
}

int audio_trace(void)
{
    static int cached = -1;
    if (cached < 0) {
        const char *text = getenv("S32_AUDIO_TRACE");
        cached = text && text[0] && strcmp(text, "0") != 0;
    }
    return cached;
}

void audio_log(const char *format, ...)
{
    char line[1024];
    va_list ap;
    va_start(ap, format);
    vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);
    fprintf(stderr, "32silicon: audio: %s\n", line);
}

const char *audio_fourcc(uint32_t value, char text[16])
{
    int printable = 1;
    for (int k = 0; k < 4; ++k) {
        uint8_t ch = (uint8_t)(value >> (24 - 8 * k));
        if (ch < 32 || ch > 126) printable = 0;
        text[k] = (char)ch;
    }
    if (printable) {
        text[4] = 0;
    } else {
        snprintf(text, 16, "%d", (int)value);
    }
    return text;
}

uint32_t audio_guest_cf(CFTypeRef object)
{
    return object ? s32_cf_to_guest(object) : 0;
}

CFTypeRef audio_host_cf(uint32_t value)
{
    return value ? s32_cf_from_guest(value) : NULL;
}

uint64_t audio_guest_call(uint32_t function, const uint32_t *args, unsigned count)
{
    return cpu_call(function, args, count);
}

struct audio_tap {
    char kind[16];
    unsigned number;
    int has_format;
    AudioStreamBasicDescription format;
    pthread_mutex_t lock;
    FILE *capture;
    uint32_t capture_channels;
    uint64_t captured_frames;
    uint64_t frames;
    uint64_t flushed_frames;
    uint64_t calls;
    uint64_t rendered_nonzero;
    double rendered_peak;
    uint64_t device_bytes;
    uint64_t device_nonzero_bytes;
    double device_peak;
    float *scratch;
    size_t scratch_count;
    struct audio_tap *next;
};

static pthread_mutex_t taps_lock = PTHREAD_MUTEX_INITIALIZER;
static struct audio_tap *taps;
static unsigned tap_numbers;
static int capture_mode = -1;
static char capture_path[1024];

static int capturing(void)
{
    if (capture_mode < 0) {
        const char *path = getenv("S32_AUDIO_CAPTURE");
        if (path && path[0]) {
            snprintf(capture_path, sizeof(capture_path), "%s", path);
            capture_mode = 1;
        } else {
            capture_mode = 0;
        }
    }
    return capture_mode;
}

int audio_tap_wanted(void)
{
    return capturing() || s32_muted();
}

static void write_stats_locked(void)
{
    char path[1100];
    snprintf(path, sizeof(path), "%s.stats", capture_path);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (struct audio_tap *t = taps; t; t = t->next) {
        if (!t->number) continue;
        pthread_mutex_lock(&t->lock);
        fprintf(f, "tap %u kind=%s rate=%.0f channels=%u frames=%llu calls=%llu rendered_nonzero=%llu "
                "rendered_peak=%.6f device_bytes=%llu device_nonzero_bytes=%llu device_peak=%.6f muted=%d\n",
                t->number, t->kind, t->has_format ? t->format.mSampleRate : 0.0, t->capture_channels,
                (unsigned long long)t->frames, (unsigned long long)t->calls,
                (unsigned long long)t->rendered_nonzero, t->rendered_peak, (unsigned long long)t->device_bytes,
                (unsigned long long)t->device_nonzero_bytes, t->device_peak, s32_muted());
        pthread_mutex_unlock(&t->lock);
    }
    fclose(f);
}

static void put32(uint8_t *p, uint32_t v)
{
    memcpy(p, &v, 4);
}

static void put16(uint8_t *p, uint16_t v)
{
    memcpy(p, &v, 2);
}

static void write_wav_header(FILE *f, uint32_t channels, double rate, uint64_t frames)
{
    uint8_t h[44];
    uint64_t data_bytes = frames * channels * 4;
    if (data_bytes > 0xffffffffu - 36) data_bytes = 0xffffffffu - 36;
    memcpy(h, "RIFF", 4);
    put32(h + 4, (uint32_t)(36 + data_bytes));
    memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16);
    put16(h + 20, 3);
    put16(h + 22, (uint16_t)channels);
    put32(h + 24, (uint32_t)rate);
    put32(h + 28, (uint32_t)rate * channels * 4);
    put16(h + 32, (uint16_t)(channels * 4));
    put16(h + 34, 32);
    memcpy(h + 36, "data", 4);
    put32(h + 40, (uint32_t)data_bytes);
    long position = ftell(f);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof(h), f);
    if (position > 44) fseek(f, position, SEEK_SET);
}

static void flush_locked(struct audio_tap *t)
{
    if (t->capture) {
        write_wav_header(t->capture, t->capture_channels, t->has_format ? t->format.mSampleRate : 44100.0,
                         t->captured_frames);
        fflush(t->capture);
    }
}

static void flush_all(void)
{
    if (!capturing()) return;
    pthread_mutex_lock(&taps_lock);
    for (struct audio_tap *t = taps; t; t = t->next) {
        pthread_mutex_lock(&t->lock);
        flush_locked(t);
        pthread_mutex_unlock(&t->lock);
    }
    write_stats_locked();
    for (struct audio_tap *t = taps; t; t = t->next) {
        if (!t->number) continue;
        audio_log("tap %u (%s): %llu frames, rendered peak %.4f, %llu nonzero bytes reached the device%s", t->number,
                  t->kind, (unsigned long long)t->frames, t->rendered_peak,
                  (unsigned long long)t->device_nonzero_bytes, s32_muted() ? " (muted)" : "");
    }
    pthread_mutex_unlock(&taps_lock);
}

struct audio_tap *audio_tap_new(const char *kind)
{
    struct audio_tap *t = calloc(1, sizeof(*t));
    if (!t) return NULL;
    snprintf(t->kind, sizeof(t->kind), "%s", kind);
    pthread_mutex_init(&t->lock, NULL);
    pthread_mutex_lock(&taps_lock);
    static int registered;
    if (!registered && capturing()) {
        registered = 1;
        s32_at_exit(flush_all);
    }
    t->next = taps;
    taps = t;
    pthread_mutex_unlock(&taps_lock);
    return t;
}

void audio_tap_set_format(struct audio_tap *tap, const AudioStreamBasicDescription *format)
{
    if (!tap || !format) return;
    pthread_mutex_lock(&tap->lock);
    tap->format = *format;
    tap->has_format = 1;
    pthread_mutex_unlock(&tap->lock);
}

int audio_tap_frames_seen(const struct audio_tap *tap)
{
    return tap && tap->frames > 0;
}

enum sample_kind { SAMPLE_F32, SAMPLE_F64, SAMPLE_I16, SAMPLE_I32, SAMPLE_UNKNOWN };

static enum sample_kind sample_kind_of(const struct audio_tap *t, uint32_t bytes_per_sample)
{
    if (t->has_format && t->format.mFormatID == kAudioFormatLinearPCM &&
        t->format.mBitsPerChannel == bytes_per_sample * 8) {
        uint32_t flags = t->format.mFormatFlags;
        uint32_t bits = t->format.mBitsPerChannel;
        if (flags & kAudioFormatFlagIsBigEndian) return SAMPLE_UNKNOWN;
        if (flags & kAudioFormatFlagIsFloat) return bits == 64 ? SAMPLE_F64 : bits == 32 ? SAMPLE_F32 : SAMPLE_UNKNOWN;
        if (bits == 16 && bytes_per_sample == 2) return SAMPLE_I16;
        if (bits == 32 && bytes_per_sample == 4) return SAMPLE_I32;
        return SAMPLE_UNKNOWN;
    }
    return bytes_per_sample == 4 ? SAMPLE_F32 : bytes_per_sample == 2 ? SAMPLE_I16 : SAMPLE_UNKNOWN;
}

static double sample_at(const uint8_t *p, enum sample_kind kind)
{
    switch (kind) {
    case SAMPLE_F32: {
        float v;
        memcpy(&v, p, 4);
        return v;
    }
    case SAMPLE_F64: {
        double v;
        memcpy(&v, p, 8);
        return v;
    }
    case SAMPLE_I16: {
        int16_t v;
        memcpy(&v, p, 2);
        return v / 32768.0;
    }
    case SAMPLE_I32: {
        int32_t v;
        memcpy(&v, p, 4);
        return v / 2147483648.0;
    }
    default:
        return 0;
    }
}

static uint32_t sample_bytes(enum sample_kind kind)
{
    return kind == SAMPLE_F64 ? 8 : kind == SAMPLE_I16 ? 2 : 4;
}

static void measure(struct audio_tap *t, const AudioBufferList *list, UInt32 frames, int device)
{
    uint32_t channels = 0;
    for (uint32_t k = 0; k < list->mNumberBuffers; ++k) channels += list->mBuffers[k].mNumberChannels;
    if (!channels) channels = list->mNumberBuffers;
    double peak = 0;
    uint64_t nonzero = 0;
    uint64_t bytes = 0;
    for (uint32_t k = 0; k < list->mNumberBuffers; ++k) {
        const AudioBuffer *b = &list->mBuffers[k];
        if (!b->mData) continue;
        const uint8_t *p = b->mData;
        bytes += b->mDataByteSize;
        if (device) {
            for (uint32_t i = 0; i < b->mDataByteSize; ++i) nonzero += p[i] != 0;
        }
        uint32_t ch = b->mNumberChannels ? b->mNumberChannels : 1;
        uint32_t per = frames ? b->mDataByteSize / (frames * ch) : 0;
        enum sample_kind kind = sample_kind_of(t, per);
        if (kind == SAMPLE_UNKNOWN || !per) continue;
        uint32_t size = sample_bytes(kind);
        for (uint32_t i = 0; i + size <= b->mDataByteSize; i += size) {
            double v = sample_at(p + i, kind);
            if (v < 0) v = -v;
            if (v > peak && v < 1e6) peak = v;
            if (!device && v != 0) ++nonzero;
        }
    }
    if (device) {
        t->device_bytes += bytes;
        t->device_nonzero_bytes += nonzero;
        if (peak > t->device_peak) t->device_peak = peak;
    } else {
        t->rendered_nonzero += nonzero;
        if (peak > t->rendered_peak) t->rendered_peak = peak;
    }
}

static void capture(struct audio_tap *t, const AudioBufferList *list, UInt32 frames)
{
    uint32_t channels = 0;
    for (uint32_t k = 0; k < list->mNumberBuffers; ++k) channels += list->mBuffers[k].mNumberChannels;
    if (!channels || !frames) return;
    if (!t->capture) {
        pthread_mutex_lock(&taps_lock);
        t->number = ++tap_numbers;
        pthread_mutex_unlock(&taps_lock);
        char path[1100];
        if (t->number == 1) snprintf(path, sizeof(path), "%s", capture_path);
        else snprintf(path, sizeof(path), "%s.%u", capture_path, t->number);
        t->capture = fopen(path, "wb+");
        if (!t->capture) return;
        t->capture_channels = channels;
        write_wav_header(t->capture, channels, t->has_format ? t->format.mSampleRate : 44100.0, 0);
    }
    size_t need = (size_t)frames * t->capture_channels;
    if (t->scratch_count < need) {
        float *bigger = realloc(t->scratch, need * sizeof(float));
        if (!bigger) return;
        t->scratch = bigger;
        t->scratch_count = need;
    }
    memset(t->scratch, 0, need * sizeof(float));
    uint32_t base = 0;
    for (uint32_t k = 0; k < list->mNumberBuffers && base < t->capture_channels; ++k) {
        const AudioBuffer *b = &list->mBuffers[k];
        uint32_t ch = b->mNumberChannels ? b->mNumberChannels : 1;
        uint32_t per = b->mDataByteSize / (frames * ch);
        enum sample_kind kind = sample_kind_of(t, per);
        if (b->mData && kind != SAMPLE_UNKNOWN && per == sample_bytes(kind)) {
            const uint8_t *p = b->mData;
            for (uint32_t f = 0; f < frames; ++f) {
                for (uint32_t c = 0; c < ch && base + c < t->capture_channels; ++c) {
                    t->scratch[f * t->capture_channels + base + c] = (float)sample_at(p + (f * ch + c) * per, kind);
                }
            }
        }
        base += ch;
    }
    fwrite(t->scratch, sizeof(float), need, t->capture);
    t->captured_frames += frames;
}

void audio_tap_process(struct audio_tap *tap, AudioBufferList *list, UInt32 frames)
{
    if (!tap || !list) return;
    int record = capturing();
    if (record) {
        pthread_mutex_lock(&tap->lock);
        tap->frames += frames;
        tap->calls += 1;
        measure(tap, list, frames, 0);
        capture(tap, list, frames);
        pthread_mutex_unlock(&tap->lock);
    }
    if (s32_muted()) {
        for (uint32_t k = 0; k < list->mNumberBuffers; ++k) {
            AudioBuffer *b = &list->mBuffers[k];
            if (b->mData && b->mDataByteSize) memset(b->mData, 0, b->mDataByteSize);
        }
    }
    if (record) {
        pthread_mutex_lock(&tap->lock);
        measure(tap, list, frames, 1);
        double rate = tap->has_format && tap->format.mSampleRate > 0 ? tap->format.mSampleRate : 44100.0;
        int due = tap->frames - tap->flushed_frames >= (uint64_t)rate;
        if (due) tap->flushed_frames = tap->frames;
        pthread_mutex_unlock(&tap->lock);
        if (due) audio_tap_flush(tap);
    }
}

void audio_tap_flush(struct audio_tap *tap)
{
    if (!tap || !capturing()) return;
    pthread_mutex_lock(&taps_lock);
    pthread_mutex_lock(&tap->lock);
    flush_locked(tap);
    pthread_mutex_unlock(&tap->lock);
    write_stats_locked();
    pthread_mutex_unlock(&taps_lock);
}

static OSStatus output_tap_notify(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time,
                                  UInt32 bus, UInt32 frames, AudioBufferList *io)
{
    struct audio_output *o = refcon;
    if ((*flags & kAudioUnitRenderAction_PostRender) && bus == 0 && io) audio_tap_process(o->tap, io, frames);
    return noErr;
}

OSStatus audio_output_open(struct audio_output *o, const AudioStreamBasicDescription *format, AURenderCallback render,
                           void *refcon, const char *kind)
{
    memset(o, 0, sizeof(*o));
    AudioComponentDescription d = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput,
                                   kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent comp = AudioComponentFindNext(NULL, &d);
    if (!comp) return kAudioUnitErr_NoConnection;
    OSStatus s = AudioComponentInstanceNew(comp, &o->unit);
    if (s) return s;
    o->tap = audio_tap_new(kind);
    s = AudioUnitAddRenderNotify(o->unit, output_tap_notify, o);
    AURenderCallbackStruct cb = {render, refcon};
    if (!s) s = AudioUnitSetProperty(o->unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb,
                                     sizeof(cb));
    if (!s && format) s = AudioUnitSetProperty(o->unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0,
                                               format, sizeof(*format));
    if (!s) s = AudioUnitInitialize(o->unit);
    if (!s) {
        AudioStreamBasicDescription device;
        UInt32 size = sizeof(device);
        if (!AudioUnitGetProperty(o->unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &device, &size))
            audio_tap_set_format(o->tap, &device);
    }
    if (s) {
        AudioComponentInstanceDispose(o->unit);
        o->unit = NULL;
    }
    return s;
}

OSStatus audio_output_set_format(struct audio_output *o, const AudioStreamBasicDescription *format)
{
    AudioUnitUninitialize(o->unit);
    OSStatus s = AudioUnitSetProperty(o->unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, format,
                                      sizeof(*format));
    OSStatus i = AudioUnitInitialize(o->unit);
    return s ? s : i;
}

OSStatus audio_output_start(struct audio_output *o)
{
    return o->unit ? AudioOutputUnitStart(o->unit) : kAudioUnitErr_Uninitialized;
}

OSStatus audio_output_stop(struct audio_output *o)
{
    if (!o->unit) return noErr;
    OSStatus s = AudioOutputUnitStop(o->unit);
    audio_tap_flush(o->tap);
    return s;
}

void audio_output_close(struct audio_output *o)
{
    if (!o->unit) return;
    AudioOutputUnitStop(o->unit);
    AudioUnitUninitialize(o->unit);
    AudioComponentInstanceDispose(o->unit);
    o->unit = NULL;
    audio_tap_flush(o->tap);
}

void bridge_audio_register(void)
{
    bridge_audio_hal_register();
    bridge_audio_unit_register();
    bridge_audio_toolbox_register();
    bridge_sound_register();
    bridge_sound_headers_register();
    bridge_sound_system_register();
    bridge_sound_converter_register();
    bridge_sound_input_register();
    bridge_openal_register();
    bridge_alut_register();
    bridge_music_register();
    bridge_audio_codec_register();
    bridge_audio_misc_register();
    bridge_au_listener_register();
    bridge_audio_queue_register();
    bridge_midi_register();
    bridge_speech_register();
}
