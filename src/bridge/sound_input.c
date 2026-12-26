#include "sound_internal.h"
#include "qt_internal.h"
#include "window.h"
#include "../log.h"

#include <dispatch/dispatch.h>
#include <errno.h>
#include <math.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>

#define F SND_FOURCC

enum {
    siWritePermission_ = 1, BLOCK = 512, RING_SECONDS = 4,
    siSampleRate_ = F('s', 'r', 'a', 't'), siSampleSize_ = F('s', 's', 'i', 'z'), siNumberChannels_ = F('c', 'h', 'a', 'n'),
    siCompressionType_ = F('c', 'o', 'm', 'p'), siCompressionFactor_ = F('c', 'm', 'f', 'a'),
    siTwosComplementOnOff_ = F('t', 'w', 'o', 's'), siAsync_ = F('a', 's', 'y', 'n'), siContinuous_ = F('c', 'o', 'n', 't'),
    siDeviceConnected_ = F('d', 'c', 'o', 'n'), siDeviceName_ = F('n', 'a', 'm', 'e'), siDeviceIcon_ = F('i', 'c', 'o', 'n'),
    siLevelMeterOnOff_ = F('l', 'm', 'e', 't'), siInputSource_ = F('s', 'o', 'u', 'r'),
    siInputSourceNames_ = F('s', 'n', 'a', 'm'), siRecordingQuality_ = F('q', 'u', 'a', 'l'),
    siSampleRateAvailable_ = F('s', 'r', 'a', 'v'), siSampleSizeAvailable_ = F('s', 's', 'a', 'v'),
    siChannelAvailable_ = F('c', 'h', 'a', 'v'), siCompressionAvailable_ = F('c', 'm', 'a', 'v'),
    siCDQuality_ = F('c', 'd', ' ', ' '), siBestQuality_ = F('b', 'e', 's', 't'), siBetterQuality_ = F('b', 'e', 't', 'r'),
    siGoodQuality_ = F('g', 'o', 'o', 'd'), rate22khz_ = 0x56ee8ba3,
    SPB_REFNUM = 0, SPB_COUNT = 4, SPB_MS = 8, SPB_LENGTH = 12, SPB_BUFFER = 16, SPB_COMPLETION = 20,
    SPB_INTERRUPT = 24, SPB_ERROR = 32,
};

enum source_kind { SOURCE_FILE, SOURCE_HOST };

struct device {
    enum source_kind kind;
    char path[1024];
    uint8_t name[256];
};

struct ref {
    int32_t refnum;
    struct device dev;
    int write;
    _Atomic int refs;
    float *samples;
    uint32_t frames, source_channels;
    double source_rate;
    AudioComponentInstance unit;
    float *ring, *scratch;
    uint32_t ring_frames;
    _Atomic uint64_t written;
    double clock;
    uint32_t rate;
    uint16_t bits, channels;
    int16_t twos8, continuous, meter_on;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    int active, paused, stop;
    pthread_t thread;
    int16_t status;
    uint8_t meter;
    uint32_t total_bytes, done_bytes, total_ms;
    struct ref *next;
};

static pthread_mutex_t refs_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ref *refs_list;
static int32_t next_refnum = 1;

static void mac_name(const char *text, int path, uint8_t out[256])
{
    out[0] = 0;
    CFStringRef s = path ? CFStringCreateWithFileSystemRepresentation(NULL, text)
                         : CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    if (!s) return;
    CFIndex used = 0;
    CFStringGetBytes(s, CFRangeMake(0, CFStringGetLength(s)), kCFStringEncodingMacRoman, '?', false, out + 1, 255,
                     &used);
    out[0] = (uint8_t)used;
    CFRelease(s);
}

static AudioDeviceID default_input(void)
{
    AudioObjectPropertyAddress where = {kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal,
                                        kAudioObjectPropertyElementMain};
    AudioDeviceID device = 0;
    UInt32 size = sizeof(device);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &where, 0, NULL, &size, &device)) return 0;
    return device;
}

