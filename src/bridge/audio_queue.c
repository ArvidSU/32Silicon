#include "audio.h"
#include "handles.h"
#include "window.h"
#include "../log.h"

#include <Block.h>
#include <dispatch/dispatch.h>
#include <math.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    QUEUE_MAGIC = 0x61717565,
    TIMELINE_MAGIC = 0x6171746c,
    G_BUFFER = 28,
    G_DATA = 32,
    G_DESCRIPTION = 16,
    MAX_CHANNELS = 16,
};

int s32_microphone_allowed(void);

struct buffer {
    uint32_t guest;
    uint32_t data;
    uint32_t capacity;
    uint32_t descriptions;
    uint32_t description_capacity;
    AudioQueueBufferRef host;
    struct buffer *next;
};

struct listener {
    struct queue *queue;
    AudioQueuePropertyID id;
    uint32_t proc, user;
    int dead;
    struct listener *next;
};

struct emulated;

struct queue {
    uint32_t magic;
    AudioQueueRef host;
    uint32_t handle;
    int input;
    int offline;
    AudioStreamBasicDescription format;
    uint32_t proc, user, block;
    AudioQueueProcessingTapRef processing;
    struct audio_tap *tap;
    pthread_mutex_t lock;
    struct buffer *buffers;
    struct listener *listeners;
    uint32_t time_cell;
    uint32_t scratch_descriptions;
    uint32_t scratch_count;
    struct emulated *emulated;
    volatile uint64_t started;
};

struct timeline {
    uint32_t magic;
    struct queue *queue;
    AudioQueueTimelineRef host;
    uint32_t handle;
};

static struct queue *queue_of(uint32_t handle)
{
    struct queue *q = handle && handle_is(handle) ? handle_host(handle) : NULL;
    return q && q->magic == QUEUE_MAGIC ? q : NULL;
}

static struct buffer *find_guest(struct queue *q, uint32_t guest)
{
    pthread_mutex_lock(&q->lock);
    struct buffer *b = q->buffers;
    while (b && b->guest != guest) b = b->next;
    pthread_mutex_unlock(&q->lock);
    return b;
}

static struct buffer *find_host(struct queue *q, AudioQueueBufferRef host)
{
    pthread_mutex_lock(&q->lock);
    struct buffer *b = q->buffers;
    while (b && b->host != host) b = b->next;
    pthread_mutex_unlock(&q->lock);
    return b;
}

static void attach(void)
{
    if (!gthread_current()) gthread_attach_sized(512 * 1024);
}

static void deliver_output(struct queue *q, uint32_t buffer)
{
    attach();
    if (q->block) {
        uint32_t args[3] = {q->block, q->handle, buffer};
        audio_guest_call(gr32(q->block + 12), args, 3);
    } else if (q->proc) {
        uint32_t args[3] = {q->user, q->handle, buffer};
        audio_guest_call(q->proc, args, 3);
    }
}

static void deliver_input(struct queue *q, uint32_t buffer, uint32_t time, uint32_t count, uint32_t descriptions)
{
    attach();
    if (q->block) {
        uint32_t args[6] = {q->block, q->handle, buffer, time, count, descriptions};
        audio_guest_call(gr32(q->block + 12), args, 6);
    } else if (q->proc) {
        uint32_t args[6] = {q->user, q->handle, buffer, time, count, descriptions};
        audio_guest_call(q->proc, args, 6);
    }
}

static uint32_t guest_descriptions(struct queue *q, struct buffer *b, const AudioStreamPacketDescription *in,
                                   UInt32 count)
{
    if (!in || !count) return 0;
    uint32_t to;
    if (b->description_capacity >= count) {
        to = b->descriptions;
    } else {
        if (q->scratch_count < count) {
            if (q->scratch_descriptions) gfree(q->scratch_descriptions);
            q->scratch_descriptions = gmalloc(count * G_DESCRIPTION);
            q->scratch_count = q->scratch_descriptions ? count : 0;
        }
        to = q->scratch_descriptions;
    }
    if (!to) return 0;
    memcpy(g2h(to), in, count * G_DESCRIPTION);
    return to;
}

static void output_callback(void *refcon, AudioQueueRef host, AudioQueueBufferRef buffer)
{
    struct queue *q = refcon;
    struct buffer *b = find_host(q, buffer);
    if (b) deliver_output(q, b->guest);
}

static void input_callback(void *refcon, AudioQueueRef host, AudioQueueBufferRef buffer, const AudioTimeStamp *time,
                           UInt32 count, const AudioStreamPacketDescription *descriptions)
{
    struct queue *q = refcon;
    struct buffer *b = find_host(q, buffer);
    if (!b) return;
    UInt32 size = buffer->mAudioDataByteSize;
    if (size > b->capacity) size = b->capacity;
    memcpy(g2h(b->data), buffer->mAudioData, size);
    gw32(b->guest + 8, size);
    uint32_t guest = guest_descriptions(q, b, descriptions, count);
    if (b->description_capacity >= count) gw32(b->guest + 24, guest ? count : 0);
    if (time) {
        memcpy(g2h(q->time_cell), time, sizeof(*time));
        s32_time_field_to_guest(g2h(q->time_cell), 8);
    }
    deliver_input(q, b->guest, time ? q->time_cell : 0, guest ? count : 0, guest);
}

static void processing(void *client, AudioQueueProcessingTapRef tap, UInt32 frames, AudioTimeStamp *time,
                       AudioQueueProcessingTapFlags *flags, UInt32 *out, AudioBufferList *io)
{
    struct queue *q = client;
    OSStatus s = AudioQueueProcessingTapGetSourceAudio(tap, frames, time, flags, out, io);
    if (s) {
        for (UInt32 k = 0; k < io->mNumberBuffers; ++k) {
            if (io->mBuffers[k].mData) memset(io->mBuffers[k].mData, 0, io->mBuffers[k].mDataByteSize);
        }
        *out = frames;
    }
    if (!q->offline) audio_tap_process(q->tap, io, *out);
}

static void install_tap(struct queue *q)
{
    UInt32 max_frames = 0;
    AudioStreamBasicDescription format;
    q->tap = audio_tap_new("queue");
    OSStatus s = AudioQueueProcessingTapNew(q->host, processing, q, kAudioQueueProcessingTap_PostEffects, &max_frames,
                                            &format, &q->processing);
    if (s) {
        q->processing = NULL;
        s32_warn("audio: could not tap audio queue 0x%08x (%d)%s", q->handle, (int)s,
                 s32_muted() ? "; it will not start while muted" : "");
        return;
    }
    audio_tap_set_format(q->tap, &format);
}