static int devices(struct device *out)
{
    const char *v = getenv("S32_SOUND_INPUT");
    memset(out, 0, sizeof(*out));
    if (!v || !v[0] || !strcmp(v, "none")) return 0;
    if (!strcmp(v, "default")) {
        AudioDeviceID device = s32_headless() ? 0 : default_input();
        if (!device) return 0;
        out->kind = SOURCE_HOST;
        snprintf(out->path, sizeof(out->path), "default");
        AudioObjectPropertyAddress where = {kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal,
                                            kAudioObjectPropertyElementMain};
        CFStringRef name = NULL;
        UInt32 size = sizeof(name);
        if (!AudioObjectGetPropertyData(device, &where, 0, NULL, &size, &name) && name) {
            char text[512];
            if (CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8)) mac_name(text, 0, out->name);
            CFRelease(name);
        }
        return 1;
    }
    struct stat st;
    if (stat(v, &st) || !S_ISREG(st.st_mode)) return 0;
    out->kind = SOURCE_FILE;
    snprintf(out->path, sizeof(out->path), "%s", v);
    const char *base = strrchr(v, '/');
    mac_name(base ? base + 1 : v, 1, out->name);
    return 1;
}

static struct ref *ref_acquire(uint32_t refnum)
{
    pthread_mutex_lock(&refs_lock);
    struct ref *r = refs_list;
    while (r && r->refnum != (int32_t)refnum) r = r->next;
    if (r) atomic_fetch_add(&r->refs, 1);
    pthread_mutex_unlock(&refs_lock);
    return r;
}

static void ref_release(struct ref *r)
{
    if (atomic_fetch_sub(&r->refs, 1) != 1) return;
    if (r->unit) {
        AudioOutputUnitStop(r->unit);
        AudioUnitUninitialize(r->unit);
        AudioComponentInstanceDispose(r->unit);
    }
    free(r->samples);
    free(r->ring);
    free(r->scratch);
    pthread_cond_destroy(&r->cond);
    pthread_mutex_destroy(&r->lock);
    free(r);
}

static uint32_t new_handle(const void *bytes, uint32_t size)
{
    uint32_t h = s32_handle_new(size, 1);
    if (h && bytes && size) memcpy(g2h(gr32(h)), bytes, size);
    return h;
}

static uint32_t frame_bytes(const struct ref *r)
{
    return (uint32_t)r->channels * (r->bits / 8u);
}

static uint32_t ms_to_bytes(const struct ref *r, uint32_t ms)
{
    uint64_t frames = (uint64_t)ms * r->rate / (1000ull << 16);
    uint64_t bytes = frames * frame_bytes(r);
    return bytes > 0xffffffffu ? 0xffffffffu : (uint32_t)bytes;
}

static uint32_t bytes_to_ms(const struct ref *r, uint32_t bytes)
{
    uint32_t per = frame_bytes(r);
    if (!per || !r->rate) return 0;
    uint64_t ms = (uint64_t)bytes * 1000ull * 65536ull / ((uint64_t)per * r->rate);
    return ms > 0xffffffffu ? 0xffffffffu : (uint32_t)ms;
}

static int microphone_allowed(void)
{
    static int answer = -1;
    static pthread_mutex_t once = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&once);
    if (answer < 0) {
        extern void *const AVMediaTypeAudio __attribute__((weak_import));
        Class cls = objc_getClass("AVCaptureDevice");
        answer = 0;
        if (cls && &AVMediaTypeAudio && AVMediaTypeAudio) {
            long status = ((long (*)(id, SEL, void *))objc_msgSend)((id)cls,
                                                                    sel_registerName("authorizationStatusForMediaType:"),
                                                                    AVMediaTypeAudio);
            if (status == 3) {
                answer = 1;
            } else if (status == 0) {
                __block int granted = 0;
                dispatch_semaphore_t done = dispatch_semaphore_create(0);
                void (^handler)(signed char) = ^(signed char ok) {
                    granted = ok != 0;
                    dispatch_semaphore_signal(done);
                };
                ((void (*)(id, SEL, void *, id))objc_msgSend)(
                    (id)cls, sel_registerName("requestAccessForMediaType:completionHandler:"), AVMediaTypeAudio,
                    (id)handler);
                if (!dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 120 * NSEC_PER_SEC))) answer = granted;
            }
        }
    }
    int allowed = answer;
    pthread_mutex_unlock(&once);
    return allowed;
}

int s32_microphone_allowed(void)
{
    return microphone_allowed();
}

static OSStatus host_input(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                           UInt32 frames, AudioBufferList *unused)
{
    struct ref *r = refcon;
    uint32_t ch = r->source_channels;
    if (frames > 8192) return noErr;
    AudioBufferList list = {1, {{ch, frames * 4 * ch, r->scratch}}};
    if (AudioUnitRender(r->unit, flags, time, 1, frames, &list)) return noErr;
    uint64_t at = atomic_load(&r->written);
    for (uint32_t k = 0; k < frames; ++k)
        for (uint32_t c = 0; c < ch; ++c)
            r->ring[((at + k) % r->ring_frames) * ch + c] = r->scratch[k * ch + c];
    atomic_store(&r->written, at + frames);
    return noErr;
}