static struct queue *new_queue(int input, const AudioStreamBasicDescription *format, uint32_t proc, uint32_t user,
                               uint32_t block)
{
    struct queue *q = calloc(1, sizeof(*q));
    if (!q) return NULL;
    q->magic = QUEUE_MAGIC;
    q->input = input;
    q->format = *format;
    q->proc = proc;
    q->user = user;
    q->block = block ? s32_block_copy(block) : 0;
    q->time_cell = gcalloc(1, G_TIMESTAMP_SIZE);
    pthread_mutex_init(&q->lock, NULL);
    q->handle = handle_for_opaque(q);
    return q;
}

static void drop_queue(struct queue *q)
{
    handle_drop(q->handle);
    q->magic = 0;
    if (q->block) s32_block_release(q->block);
    gfree(q->time_cell);
    pthread_mutex_destroy(&q->lock);
    free(q);
}

static void finish_new(struct gcall *c, struct queue *q, OSStatus s, uint32_t out)
{
    if (s) {
        if (q) drop_queue(q);
        if (out) gw32(out, 0);
        R32(c, (uint32_t)s);
        return;
    }
    // A tap makes macOS take 4096 frames at a time, more than some games (Left 4 Dead 2) keep queued.
    if (!q->input && !q->emulated && audio_tap_wanted()) install_tap(q);
    if (out) gw32(out, q->handle);
    if (audio_trace()) audio_log("audio queue 0x%08x (%s)", q->handle, q->input ? "input" : "output");
    R32(c, 0);
}