static int open_host(struct ref *r)
{
    AudioDeviceID device = default_input();
    AudioComponentDescription d = {kAudioUnitType_Output, kAudioUnitSubType_HALOutput, kAudioUnitManufacturer_Apple, 0,
                                   0};
    AudioComponent comp = device ? AudioComponentFindNext(NULL, &d) : NULL;
    if (!comp || AudioComponentInstanceNew(comp, &r->unit)) return 0;
    UInt32 on = 1, off = 0;
    AudioStreamBasicDescription hw = {0}, client = {0};
    UInt32 size = sizeof(hw);
    OSStatus s = AudioUnitSetProperty(r->unit, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Input, 1, &on, 4);
    if (!s) s = AudioUnitSetProperty(r->unit, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Output, 0, &off, 4);
    if (!s) s = AudioUnitSetProperty(r->unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &device,
                                     sizeof(device));
    if (!s) s = AudioUnitGetProperty(r->unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 1, &hw, &size);
    if (!s && (hw.mSampleRate <= 0 || !hw.mChannelsPerFrame)) s = -1;
    if (!s) {
        r->source_rate = hw.mSampleRate;
        r->source_channels = hw.mChannelsPerFrame >= 2 ? 2 : 1;
        client.mSampleRate = hw.mSampleRate;
        client.mFormatID = kAudioFormatLinearPCM;
        client.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        client.mBitsPerChannel = 32;
        client.mChannelsPerFrame = r->source_channels;
        client.mFramesPerPacket = 1;
        client.mBytesPerFrame = client.mBytesPerPacket = 4 * r->source_channels;
        s = AudioUnitSetProperty(r->unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 1, &client,
                                 sizeof(client));
    }
    if (!s) {
        r->ring_frames = (uint32_t)(hw.mSampleRate * RING_SECONDS);
        r->ring = calloc((size_t)r->ring_frames * r->source_channels, sizeof(float));
        r->scratch = calloc((size_t)8192 * r->source_channels, sizeof(float));
        AURenderCallbackStruct cb = {host_input, r};
        s = !r->ring || !r->scratch ? -1
                                    : AudioUnitSetProperty(r->unit, kAudioOutputUnitProperty_SetInputCallback,
                                                           kAudioUnitScope_Global, 0, &cb, sizeof(cb));
    }
    if (!s) s = AudioUnitInitialize(r->unit);
    if (s) {
        AudioComponentInstanceDispose(r->unit);
        r->unit = NULL;
        return 0;
    }
    return 1;
}

static float source_sample(struct ref *r, uint64_t index, uint32_t channel)
{
    uint32_t c = channel < r->source_channels ? channel : r->source_channels - 1;
    if (r->dev.kind == SOURCE_FILE) return index < r->frames ? r->samples[index * r->source_channels + c] : 0;
    uint64_t written = atomic_load(&r->written);
    if (index >= written || index + r->ring_frames <= written) return 0;
    return r->ring[(index % r->ring_frames) * r->source_channels + c];
}

static float sample_at(struct ref *r, double position, uint32_t channel)
{
    if (position < 0) position = 0;
    uint64_t i = (uint64_t)position;
    double frac = position - (double)i;
    float a = source_sample(r, i, channel);
    if (frac <= 0) return a;
    return (float)(a + (source_sample(r, i + 1, channel) - a) * frac);
}

static void wait_for_source(struct ref *r, double position)
{
    if (r->dev.kind != SOURCE_HOST) return;
    for (int k = 0; k < 100 && (double)atomic_load(&r->written) < position + 1; ++k) usleep(5000);
}

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static int sleep_until(struct ref *r, double deadline)
{
    for (;;) {
        pthread_mutex_lock(&r->lock);
        int stop = r->stop;
        pthread_mutex_unlock(&r->lock);
        if (stop) return 0;
        double left = deadline - now();
        if (left <= 0) return 1;
        usleep((useconds_t)(left > 0.01 ? 10000 : left * 1e6));
    }
}

struct job {
    struct ref *r;
    uint32_t spb, buffer, frames, completion, interrupt;
    int async;
};

static int16_t record(struct job *j)
{
    struct ref *r = j->r;
    uint32_t per = frame_bytes(r), done = 0, bits = r->bits;
    double ratio = r->source_rate / (r->rate / 65536.0), deadline = now();
    if (r->dev.kind == SOURCE_HOST) {
        r->clock = (double)atomic_load(&r->written);
        AudioOutputUnitStart(r->unit);
    }
    int stopped = 0;
    while (j->frames == UINT32_MAX || done < j->frames) {
        uint32_t block = j->frames == UINT32_MAX ? BLOCK : j->frames - done < BLOCK ? j->frames - done : BLOCK;
        deadline += block / (r->rate / 65536.0);
        if (!sleep_until(r, deadline)) {
            stopped = 1;
            break;
        }
        pthread_mutex_lock(&r->lock);
        int paused = r->paused;
        double clock = r->clock;
        pthread_mutex_unlock(&r->lock);
        if (paused) {
            pthread_mutex_lock(&r->lock);
            r->clock += block * ratio;
            pthread_mutex_unlock(&r->lock);
            continue;
        }
        wait_for_source(r, clock + block * ratio);
        float peak = 0;
        uint32_t at = j->buffer ? j->buffer + done * per : 0;
        for (uint32_t k = 0; k < block; ++k) {
            double position = clock + k * ratio;
            float left = sample_at(r, position, 0), right = sample_at(r, position, 1);
            float values[2] = {left, right};
            if (r->channels == 1) values[0] = r->source_channels > 1 ? (left + right) / 2 : left;
            else if (r->source_channels == 1) values[1] = left;
            for (uint32_t c = 0; c < r->channels; ++c) {
                float v = values[c] < -1 ? -1 : values[c] > 1 ? 1 : values[c];
                if (fabsf(v) > peak) peak = fabsf(v);
                if (!at) continue;
                if (bits == 8) {
                    long x = lrintf(v * 128.0f);
                    x = x < -128 ? -128 : x > 127 ? 127 : x;
                    gw8(at + k * per + c, (uint8_t)(r->twos8 ? (int8_t)x : (uint8_t)(x + 128)));
                } else {
                    long x = lrintf(v * 32768.0f);
                    x = x < -32768 ? -32768 : x > 32767 ? 32767 : x;
                    gw16(at + k * per + 2 * c, (uint16_t)(int16_t)x);
                }
            }
        }
        uint8_t level = (uint8_t)lrintf(peak * 255.0f);
        pthread_mutex_lock(&r->lock);
        r->clock += block * ratio;
        done += block;
        r->done_bytes = done * per;
        r->meter = level;
        pthread_mutex_unlock(&r->lock);
        if (j->interrupt) {
            uint32_t args[4] = {j->spb, at, level, bits};
            cpu_call(j->interrupt, args, 4);
        }
    }
    if (r->dev.kind == SOURCE_HOST) AudioOutputUnitStop(r->unit);
    pthread_mutex_lock(&r->lock);
    if (r->stop) stopped = 1;
    int16_t error = stopped ? snd_abortErr : snd_noErr;
    uint32_t bytes = done * per;
    gw32(j->spb + SPB_COUNT, bytes);
    gw32(j->spb + SPB_MS, bytes_to_ms(r, bytes));
    gw16(j->spb + SPB_ERROR, (uint16_t)error);
    r->status = 0;
    r->total_bytes = r->done_bytes = r->total_ms = 0;
    pthread_mutex_unlock(&r->lock);
    if (j->async && j->completion) {
        uint32_t args[1] = {j->spb};
        cpu_call(j->completion, args, 1);
    }
    pthread_mutex_lock(&r->lock);
    r->active = 0;
    r->stop = 0;
    r->paused = 0;
    pthread_cond_broadcast(&r->cond);
    pthread_mutex_unlock(&r->lock);
    return error;
}

static void *record_thread(void *arg)
{
    struct job *j = arg;
    record(j);
    ref_release(j->r);
    free(j);
    return NULL;
}

static void stop_recording(struct ref *r)
{
    pthread_mutex_lock(&r->lock);
    if (r->active) {
        r->stop = 1;
        if (!pthread_equal(r->thread, pthread_self()))
            while (r->active) pthread_cond_wait(&r->cond, &r->lock);
    }
    pthread_mutex_unlock(&r->lock);
}

static uint32_t icon_handle(void)
{
    return new_handle(NULL, 256);
}

BRIDGE(b_SPBVersion) { R32(c, 0x01058000); }

BRIDGE(b_SPBGetIndexedDevice)
{
    struct device d;
    int16_t count = (int16_t)A(c, 0);
    if (count < 1 || count > devices(&d)) {
        R32(c, (uint32_t)(int32_t)siBadSoundInDevice_);
        return;
    }
    if (A(c, 1)) memcpy(g2h(A(c, 1)), d.name, (size_t)d.name[0] + 1);
    if (A(c, 2)) gw32(A(c, 2), icon_handle());
    R32(c, 0);
}