BRIDGE(b_AudioQueueNewOutput)
{
    if (!A(c, 0) || !A(c, 1) || !A(c, 6)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioStreamBasicDescription format;
    memcpy(&format, AP(c, 0), sizeof(format));
    struct queue *q = new_queue(0, &format, A(c, 1), A(c, 2), 0);
    OSStatus s = q ? AudioQueueNewOutput(&format, output_callback, q, (CFRunLoopRef)audio_host_cf(A(c, 3)),
                                         (CFStringRef)audio_host_cf(A(c, 4)), A(c, 5), &q->host)
                   : (OSStatus)kAudio_MemFullError;
    finish_new(c, q, s, A(c, 6));
}

BRIDGE(b_AudioQueueNewOutputWithDispatchQueue)
{
    dispatch_queue_t callbacks = s32_dispatch_queue_host(A(c, 3));
    if (!A(c, 0) || !A(c, 1) || !A(c, 4) || !callbacks) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioStreamBasicDescription format;
    memcpy(&format, AP(c, 1), sizeof(format));
    struct queue *q = new_queue(0, &format, 0, 0, A(c, 4));
    OSStatus s = q ? AudioQueueNewOutputWithDispatchQueue(&q->host, &format, A(c, 2), callbacks,
                                                          ^(AudioQueueRef host, AudioQueueBufferRef buffer) {
                                                              output_callback(q, host, buffer);
                                                          })
                   : (OSStatus)kAudio_MemFullError;
    finish_new(c, q, s, A(c, 0));
}

enum source_kind { SOURCE_NONE, SOURCE_HOST, SOURCE_FILE };

static enum source_kind input_source(char *path, size_t size)
{
    const char *v = getenv("S32_SOUND_INPUT");
    if (!v || !v[0] || !strcmp(v, "none")) return SOURCE_NONE;
    if (!strcmp(v, "default")) return s32_headless() ? SOURCE_NONE : SOURCE_HOST;
    struct stat st;
    if (stat(v, &st) || !S_ISREG(st.st_mode)) return SOURCE_NONE;
    snprintf(path, size, "%s", v);
    return SOURCE_FILE;
}

static void queue_notify(struct queue *q, AudioQueuePropertyID id);

struct emulated {
    ExtAudioFileRef file;
    CFStringRef name;
    AudioStreamBasicDescription file_format;
    double rate;
    uint32_t frame_bytes;
    uint64_t opened;
    uint64_t first_start;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    int running, quit, metering, generation;
    struct buffer *fifo[64];
    unsigned head, count;
    uint64_t delivered;
    uint64_t started;
    Float32 volume;
    AudioQueueLevelMeterState meters[MAX_CHANNELS];
    CFRunLoopRef runloop;
    CFStringRef mode;
    dispatch_queue_t callbacks;
};

static double ticks_per_second(void)
{
    static double value;
    if (!value) value = AudioGetHostClockFrequency();
    return value;
}

static uint64_t now_ticks(void)
{
    return AudioGetCurrentHostTime();
}

static void meter(struct emulated *e, const uint8_t *data, uint32_t frames, const AudioStreamBasicDescription *f)
{
    uint32_t channels = f->mChannelsPerFrame < MAX_CHANNELS ? f->mChannelsPerFrame : MAX_CHANNELS;
    uint32_t bytes = f->mBitsPerChannel / 8;
    for (uint32_t ch = 0; ch < channels; ++ch) {
        double sum = 0, peak = 0;
        for (uint32_t i = 0; i < frames; ++i) {
            const uint8_t *p = data + (i * f->mChannelsPerFrame + ch) * bytes;
            double v = 0;
            if (f->mFormatFlags & kAudioFormatFlagIsFloat) {
                float x;
                memcpy(&x, p, 4);
                v = x;
            } else if (bytes == 2) {
                int16_t x;
                memcpy(&x, p, 2);
                v = x / 32768.0;
            } else if (bytes == 4) {
                int32_t x;
                memcpy(&x, p, 4);
                v = x / 2147483648.0;
            } else if (bytes == 1) {
                v = (f->mFormatFlags & kAudioFormatFlagIsSignedInteger) ? (int8_t)*p / 128.0 : (*p - 128) / 128.0;
            }
            sum += v * v;
            if (fabs(v) > peak) peak = fabs(v);
        }
        e->meters[ch].mAveragePower = frames ? (Float32)sqrt(sum / frames) : 0;
        e->meters[ch].mPeakPower = (Float32)peak;
    }
}

static void fill(struct queue *q, struct buffer *b, uint32_t frames)
{
    struct emulated *e = q->emulated;
    uint8_t *out = g2h(b->data);
    uint32_t got = 0;
    while (got < frames) {
        struct {
            UInt32 n;
            AudioBuffer b;
        } list = {1, {q->format.mChannelsPerFrame, (frames - got) * e->frame_bytes, out + got * e->frame_bytes}};
        UInt32 n = frames - got;
        if (ExtAudioFileRead(e->file, &n, (AudioBufferList *)&list) || !n) break;
        got += n;
    }
    int unsigned8 = q->format.mBitsPerChannel == 8 && !(q->format.mFormatFlags & kAudioFormatFlagIsSignedInteger) &&
                    !(q->format.mFormatFlags & kAudioFormatFlagIsFloat);
    if (got < frames) memset(out + got * e->frame_bytes, unsigned8 ? 0x80 : 0, (frames - got) * e->frame_bytes);
    if (e->metering) meter(e, out, frames, &q->format);
}

static void deliver_emulated(struct queue *q, struct buffer *b, const AudioTimeStamp *time)
{
    uint32_t cell = gmalloc(G_TIMESTAMP_SIZE);
    if (cell) {
        memcpy(g2h(cell), time, sizeof(*time));
        s32_time_field_to_guest(g2h(cell), 8);
    }
    deliver_input(q, b->guest, cell, 0, 0);
    if (cell) gfree(cell);
}

static void *emulated_thread(void *arg)
{
    struct queue *q = arg;
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    for (;;) {
        while (!e->quit && (!e->running || !e->count)) pthread_cond_wait(&e->cond, &e->lock);
        if (e->quit) break;
        struct buffer *b = e->fifo[e->head];
        e->head = (e->head + 1) % 64;
        --e->count;
        int generation = e->generation;
        uint32_t frames = e->frame_bytes ? b->capacity / e->frame_bytes : 0;
        AudioTimeStamp time;
        memset(&time, 0, sizeof(time));
        time.mSampleTime = (Float64)e->delivered;
        time.mHostTime = e->started + (uint64_t)(e->delivered / e->rate * ticks_per_second());
        time.mRateScalar = 1;
        time.mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid | kAudioTimeStampRateScalarValid;
        uint64_t due = e->started + (uint64_t)((e->delivered + frames) / e->rate * ticks_per_second());
        pthread_mutex_unlock(&e->lock);
        fill(q, b, frames);
        gw32(b->guest + 8, frames * e->frame_bytes);
        uint64_t now = now_ticks();
        if (due > now) {
            uint64_t wait_ns = AudioConvertHostTimeToNanos(due - now);
            struct timespec ts = {(time_t)(wait_ns / 1000000000ull), (long)(wait_ns % 1000000000ull)};
            nanosleep(&ts, NULL);
        }
        pthread_mutex_lock(&e->lock);
        if (e->quit) break;
        if (generation != e->generation || !e->running) continue;
        e->delivered += frames;
        pthread_mutex_unlock(&e->lock);
        if (e->runloop) {
            CFRunLoopPerformBlock(e->runloop, e->mode ? e->mode : kCFRunLoopDefaultMode, ^{
                deliver_emulated(q, b, &time);
            });
            CFRunLoopWakeUp(e->runloop);
        } else if (e->callbacks) {
            dispatch_async(e->callbacks, ^{
                deliver_emulated(q, b, &time);
            });
        } else {
            deliver_emulated(q, b, &time);
        }
        pthread_mutex_lock(&e->lock);
    }
    pthread_mutex_unlock(&e->lock);
    return NULL;
}

static OSStatus emulated_open(struct queue *q, const char *path, uint32_t runloop, uint32_t mode,
                              dispatch_queue_t callbacks)
{
    if (q->format.mFormatID != kAudioFormatLinearPCM || !q->format.mBytesPerFrame || !q->format.mSampleRate)
        return kAudioFormatUnsupportedDataFormatError;
    struct emulated *e = calloc(1, sizeof(*e));
    if (!e) return kAudio_MemFullError;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    OSStatus s = url ? ExtAudioFileOpenURL(url, &e->file) : (OSStatus)kAudio_FileNotFoundError;
    if (url) CFRelease(url);
    if (!s) {
        UInt32 size = sizeof(e->file_format);
        ExtAudioFileGetProperty(e->file, kExtAudioFileProperty_FileDataFormat, &size, &e->file_format);
        s = ExtAudioFileSetProperty(e->file, kExtAudioFileProperty_ClientDataFormat, sizeof(q->format), &q->format);
    }
    if (s) {
        if (e->file) ExtAudioFileDispose(e->file);
        free(e);
        return s;
    }
    const char *base = strrchr(path, '/');
    e->name = CFStringCreateWithFileSystemRepresentation(NULL, base ? base + 1 : path);
    e->rate = q->format.mSampleRate;
    e->frame_bytes = q->format.mBytesPerFrame;
    e->opened = now_ticks();
    e->volume = 1;
    e->runloop = runloop ? (CFRunLoopRef)CFRetain(audio_host_cf(runloop)) : NULL;
    e->mode = mode ? (CFStringRef)CFRetain(audio_host_cf(mode)) : NULL;
    e->callbacks = callbacks;
    if (callbacks) dispatch_retain(callbacks);
    pthread_mutex_init(&e->lock, NULL);
    pthread_cond_init(&e->cond, NULL);
    q->emulated = e;
    if (pthread_create(&e->thread, NULL, emulated_thread, q)) {
        q->emulated = NULL;
        ExtAudioFileDispose(e->file);
        free(e);
        return kAudio_MemFullError;
    }
    return noErr;
}

static OSStatus emulated_enqueue(struct queue *q, struct buffer *b)
{
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    OSStatus s = noErr;
    if (e->count == 64) {
        s = kAudioQueueErr_BufferInQueue;
    } else {
        e->fifo[(e->head + e->count) % 64] = b;
        ++e->count;
        pthread_cond_signal(&e->cond);
    }
    pthread_mutex_unlock(&e->lock);
    return s;
}

static OSStatus emulated_free(struct queue *q, struct buffer *b)
{
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    int queued = 0;
    for (unsigned k = 0; k < e->count; ++k) queued |= e->fifo[(e->head + k) % 64] == b;
    pthread_mutex_unlock(&e->lock);
    return queued ? kAudioQueueErr_BufferInQueue : noErr;
}

static void notify_running(struct queue *q)
{
    dispatch_async(dispatch_get_global_queue(0, 0), ^{
        queue_notify(q, kAudioQueueProperty_IsRunning);
    });
}

static OSStatus emulated_start(struct queue *q)
{
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    int was = e->running;
    if (!was) {
        uint64_t now = now_ticks();
        e->started = now - (uint64_t)(e->delivered / e->rate * ticks_per_second());
        if (!e->first_start) e->first_start = now;
        SInt64 position = (SInt64)((double)(now - e->first_start) / ticks_per_second() * e->file_format.mSampleRate);
        ExtAudioFileSeek(e->file, position);
        e->running = 1;
        pthread_cond_signal(&e->cond);
    }
    pthread_mutex_unlock(&e->lock);
    if (!was) notify_running(q);
    return noErr;
}

static OSStatus emulated_halt(struct queue *q, int reset_time)
{
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    int was = e->running;
    e->running = 0;
    ++e->generation;
    if (reset_time) {
        e->delivered = 0;
        e->head = e->count = 0;
    }
    pthread_mutex_unlock(&e->lock);
    if (was) notify_running(q);
    return noErr;
}

static OSStatus emulated_stop(struct queue *q) { return emulated_halt(q, 1); }
static OSStatus emulated_pause(struct queue *q) { return emulated_halt(q, 0); }

static OSStatus emulated_reset(struct queue *q)
{
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    e->head = e->count = 0;
    ++e->generation;
    pthread_mutex_unlock(&e->lock);
    return noErr;
}

static OSStatus emulated_dispose(struct queue *q)
{
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    e->quit = 1;
    pthread_cond_signal(&e->cond);
    pthread_mutex_unlock(&e->lock);
    pthread_join(e->thread, NULL);
    ExtAudioFileDispose(e->file);
    return noErr;
}

static OSStatus emulated_property_size(struct queue *q, AudioQueuePropertyID id, UInt32 *size)
{
    switch (id) {
    case kAudioQueueProperty_IsRunning:
    case kAudioQueueDeviceProperty_NumberChannels:
    case kAudioQueueProperty_EnableLevelMetering:
        *size = 4;
        return noErr;
    case kAudioQueueDeviceProperty_SampleRate:
        *size = 8;
        return noErr;
    case kAudioQueueProperty_StreamDescription:
        *size = sizeof(AudioStreamBasicDescription);
        return noErr;
    case kAudioQueueProperty_CurrentDevice:
        *size = sizeof(CFStringRef);
        return noErr;
    case kAudioQueueProperty_CurrentLevelMeter:
    case kAudioQueueProperty_CurrentLevelMeterDB:
        *size = q->format.mChannelsPerFrame * (UInt32)sizeof(AudioQueueLevelMeterState);
        return noErr;
    }
    return kAudioQueueErr_InvalidProperty;
}

static OSStatus emulated_get_property(struct queue *q, AudioQueuePropertyID id, void *out, UInt32 *size)
{
    struct emulated *e = q->emulated;
    UInt32 need = 0;
    OSStatus s = emulated_property_size(q, id, &need);
    if (s) return s;
    if (*size < need && id != kAudioQueueProperty_CurrentLevelMeter && id != kAudioQueueProperty_CurrentLevelMeterDB)
        return kAudioQueueErr_InvalidPropertySize;
    UInt32 v32 = 0;
    Float64 v64 = 0;
    switch (id) {
    case kAudioQueueProperty_IsRunning:
        v32 = (UInt32)e->running;
        memcpy(out, &v32, 4);
        break;
    case kAudioQueueDeviceProperty_NumberChannels:
        v32 = e->file_format.mChannelsPerFrame;
        memcpy(out, &v32, 4);
        break;
    case kAudioQueueProperty_EnableLevelMetering:
        v32 = (UInt32)e->metering;
        memcpy(out, &v32, 4);
        break;
    case kAudioQueueDeviceProperty_SampleRate:
        v64 = e->file_format.mSampleRate;
        memcpy(out, &v64, 8);
        break;
    case kAudioQueueProperty_StreamDescription:
        memcpy(out, &q->format, sizeof(q->format));
        break;
    case kAudioQueueProperty_CurrentDevice: {
        CFStringRef name = e->name ? CFRetain(e->name) : NULL;
        memcpy(out, &name, sizeof(name));
        break;
    }
    default: {
        UInt32 channels = *size / sizeof(AudioQueueLevelMeterState);
        if (channels > q->format.mChannelsPerFrame) channels = q->format.mChannelsPerFrame;
        if (channels > MAX_CHANNELS) channels = MAX_CHANNELS;
        AudioQueueLevelMeterState *m = out;
        for (UInt32 k = 0; k < channels; ++k) {
            m[k] = e->meters[k];
            if (id == kAudioQueueProperty_CurrentLevelMeterDB) {
                m[k].mAveragePower = m[k].mAveragePower > 0 ? (Float32)(20 * log10(m[k].mAveragePower)) : -120;
                m[k].mPeakPower = m[k].mPeakPower > 0 ? (Float32)(20 * log10(m[k].mPeakPower)) : -120;
            }
        }
        need = channels * (UInt32)sizeof(AudioQueueLevelMeterState);
        break;
    }
    }
    *size = need;
    return noErr;
}

static OSStatus emulated_set_property(struct queue *q, AudioQueuePropertyID id, const void *data, UInt32 size)
{
    if (id != kAudioQueueProperty_EnableLevelMetering) return kAudioQueueErr_InvalidProperty;
    if (size < 4) return kAudioQueueErr_InvalidPropertySize;
    UInt32 v;
    memcpy(&v, data, 4);
    q->emulated->metering = v != 0;
    return noErr;
}

static OSStatus emulated_get_parameter(struct queue *q, AudioQueueParameterID id, Float32 *value)
{
    if (id != kAudioQueueParam_Volume) return kAudioQueueErr_InvalidParameter;
    *value = q->emulated->volume;
    return noErr;
}

static OSStatus emulated_set_parameter(struct queue *q, AudioQueueParameterID id, Float32 value)
{
    if (id != kAudioQueueParam_Volume) return kAudioQueueErr_InvalidParameter;
    q->emulated->volume = value;
    return noErr;
}

static OSStatus emulated_time(struct queue *q, AudioTimeStamp *now, Boolean *discontinuity)
{
    struct emulated *e = q->emulated;
    pthread_mutex_lock(&e->lock);
    uint64_t t = now_ticks();
    double frames = e->running ? (double)(t - e->started) / ticks_per_second() * e->rate : (double)e->delivered;
    pthread_mutex_unlock(&e->lock);
    now->mSampleTime = frames;
    now->mHostTime = t;
    now->mRateScalar = 1;
    now->mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid | kAudioTimeStampRateScalarValid;
    *discontinuity = 0;
    return noErr;
}

static OSStatus emulated_device_time(struct queue *q, AudioTimeStamp *now)
{
    struct emulated *e = q->emulated;
    uint64_t t = now_ticks();
    now->mSampleTime = (double)(t - e->opened) / ticks_per_second() * e->file_format.mSampleRate;
    now->mHostTime = t;
    now->mRateScalar = 1;
    now->mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid | kAudioTimeStampRateScalarValid;
    return noErr;
}

static OSStatus emulated_translate(struct queue *q, const AudioTimeStamp *in, AudioTimeStamp *out)
{
    struct emulated *e = q->emulated;
    double rate = e->file_format.mSampleRate;
    if (in->mFlags & kAudioTimeStampSampleTimeValid) {
        out->mSampleTime = in->mSampleTime;
        out->mHostTime = e->opened + (uint64_t)(in->mSampleTime / rate * ticks_per_second());
    } else if (in->mFlags & kAudioTimeStampHostTimeValid) {
        out->mHostTime = in->mHostTime;
        out->mSampleTime = (double)(in->mHostTime - e->opened) / ticks_per_second() * rate;
    } else {
        return kAudio_ParamError;
    }
    out->mRateScalar = 1;
    out->mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid | kAudioTimeStampRateScalarValid;
    return noErr;
}

static void new_input(struct gcall *c, uint32_t format_ptr, uint32_t proc, uint32_t user, uint32_t block,
                      uint32_t runloop, uint32_t mode, uint32_t flags, dispatch_queue_t callbacks, uint32_t out)
{
    if (!format_ptr || !out) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioStreamBasicDescription format;
    memcpy(&format, g2h(format_ptr), sizeof(format));
    char path[1024];
    enum source_kind kind = input_source(path, sizeof(path));
    if (kind == SOURCE_NONE) {
        gw32(out, 0);
        R32(c, (uint32_t)kAudioQueueErr_InvalidDevice);
        return;
    }
    if (kind == SOURCE_HOST && !s32_microphone_allowed()) {
        gw32(out, 0);
        R32(c, (uint32_t)kAudioQueueErr_Permissions);
        return;
    }
    struct queue *q = new_queue(1, &format, proc, user, block);
    if (!q) {
        R32(c, (uint32_t)kAudio_MemFullError);
        return;
    }
    OSStatus s;
    if (kind == SOURCE_FILE) {
        s = emulated_open(q, path, runloop, mode, callbacks);
    } else if (callbacks) {
        s = AudioQueueNewInputWithDispatchQueue(&q->host, &format, flags, callbacks,
                                                ^(AudioQueueRef host, AudioQueueBufferRef buffer,
                                                  const AudioTimeStamp *time, UInt32 count,
                                                  const AudioStreamPacketDescription *descriptions) {
                                                    input_callback(q, host, buffer, time, count, descriptions);
                                                });
    } else {
        s = AudioQueueNewInput(&format, input_callback, q, (CFRunLoopRef)audio_host_cf(runloop),
                               (CFStringRef)audio_host_cf(mode), flags, &q->host);
    }
    finish_new(c, q, s, out);
}

BRIDGE(b_AudioQueueNewInput) { new_input(c, A(c, 0), A(c, 1), A(c, 2), 0, A(c, 3), A(c, 4), A(c, 5), NULL, A(c, 6)); }

BRIDGE(b_AudioQueueNewInputWithDispatchQueue)
{
    dispatch_queue_t callbacks = s32_dispatch_queue_host(A(c, 3));
    if (!callbacks || !A(c, 4)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    new_input(c, A(c, 1), 0, 0, A(c, 4), 0, 0, A(c, 2), callbacks, A(c, 0));
}

static OSStatus allocate(struct queue *q, uint32_t size, uint32_t descriptions, uint32_t out)
{
    if (!out) return kAudio_ParamError;
    AudioQueueBufferRef host = NULL;
    OSStatus s = noErr;
    if (!q->emulated) {
        s = descriptions ? AudioQueueAllocateBufferWithPacketDescriptions(q->host, size, descriptions, &host)
                         : AudioQueueAllocateBuffer(q->host, size, &host);
        if (s) return s;
    }
    uint32_t data_bytes = (size + 15) & ~15u;
    uint32_t guest = gcalloc(1, G_DATA + data_bytes + descriptions * G_DESCRIPTION);
    struct buffer *b = guest ? calloc(1, sizeof(*b)) : NULL;
    if (!b) {
        if (guest) gfree(guest);
        if (host) AudioQueueFreeBuffer(q->host, host);
        return kAudio_MemFullError;
    }
    b->guest = guest;
    b->data = guest + G_DATA;
    b->capacity = size;
    b->description_capacity = descriptions;
    b->descriptions = descriptions ? b->data + data_bytes : 0;
    b->host = host;
    gw32(guest, size);
    gw32(guest + 4, b->data);
    gw32(guest + 16, descriptions);
    gw32(guest + 20, b->descriptions);
    pthread_mutex_lock(&q->lock);
    b->next = q->buffers;
    q->buffers = b;
    pthread_mutex_unlock(&q->lock);
    gw32(out, guest);
    return noErr;
}

BRIDGE(b_AudioQueueAllocateBuffer)
{
    struct queue *q = queue_of(A(c, 0));
    R32(c, q ? (uint32_t)allocate(q, A(c, 1), 0, A(c, 2)) : (uint32_t)kAudio_ParamError);
}

BRIDGE(b_AudioQueueAllocateBufferWithPacketDescriptions)
{
    struct queue *q = queue_of(A(c, 0));
    R32(c, q ? (uint32_t)allocate(q, A(c, 1), A(c, 2), A(c, 3)) : (uint32_t)kAudio_ParamError);
}

static void unlink_buffer(struct queue *q, struct buffer *b)
{
    pthread_mutex_lock(&q->lock);
    for (struct buffer **p = &q->buffers; *p; p = &(*p)->next) {
        if (*p == b) {
            *p = b->next;
            break;
        }
    }
    pthread_mutex_unlock(&q->lock);
    gfree(b->guest);
    free(b);
}

BRIDGE(b_AudioQueueFreeBuffer)
{
    struct queue *q = queue_of(A(c, 0));
    struct buffer *b = q ? find_guest(q, A(c, 1)) : NULL;
    if (!b) {
        R32(c, (uint32_t)(q ? kAudioQueueErr_InvalidBuffer : kAudio_ParamError));
        return;
    }
    OSStatus s = q->emulated ? emulated_free(q, b) : AudioQueueFreeBuffer(q->host, b->host);
    if (!s) unlink_buffer(q, b);
    R32(c, (uint32_t)s);
}

static void stage(struct queue *q, struct buffer *b, uint32_t count)
{
    UInt32 size = gr32(b->guest + 8);
    if (size > b->capacity) size = b->capacity;
    memcpy(b->host->mAudioData, g2h(b->data), size);
    b->host->mAudioDataByteSize = size;
    if (b->description_capacity && !count) {
        UInt32 n = gr32(b->guest + 24);
        if (n > b->description_capacity) n = b->description_capacity;
        memcpy(b->host->mPacketDescriptions, g2h(b->descriptions), n * G_DESCRIPTION);
        b->host->mPacketDescriptionCount = n;
    }
}

BRIDGE(b_AudioQueueEnqueueBuffer)
{
    struct queue *q = queue_of(A(c, 0));
    struct buffer *b = q ? find_guest(q, A(c, 1)) : NULL;
    if (!b) {
        R32(c, (uint32_t)(q ? kAudioQueueErr_InvalidBuffer : kAudio_ParamError));
        return;
    }
    if (q->emulated) {
        R32(c, (uint32_t)emulated_enqueue(q, b));
        return;
    }
    if (!q->input) stage(q, b, A(c, 2));
    R32(c, (uint32_t)AudioQueueEnqueueBuffer(q->host, b->host, A(c, 2), A(c, 2) ? AP(c, 3) : NULL));
}

_Static_assert(sizeof(AudioQueueParameterEvent) == 8, "AudioQueueParameterEvent");

BRIDGE(b_AudioQueueEnqueueBufferWithParameters)
{
    struct queue *q = queue_of(A(c, 0));
    struct buffer *b = q ? find_guest(q, A(c, 1)) : NULL;
    if (!b) {
        R32(c, (uint32_t)(q ? kAudioQueueErr_InvalidBuffer : kAudio_ParamError));
        return;
    }
    if (q->emulated) {
        R32(c, (uint32_t)emulated_enqueue(q, b));
        return;
    }
    if (!q->input) stage(q, b, A(c, 2));
    AudioTimeStamp start = {0}, actual;
    if (A(c, 8)) memcpy(&start, AP(c, 8), sizeof(start));
    s32_time_field_to_host(&start, 8);
    memset(&actual, 0, sizeof(actual));
    OSStatus s = AudioQueueEnqueueBufferWithParameters(q->host, b->host, A(c, 2), A(c, 2) ? AP(c, 3) : NULL, A(c, 4),
                                                       A(c, 5), A(c, 6), A(c, 6) ? AP(c, 7) : NULL,
                                                       A(c, 8) ? &start : NULL, A(c, 9) ? &actual : NULL);
    s32_time_field_to_guest(&actual, 8);
    if (!s && A(c, 9)) memcpy(AP(c, 9), &actual, sizeof(actual));
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueStart)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    if (q->emulated) {
        R32(c, (uint32_t)emulated_start(q));
        return;
    }
    if (!q->input && !q->offline && !q->processing && s32_muted()) {
        R32(c, (uint32_t)kAudioQueueErr_CannotStart);
        return;
    }
    AudioTimeStamp start = {0};
    if (A(c, 1)) memcpy(&start, AP(c, 1), sizeof(start));
    s32_time_field_to_host(&start, 8);
    OSStatus s = AudioQueueStart(q->host, A(c, 1) ? &start : NULL);
    if (!s && !q->offline) q->started = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    if (audio_trace()) audio_log("AudioQueueStart 0x%08x -> %d", q->handle, (int)s);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueuePrime)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    if (q->emulated) {
        if (A(c, 2)) gw32(A(c, 2), 0);
        R32(c, (uint32_t)kAudioQueueErr_InvalidQueueType);
        return;
    }
    UInt32 prepared = 0;
    OSStatus s = AudioQueuePrime(q->host, A(c, 1), A(c, 2) ? &prepared : NULL);
    if (!s && A(c, 2)) gw32(A(c, 2), prepared);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueStop)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    if (A(c, 1)) q->started = 0;
    OSStatus s = q->emulated ? emulated_stop(q) : AudioQueueStop(q->host, (Boolean)A(c, 1));
    if (q->tap) audio_tap_flush(q->tap);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueuePause)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    R32(c, (uint32_t)(q->emulated ? emulated_pause(q) : AudioQueuePause(q->host)));
}