static int same_name(const uint8_t *a, uint32_t guest)
{
    uint8_t n = gr8(guest);
    return n == a[0] && !memcmp(a + 1, g2h(guest + 1), n);
}

static struct ref *new_ref(const struct device *d, int16_t *err)
{
    struct ref *r = calloc(1, sizeof(*r));
    *err = snd_memFullErr;
    if (!r) return NULL;
    r->dev = *d;
    uint32_t bits = 16;
    *err = snd_noErr;
    if (d->kind == SOURCE_FILE) {
        r->samples = snd_load_file(d->path, &r->frames, &r->source_channels, &r->source_rate, &bits);
        if (!r->samples) *err = siNoSoundInHardware_;
        r->rate = (uint32_t)llround(r->source_rate * 65536.0);
    } else {
        if (!microphone_allowed()) *err = snd_permErr;
        else if (!open_host(r)) *err = siNoSoundInHardware_;
        r->rate = 44100u << 16;
    }
    if (*err) {
        free(r);
        return NULL;
    }
    r->bits = bits == 8 ? 8 : 16;
    r->channels = (uint16_t)r->source_channels;
    pthread_mutex_init(&r->lock, NULL);
    pthread_cond_init(&r->cond, NULL);
    atomic_store(&r->refs, 1);
    return r;
}

int snd_input_name(char *utf8, size_t size)
{
    struct device d;
    if (!devices(&d)) return 0;
    CFStringRef s = CFStringCreateWithPascalString(NULL, d.name, kCFStringEncodingMacRoman);
    int ok = s && CFStringGetCString(s, utf8, (CFIndex)size, kCFStringEncodingUTF8);
    if (s) CFRelease(s);
    return ok;
}

struct ref *snd_input_open(double *rate)
{
    struct device d;
    int16_t err;
    struct ref *r = devices(&d) ? new_ref(&d, &err) : NULL;
    if (r) *rate = r->source_rate;
    return r;
}

void snd_input_start(struct ref *r)
{
    if (r->unit) AudioOutputUnitStart(r->unit);
}

void snd_input_stop(struct ref *r)
{
    if (r->unit) AudioOutputUnitStop(r->unit);
}

void snd_input_read(struct ref *r, double position, double step, uint32_t frames, uint32_t channels, float *out)
{
    for (uint32_t k = 0; k < frames; ++k) {
        float left = sample_at(r, position + k * step, 0), right = sample_at(r, position + k * step, 1);
        if (channels == 1) {
            out[k] = (left + right) / 2;
        } else {
            out[2 * k] = left;
            out[2 * k + 1] = right;
        }
    }
}

void snd_input_close(struct ref *r) { ref_release(r); }

BRIDGE(b_SPBOpenDevice)
{
    uint32_t name = A(c, 0), out = A(c, 2);
    int write = (int16_t)A(c, 1) != 0;
    struct device d;
    if (!devices(&d)) {
        R32(c, (uint32_t)(int32_t)siNoSoundInHardware_);
        return;
    }
    if (name && gr8(name) && !same_name(d.name, name)) {
        R32(c, (uint32_t)(int32_t)siBadSoundInDevice_);
        return;
    }
    int16_t err;
    struct ref *r = new_ref(&d, &err);
    if (!r) {
        R32(c, (uint32_t)(int32_t)err);
        return;
    }
    r->write = write;
    pthread_mutex_lock(&refs_lock);
    r->refnum = next_refnum++;
    r->next = refs_list;
    refs_list = r;
    pthread_mutex_unlock(&refs_lock);
    if (out) gw32(out, (uint32_t)r->refnum);
    R32(c, 0);
}

BRIDGE(b_SPBCloseDevice)
{
    pthread_mutex_lock(&refs_lock);
    struct ref **at = &refs_list;
    while (*at && (*at)->refnum != (int32_t)A(c, 0)) at = &(*at)->next;
    struct ref *r = *at;
    if (r) *at = r->next;
    pthread_mutex_unlock(&refs_lock);
    if (!r) {
        R32(c, (uint32_t)(int32_t)siBadRefNum_);
        return;
    }
    stop_recording(r);
    ref_release(r);
    R32(c, 0);
}

BRIDGE(b_SPBRecord)
{
    uint32_t spb = A(c, 0);
    int async = (uint8_t)A(c, 1) != 0;
    struct ref *r = spb ? ref_acquire(gr32(spb + SPB_REFNUM)) : NULL;
    if (!r) {
        R32(c, (uint32_t)(int32_t)(spb ? siBadRefNum_ : snd_paramErr));
        return;
    }
    int16_t err = snd_noErr;
    uint32_t buffer = gr32(spb + SPB_BUFFER), length = gr32(spb + SPB_LENGTH), per = frame_bytes(r);
    uint32_t amount = gr32(spb + SPB_COUNT), ms = ms_to_bytes(r, gr32(spb + SPB_MS));
    if (ms > amount) amount = ms;
    if (!amount) amount = length;
    if (buffer && amount > length) amount = length;
    if (per) amount -= amount % per;
    if (!r->write) err = snd_permErr;
    else if (!buffer && !async) err = siNoBufferSpecified_;
    else if (buffer && amount && !gmem_is_mapped(buffer, amount)) err = snd_paramErr;
    pthread_mutex_lock(&r->lock);
    if (!err && r->active) err = siDeviceBusyErr_;
    if (err) {
        pthread_mutex_unlock(&r->lock);
        ref_release(r);
        R32(c, (uint32_t)(int32_t)err);
        return;
    }
    r->active = 1;
    r->stop = r->paused = 0;
    r->status = 1;
    r->meter = 0;
    r->done_bytes = 0;
    r->total_bytes = buffer ? amount : 0;
    r->total_ms = buffer ? bytes_to_ms(r, amount) : 0;
    r->thread = pthread_self();
    gw16(spb + SPB_ERROR, 1);
    struct job *j = calloc(1, sizeof(*j));
    *j = (struct job){r, spb, buffer, buffer ? amount / (per ? per : 1) : UINT32_MAX, gr32(spb + SPB_COMPLETION),
                      gr32(spb + SPB_INTERRUPT), async};
    if (!async) {
        pthread_mutex_unlock(&r->lock);
        err = record(j);
        free(j);
        ref_release(r);
        R32(c, (uint32_t)(int32_t)err);
        return;
    }
    if (gmem_share_hook) gmem_share_hook();
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    int failed = pthread_create(&r->thread, &attr, record_thread, j);
    pthread_attr_destroy(&attr);
    if (failed) {
        r->active = 0;
        r->status = 0;
        gw16(spb + SPB_ERROR, 0);
        pthread_mutex_unlock(&r->lock);
        free(j);
        ref_release(r);
        R32(c, (uint32_t)(int32_t)snd_memFullErr);
        return;
    }
    pthread_mutex_unlock(&r->lock);
    R32(c, 0);
}

static void control(struct gcall *c, int which)
{
    struct ref *r = ref_acquire(A(c, 0));
    if (!r) {
        R32(c, (uint32_t)(int32_t)siBadRefNum_);
        return;
    }
    if (which == 2) {
        stop_recording(r);
    } else {
        pthread_mutex_lock(&r->lock);
        if (r->active && !pthread_equal(r->thread, pthread_self())) r->paused = which == 0;
        pthread_mutex_unlock(&r->lock);
    }
    ref_release(r);
    R32(c, 0);
}

BRIDGE(b_SPBPauseRecording) { control(c, 0); }
BRIDGE(b_SPBResumeRecording) { control(c, 1); }
BRIDGE(b_SPBStopRecording) { control(c, 2); }

BRIDGE(b_SPBGetRecordingStatus)
{
    struct ref *r = ref_acquire(A(c, 0));
    if (!r) {
        R32(c, (uint32_t)(int32_t)siBadRefNum_);
        return;
    }
    pthread_mutex_lock(&r->lock);
    if (A(c, 1)) gw16(A(c, 1), (uint16_t)r->status);
    if (A(c, 2)) gw16(A(c, 2), r->meter);
    if (A(c, 3)) gw32(A(c, 3), r->total_bytes);
    if (A(c, 4)) gw32(A(c, 4), r->done_bytes);
    if (A(c, 5)) gw32(A(c, 5), r->total_ms);
    if (A(c, 6)) gw32(A(c, 6), bytes_to_ms(r, r->done_bytes));
    pthread_mutex_unlock(&r->lock);
    ref_release(r);
    R32(c, 0);
}

static void conversion(struct gcall *c, int to_bytes)
{
    struct ref *r = ref_acquire(A(c, 0));
    if (!r) {
        R32(c, (uint32_t)(int32_t)siBadRefNum_);
        return;
    }
    if (A(c, 1)) {
        uint32_t v = gr32(A(c, 1));
        pthread_mutex_lock(&r->lock);
        gw32(A(c, 1), to_bytes ? ms_to_bytes(r, v) : bytes_to_ms(r, v));
        pthread_mutex_unlock(&r->lock);
    }
    ref_release(r);
    R32(c, 0);
}