BRIDGE(b_AudioQueueFlush)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    R32(c, (uint32_t)(q->emulated ? noErr : AudioQueueFlush(q->host)));
}

BRIDGE(b_AudioQueueReset)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    R32(c, (uint32_t)(q->emulated ? emulated_reset(q) : AudioQueueReset(q->host)));
}

BRIDGE(b_AudioQueueDispose)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    int immediate = (Boolean)A(c, 1);
    OSStatus s;
    if (q->emulated) {
        s = emulated_dispose(q);
        immediate = 1;
    } else {
        s = AudioQueueDispose(q->host, (Boolean)immediate);
    }
    if (q->tap) audio_tap_flush(q->tap);
    if (s) {
        R32(c, (uint32_t)s);
        return;
    }
    pthread_mutex_lock(&q->lock);
    for (struct listener *l = q->listeners; l; l = l->next) l->dead = 1;
    pthread_mutex_unlock(&q->lock);
    handle_drop(q->handle);
    if (immediate) {
        struct buffer *b = q->buffers;
        q->buffers = NULL;
        while (b) {
            struct buffer *next = b->next;
            gfree(b->guest);
            free(b);
            b = next;
        }
    }
    q->magic = 0;
    R32(c, 0);
}

static int cf_property(AudioQueuePropertyID id)
{
    return id == kAudioQueueProperty_CurrentDevice;
}