BRIDGE(b_SPBMillisecondsToBytes) { conversion(c, 1); }
BRIDGE(b_SPBBytesToMilliseconds) { conversion(c, 0); }

static uint32_t quality(const struct ref *r)
{
    return r->rate == (44100u << 16) && r->channels == 2 && r->bits == 16 ? siCDQuality_ : siBestQuality_;
}

static int16_t get_info(struct ref *r, uint32_t selector, uint32_t out)
{
    if (!out) return snd_paramErr;
    switch (selector) {
    case siSampleRate_: gw32(out, r->rate); return 0;
    case siSampleSize_: gw16(out, r->bits); return 0;
    case siNumberChannels_: gw16(out, r->channels); return 0;
    case siCompressionType_: gw32(out, F('N', 'O', 'N', 'E')); return 0;
    case siCompressionFactor_: gw16(out, 1); return 0;
    case siTwosComplementOnOff_: gw16(out, (uint16_t)(r->bits == 16 || r->twos8)); return 0;
    case siAsync_: gw16(out, 1); return 0;
    case siContinuous_: gw16(out, (uint16_t)r->continuous); return 0;
    case siDeviceConnected_: gw16(out, 1); return 0;
    case siDeviceName_: memcpy(g2h(out), r->dev.name, (size_t)r->dev.name[0] + 1); return 0;
    case siDeviceIcon_: gw32(out, icon_handle()); return 0;
    case siLevelMeterOnOff_:
        gw16(out, (uint16_t)r->meter_on);
        gw16(out + 2, r->meter);
        return 0;
    case siInputSource_: gw16(out, 1); return 0;
    case siInputSourceNames_: {
        uint8_t list[258];
        uint16_t one = 1;
        memcpy(list, &one, 2);
        memcpy(list + 2, r->dev.name, (size_t)r->dev.name[0] + 1);
        gw32(out, new_handle(list, 3u + r->dev.name[0]));
        return 0;
    }
    case siRecordingQuality_: gw32(out, quality(r)); return 0;
    case siSampleRateAvailable_: {
        uint32_t range[2] = {8000u << 16, 48000u << 16};
        gw16(out, 0);
        gw32(out + 2, new_handle(range, sizeof(range)));
        return 0;
    }
    case siSampleSizeAvailable_: {
        uint16_t sizes[2] = {8, 16};
        gw16(out, 2);
        gw32(out + 2, new_handle(sizes, sizeof(sizes)));
        return 0;
    }
    case siChannelAvailable_: gw16(out, 2); return 0;
    case siCompressionAvailable_: {
        uint32_t none = F('N', 'O', 'N', 'E');
        gw16(out, 1);
        gw32(out + 2, new_handle(&none, sizeof(none)));
        return 0;
    }
    }
    return siUnknownInfoType_;
}

static int16_t set_info(struct ref *r, uint32_t selector, uint32_t in)
{
    if (!in) return snd_paramErr;
    int16_t value = (int16_t)gr16(in);
    switch (selector) {
    case siSampleRate_:
        if (!gr32(in)) return snd_notEnoughHardwareErr;
        r->rate = gr32(in);
        return 0;
    case siSampleSize_:
        if (value != 8 && value != 16) return snd_notEnoughHardwareErr;
        r->bits = (uint16_t)value;
        return 0;
    case siNumberChannels_:
        if (value != 1 && value != 2) return snd_notEnoughHardwareErr;
        r->channels = (uint16_t)value;
        return 0;
    case siCompressionType_: return gr32(in) == F('N', 'O', 'N', 'E') ? 0 : siInvalidCompression_;
    case siTwosComplementOnOff_: r->twos8 = value == 1; return 0;
    case siContinuous_: r->continuous = value; return 0;
    case siLevelMeterOnOff_: r->meter_on = value != 0; return 0;
    case siInputSource_: return value == 1 ? 0 : snd_paramErr;
    case siRecordingQuality_: {
        uint32_t q = gr32(in);
        if (q == siCDQuality_) {
            r->rate = 44100u << 16;
            r->channels = 2;
            r->bits = 16;
        } else if (q == siBestQuality_) {
            r->rate = rate22khz_;
            r->channels = 1;
            r->bits = 8;
        } else {
            return q == siBetterQuality_ || q == siGoodQuality_ ? siInvalidCompression_ : siUnknownQuality_;
        }
        return 0;
    }
    }
    return siUnknownInfoType_;
}