static int starting(struct queue *q)
{
    UInt32 running = 0, size = 4;
    if (!q->started) return 0;
    if (clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - q->started > 2000000000ull || AudioQueueGetProperty(q->host, kAudioQueueProperty_IsRunning, &running, &size)
        || running) {
        q->started = 0;
        return 0;
    }
    return 1;
}

static OSStatus host_get_property(struct queue *q, AudioQueuePropertyID id, void *out, UInt32 *size)
{
    UInt32 needed = 0, metering = 0, four = 4;
    OSStatus s = AudioQueueGetPropertySize(q->host, id, &needed);
    if (s) return s;
    if ((id == kAudioQueueProperty_CurrentLevelMeter || id == kAudioQueueProperty_CurrentLevelMeterDB)
        && !AudioQueueGetProperty(q->host, kAudioQueueProperty_EnableLevelMetering, &metering, &four) && !metering)
        return kAudioQueueErr_InvalidPropertyValue;
    if (*size < needed || !out) return kAudio_ParamError;
    *size = needed;
    s = AudioQueueGetProperty(q->host, id, out, size);
    if (!s && id == kAudioQueueProperty_IsRunning && starting(q)) *(UInt32 *)out = 1;
    return s;
}

BRIDGE(b_AudioQueueGetPropertySize)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    UInt32 size = 0;
    OSStatus s = q->emulated ? emulated_property_size(q, A(c, 1), &size) : AudioQueueGetPropertySize(q->host, A(c, 1), &size);
    if (!s && cf_property(A(c, 1))) size = 4;
    if (!s && A(c, 2)) gw32(A(c, 2), size);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueGetProperty)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q || !A(c, 3)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioQueuePropertyID id = A(c, 1);
    OSStatus s;
    if (cf_property(id)) {
        if (gr32(A(c, 3)) < 4) {
            R32(c, (uint32_t)kAudio_ParamError);
            return;
        }
        CFTypeRef value = NULL;
        UInt32 size = sizeof(value);
        s = q->emulated ? emulated_get_property(q, id, &value, &size)
                        : AudioQueueGetProperty(q->host, id, &value, &size);
        if (!s) {
            gw32(A(c, 2), q->emulated ? audio_guest_cf(value) : audio_guest_cf(value));
            gw32(A(c, 3), 4);
        }
    } else {
        UInt32 size = gr32(A(c, 3));
        s = q->emulated ? emulated_get_property(q, id, AP(c, 2), &size) : host_get_property(q, id, AP(c, 2), &size);
        if (!s) gw32(A(c, 3), size);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueSetProperty)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioQueuePropertyID id = A(c, 1);
    OSStatus s;
    if (cf_property(id)) {
        if (A(c, 3) < 4) {
            R32(c, (uint32_t)kAudioQueueErr_InvalidPropertySize);
            return;
        }
        CFTypeRef value = audio_host_cf(gr32(A(c, 2)));
        s = q->emulated ? kAudioQueueErr_InvalidDevice : AudioQueueSetProperty(q->host, id, &value, sizeof(value));
    } else {
        s = q->emulated ? emulated_set_property(q, id, AP(c, 2), A(c, 3))
                        : AudioQueueSetProperty(q->host, id, AP(c, 2), A(c, 3));
        if (s == kAudioFormatUnsupportedPropertyError) s = kAudioQueueErr_InvalidProperty;
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueGetParameter)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    Float32 value = 0;
    OSStatus s = q->emulated ? emulated_get_parameter(q, A(c, 1), &value) : AudioQueueGetParameter(q->host, A(c, 1), &value);
    if (!s && A(c, 2)) memcpy(AP(c, 2), &value, 4);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueSetParameter)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    R32(c, (uint32_t)(q->emulated ? emulated_set_parameter(q, A(c, 1), AF(c, 2))
                                  : AudioQueueSetParameter(q->host, A(c, 1), AF(c, 2))));
}

static void property_callback(void *refcon, AudioQueueRef host, AudioQueuePropertyID id)
{
    struct listener *l = refcon;
    if (l->dead) return;
    attach();
    uint32_t args[3] = {l->user, l->queue->handle, id};
    audio_guest_call(l->proc, args, 3);
}

static void queue_notify(struct queue *q, AudioQueuePropertyID id)
{
    pthread_mutex_lock(&q->lock);
    struct listener *found[16];
    unsigned n = 0;
    for (struct listener *l = q->listeners; l && n < 16; l = l->next) {
        if (!l->dead && l->id == id) found[n++] = l;
    }
    pthread_mutex_unlock(&q->lock);
    for (unsigned k = 0; k < n; ++k) property_callback(found[k], NULL, id);
}

BRIDGE(b_AudioQueueAddPropertyListener)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q || !A(c, 2)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    struct listener *l = calloc(1, sizeof(*l));
    if (!l) {
        R32(c, (uint32_t)kAudio_MemFullError);
        return;
    }
    l->queue = q;
    l->id = A(c, 1);
    l->proc = A(c, 2);
    l->user = A(c, 3);
    OSStatus s = q->emulated ? (l->id == kAudioQueueProperty_IsRunning ? noErr : (OSStatus)kAudioQueueErr_InvalidProperty)
                             : AudioQueueAddPropertyListener(q->host, l->id, property_callback, l);
    if (s) {
        free(l);
        R32(c, (uint32_t)s);
        return;
    }
    pthread_mutex_lock(&q->lock);
    l->next = q->listeners;
    q->listeners = l;
    pthread_mutex_unlock(&q->lock);
    R32(c, 0);
}