static void device_info(struct gcall *c, int set)
{
    struct ref *r = ref_acquire(A(c, 0));
    if (!r) {
        R32(c, (uint32_t)(int32_t)siBadRefNum_);
        return;
    }
    int16_t err;
    pthread_mutex_lock(&r->lock);
    if (!set) err = get_info(r, A(c, 1), A(c, 2));
    else if (!r->write) err = snd_permErr;
    else if (r->active) err = siDeviceBusyErr_;
    else err = set_info(r, A(c, 1), A(c, 2));
    pthread_mutex_unlock(&r->lock);
    ref_release(r);
    R32(c, (uint32_t)(int32_t)err);
}

BRIDGE(b_SPBGetDeviceInfo) { device_info(c, 0); }
BRIDGE(b_SPBSetDeviceInfo) { device_info(c, 1); }

BRIDGE(b_SndRecord)
{
    uint32_t q = A(c, 2);
    struct device d;
    if (q != siCDQuality_ && q != siBestQuality_ && q != siBetterQuality_ && q != siGoodQuality_)
        R32(c, (uint32_t)(int32_t)siUnknownQuality_);
    else R32(c, (uint32_t)(int32_t)(devices(&d) ? snd_userCanceledErr : siNoSoundInHardware_));
}

BRIDGE(b_SPBSignInDevice) { R32(c, (uint32_t)(int32_t)snd_unimpErr); }

static void input_component_call(struct gcall *c, int16_t selector, unsigned words)
{
    uint32_t args[3] = {0, 0, 0};
    for (unsigned k = 0; k < words; ++k) args[k] = A(c, k + 1);
    R32(c, (uint32_t)(A(c, 0) ? qt_component_call(A(c, 0), selector, args, words) : snd_badComponentInstance));
}

#define INPUT_COMPONENT_CALL(name, selector, words) \
    BRIDGE(b_##name) { input_component_call(c, selector, words); }

INPUT_COMPONENT_CALL(SndInputReadAsync, 1, 1)
INPUT_COMPONENT_CALL(SndInputReadSync, 2, 1)
INPUT_COMPONENT_CALL(SndInputPauseRecording, 3, 0)
INPUT_COMPONENT_CALL(SndInputResumeRecording, 4, 0)
INPUT_COMPONENT_CALL(SndInputStopRecording, 5, 0)
INPUT_COMPONENT_CALL(SndInputGetStatus, 6, 3)
INPUT_COMPONENT_CALL(SndInputGetDeviceInfo, 7, 2)
INPUT_COMPONENT_CALL(SndInputSetDeviceInfo, 8, 2)
INPUT_COMPONENT_CALL(SndInputInitHardware, 9, 0)

static const struct bridge_def defs[] = {
    BFN("_SPBVersion", b_SPBVersion),
    BFN("_SPBGetIndexedDevice", b_SPBGetIndexedDevice),
    BFN("_SPBOpenDevice", b_SPBOpenDevice),
    BFN("_SPBCloseDevice", b_SPBCloseDevice),
    BFN("_SPBRecord", b_SPBRecord),
    BFN("_SPBPauseRecording", b_SPBPauseRecording),
    BFN("_SPBResumeRecording", b_SPBResumeRecording),
    BFN("_SPBStopRecording", b_SPBStopRecording),
    BFN("_SPBGetRecordingStatus", b_SPBGetRecordingStatus),
    BFN("_SPBMillisecondsToBytes", b_SPBMillisecondsToBytes),
    BFN("_SPBBytesToMilliseconds", b_SPBBytesToMilliseconds),
    BFN("_SPBGetDeviceInfo", b_SPBGetDeviceInfo),
    BFN("_SPBSetDeviceInfo", b_SPBSetDeviceInfo),
    BFN("_SndRecord", b_SndRecord),
    BFN("_SPBSignInDevice", b_SPBSignInDevice),
    BFN("_SPBSignOutDevice", b_SPBSignInDevice),
    BFN("_SndInputReadAsync", b_SndInputReadAsync),
    BFN("_SndInputReadSync", b_SndInputReadSync),
    BFN("_SndInputPauseRecording", b_SndInputPauseRecording),
    BFN("_SndInputResumeRecording", b_SndInputResumeRecording),
    BFN("_SndInputStopRecording", b_SndInputStopRecording),
    BFN("_SndInputGetStatus", b_SndInputGetStatus),
    BFN("_SndInputGetDeviceInfo", b_SndInputGetDeviceInfo),
    BFN("_SndInputSetDeviceInfo", b_SndInputSetDeviceInfo),
    BFN("_SndInputInitHardware", b_SndInputInitHardware),
};

void bridge_sound_input_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