BRIDGE(b_AudioQueueRemovePropertyListener)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    pthread_mutex_lock(&q->lock);
    struct listener *found = NULL;
    for (struct listener *l = q->listeners; l; l = l->next) {
        if (!l->dead && l->id == A(c, 1) && l->proc == A(c, 2) && l->user == A(c, 3)) {
            found = l;
            l->dead = 1;
            break;
        }
    }
    pthread_mutex_unlock(&q->lock);
    if (!found) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    R32(c, q->emulated ? 0 : (uint32_t)AudioQueueRemovePropertyListener(q->host, found->id, property_callback, found));
}

static struct timeline *timeline_of(uint32_t handle)
{
    struct timeline *t = handle && handle_is(handle) ? handle_host(handle) : NULL;
    return t && t->magic == TIMELINE_MAGIC ? t : NULL;
}

BRIDGE(b_AudioQueueCreateTimeline)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q || !A(c, 1)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    struct timeline *t = calloc(1, sizeof(*t));
    if (!t) {
        R32(c, (uint32_t)kAudio_MemFullError);
        return;
    }
    OSStatus s = q->emulated ? noErr : AudioQueueCreateTimeline(q->host, &t->host);
    if (s) {
        free(t);
        gw32(A(c, 1), 0);
        R32(c, (uint32_t)s);
        return;
    }
    t->magic = TIMELINE_MAGIC;
    t->queue = q;
    t->handle = handle_for_opaque(t);
    gw32(A(c, 1), t->handle);
    R32(c, 0);
}

BRIDGE(b_AudioQueueDisposeTimeline)
{
    struct queue *q = queue_of(A(c, 0));
    struct timeline *t = timeline_of(A(c, 1));
    if (!q || !t || t->queue != q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    OSStatus s = q->emulated ? noErr : AudioQueueDisposeTimeline(q->host, t->host);
    handle_drop(t->handle);
    t->magic = 0;
    free(t);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueGetCurrentTime)
{
    struct queue *q = queue_of(A(c, 0));
    struct timeline *t = A(c, 1) ? timeline_of(A(c, 1)) : NULL;
    if (!q || (A(c, 1) && !t)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioTimeStamp now;
    memset(&now, 0, sizeof(now));
    Boolean discontinuity = 0;
    OSStatus s = q->emulated ? emulated_time(q, &now, &discontinuity)
                             : AudioQueueGetCurrentTime(q->host, t ? t->host : NULL, A(c, 2) ? &now : NULL,
                                                        A(c, 3) ? &discontinuity : NULL);
    if (!s && q->offline) s = kAudioHardwareBadDeviceError;
    if (now.mSampleTime < 0) now.mSampleTime = 0;
    s32_time_field_to_guest(&now, 8);
    if (!s && A(c, 2)) memcpy(AP(c, 2), &now, sizeof(now));
    if (!s && A(c, 3)) gw8(A(c, 3), discontinuity);
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueDeviceGetCurrentTime)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q || !A(c, 1)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioTimeStamp now;
    memset(&now, 0, sizeof(now));
    OSStatus s = q->emulated ? emulated_device_time(q, &now) : AudioQueueDeviceGetCurrentTime(q->host, &now);
    s32_time_field_to_guest(&now, 8);
    if (!s) memcpy(AP(c, 1), &now, sizeof(now));
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueDeviceTranslateTime)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q || !A(c, 1) || !A(c, 2)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioTimeStamp in, out;
    memcpy(&in, AP(c, 1), sizeof(in));
    memcpy(&out, AP(c, 2), sizeof(out));
    s32_time_field_to_host(&in, 8);
    OSStatus s = q->emulated ? emulated_translate(q, &in, &out) : AudioQueueDeviceTranslateTime(q->host, &in, &out);
    s32_time_field_to_guest(&out, 8);
    if (!s) memcpy(AP(c, 2), &out, sizeof(out));
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueDeviceGetNearestStartTime)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q || !A(c, 1)) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    AudioTimeStamp t;
    memcpy(&t, AP(c, 1), sizeof(t));
    s32_time_field_to_host(&t, 8);
    OSStatus s = q->emulated ? noErr : AudioQueueDeviceGetNearestStartTime(q->host, &t, A(c, 2));
    s32_time_field_to_guest(&t, 8);
    if (!s) memcpy(AP(c, 1), &t, sizeof(t));
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueSetOfflineRenderFormat)
{
    struct queue *q = queue_of(A(c, 0));
    if (!q) {
        R32(c, (uint32_t)kAudio_ParamError);
        return;
    }
    if (q->emulated) {
        R32(c, (uint32_t)kAudioQueueErr_InvalidQueueType);
        return;
    }
    AudioStreamBasicDescription format;
    if (A(c, 1)) memcpy(&format, AP(c, 1), sizeof(format));
    OSStatus s = AudioQueueSetOfflineRenderFormat(q->host, A(c, 1) ? &format : NULL, AP(c, 2));
    if (!s) q->offline = A(c, 1) != 0;
    R32(c, (uint32_t)s);
}

BRIDGE(b_AudioQueueOfflineRender)
{
    struct queue *q = queue_of(A(c, 0));
    struct buffer *b = q ? find_guest(q, A(c, 2)) : NULL;
    if (!b || !A(c, 1)) {
        R32(c, (uint32_t)(q ? kAudioQueueErr_InvalidBuffer : kAudio_ParamError));
        return;
    }
    if (q->emulated) {
        R32(c, (uint32_t)kAudioQueueErr_InvalidQueueType);
        return;
    }
    AudioTimeStamp time;
    memcpy(&time, AP(c, 1), sizeof(time));
    OSStatus s = AudioQueueOfflineRender(q->host, &time, b->host, A(c, 3));
    if (!s) {
        UInt32 size = b->host->mAudioDataByteSize;
        if (size > b->capacity) size = b->capacity;
        memcpy(g2h(b->data), b->host->mAudioData, size);
        gw32(b->guest + 8, size);
    }
    R32(c, (uint32_t)s);
}

static const struct bridge_def defs[] = {
    BFN("_AudioQueueNewOutput", b_AudioQueueNewOutput),
    BFN("_AudioQueueNewOutputWithDispatchQueue", b_AudioQueueNewOutputWithDispatchQueue),
    BFN("_AudioQueueNewInput", b_AudioQueueNewInput),
    BFN("_AudioQueueNewInputWithDispatchQueue", b_AudioQueueNewInputWithDispatchQueue),
    BFN("_AudioQueueAllocateBuffer", b_AudioQueueAllocateBuffer),
    BFN("_AudioQueueAllocateBufferWithPacketDescriptions", b_AudioQueueAllocateBufferWithPacketDescriptions),
    BFN("_AudioQueueFreeBuffer", b_AudioQueueFreeBuffer),
    BFN("_AudioQueueEnqueueBuffer", b_AudioQueueEnqueueBuffer),
    BFN("_AudioQueueEnqueueBufferWithParameters", b_AudioQueueEnqueueBufferWithParameters),
    BFN("_AudioQueueStart", b_AudioQueueStart),
    BFN("_AudioQueuePrime", b_AudioQueuePrime),
    BFN("_AudioQueueStop", b_AudioQueueStop),
    BFN("_AudioQueuePause", b_AudioQueuePause),
    BFN("_AudioQueueFlush", b_AudioQueueFlush),
    BFN("_AudioQueueReset", b_AudioQueueReset),
    BFN("_AudioQueueDispose", b_AudioQueueDispose),
    BFN("_AudioQueueGetPropertySize", b_AudioQueueGetPropertySize),
    BFN("_AudioQueueGetProperty", b_AudioQueueGetProperty),
    BFN("_AudioQueueSetProperty", b_AudioQueueSetProperty),
    BFN("_AudioQueueGetParameter", b_AudioQueueGetParameter),
    BFN("_AudioQueueSetParameter", b_AudioQueueSetParameter),
    BFN("_AudioQueueAddPropertyListener", b_AudioQueueAddPropertyListener),
    BFN("_AudioQueueRemovePropertyListener", b_AudioQueueRemovePropertyListener),
    BFN("_AudioQueueCreateTimeline", b_AudioQueueCreateTimeline),
    BFN("_AudioQueueDisposeTimeline", b_AudioQueueDisposeTimeline),
    BFN("_AudioQueueGetCurrentTime", b_AudioQueueGetCurrentTime),
    BFN("_AudioQueueDeviceGetCurrentTime", b_AudioQueueDeviceGetCurrentTime),
    BFN("_AudioQueueDeviceTranslateTime", b_AudioQueueDeviceTranslateTime),
    BFN("_AudioQueueDeviceGetNearestStartTime", b_AudioQueueDeviceGetNearestStartTime),
    BFN("_AudioQueueSetOfflineRenderFormat", b_AudioQueueSetOfflineRenderFormat),
    BFN("_AudioQueueOfflineRender", b_AudioQueueOfflineRender),
};

void bridge_audio_queue_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
