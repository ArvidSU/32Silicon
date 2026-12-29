#include "audio.h"
#include "handles.h"
#include "sound_internal.h"
#include "window.h"
#include "../log.h"

#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <math.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { FORMAT_MONO_FLOAT = 0x10010, FORMAT_STEREO_FLOAT = 0x10011, MAX_CONTEXTS = 16 };

struct capture {
    uint32_t handle;
    struct ref *input;
    double source_rate, rate, position;
    uint32_t channels, bits;
    uint32_t limit, stored, head;
    float *ring;
    uint64_t started;
    uint64_t produced;
    int running;
    char name[256];
    pthread_mutex_t lock;
    struct capture *next;
};

static pthread_mutex_t captures_lock = PTHREAD_MUTEX_INITIALIZER;
static struct capture *captures;

static const struct sample_format {
    ALenum format;
    uint32_t channels, bits;
} formats[] = {{AL_FORMAT_MONO8, 1, 8}, {AL_FORMAT_MONO16, 1, 16}, {AL_FORMAT_STEREO8, 2, 8},
               {AL_FORMAT_STEREO16, 2, 16}, {FORMAT_MONO_FLOAT, 1, 32}, {FORMAT_STEREO_FLOAT, 2, 32}};

static const struct sample_format *sample_format(ALenum format)
{
    for (unsigned k = 0; k < sizeof(formats) / sizeof(formats[0]); ++k)
        if (formats[k].format == format) return &formats[k];
    return NULL;
}

static ALenum first_error;

static void keep_host_error(void)
{
    ALenum host = alGetError();
    if (!first_error) first_error = host;
}

static void fail(ALenum error)
{
    keep_host_error();
    if (!first_error) first_error = error;
}

static int known_buffer(ALuint buffer)
{
    keep_host_error();
    if (alIsBuffer(buffer)) return 1;
    alGetError();
    fail(AL_INVALID_NAME);
    return 0;
}

static uint64_t now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

static struct capture *capture_of(uint32_t handle)
{
    if (!handle) return NULL;
    pthread_mutex_lock(&captures_lock);
    struct capture *k = captures;
    while (k && k->handle != handle) k = k->next;
    pthread_mutex_unlock(&captures_lock);
    return k;
}

static uint32_t capture_name(int list)
{
    static uint32_t cells[2];
    char name[256] = "";
    if (!snd_input_name(name, sizeof(name) - 1)) name[0] = 0;
    if (!cells[list]) cells[list] = bridge_data_alloc(260);
    size_t length = strlen(name);
    memset(g2h(cells[list]), 0, 260);
    memcpy(g2h(cells[list]), name, length);
    return cells[list];
}

static void advance(struct capture *k)
{
    if (!k->running) return;
    uint64_t due = (uint64_t)((double)(now() - k->started) / 1e9 * k->rate);
    double step = k->source_rate / k->rate;
    while (k->produced < due) {
        uint64_t missing = due - k->produced;
        if (k->stored + 1 < k->limit) {
            uint32_t at = (k->head + k->stored) % k->limit;
            uint32_t n = k->limit - 1 - k->stored;
            if (n > k->limit - at) n = k->limit - at;
            if (n > missing) n = (uint32_t)missing;
            snd_input_read(k->input, k->position, step, n, k->channels, k->ring + (size_t)at * k->channels);
            k->stored += n;
            missing = n;
        }
        k->position += (double)missing * step;
        k->produced += missing;
    }
}

BRIDGE(b_alcCaptureOpenDevice)
{
    uint32_t rate = A(c, 1);
    int32_t frames = (int32_t)A(c, 3);
    const struct sample_format *f = sample_format((ALenum)A(c, 2));
    struct capture *k = f && rate && frames > 0 ? calloc(1, sizeof(*k)) : NULL;
    if (k) k->input = snd_input_open(&k->source_rate);
    if (k && k->input) k->ring = calloc((size_t)frames * f->channels, sizeof(float));
    if (!k || !k->ring) {
        if (k && k->input) snd_input_close(k->input);
        free(k);
        R32(c, 0);
        return;
    }
    k->rate = rate;
    k->channels = f->channels;
    k->bits = f->bits;
    k->limit = (uint32_t)frames;
    snd_input_name(k->name, sizeof(k->name));
    pthread_mutex_init(&k->lock, NULL);
    k->handle = handle_for_opaque(k);
    pthread_mutex_lock(&captures_lock);
    k->next = captures;
    captures = k;
    pthread_mutex_unlock(&captures_lock);
    R32(c, k->handle);
}

BRIDGE(b_alcCaptureCloseDevice)
{
    struct capture *k = capture_of(A(c, 0));
    if (k) {
        pthread_mutex_lock(&captures_lock);
        struct capture **at = &captures;
        while (*at != k) at = &(*at)->next;
        *at = k->next;
        pthread_mutex_unlock(&captures_lock);
        handle_drop(k->handle);
        if (k->running) snd_input_stop(k->input);
        snd_input_close(k->input);
        pthread_mutex_destroy(&k->lock);
        free(k->ring);
        free(k);
    }
    R32(c, 1);
}

static void run(struct gcall *c, int running)
{
    struct capture *k = capture_of(A(c, 0));
    if (!k) return;
    pthread_mutex_lock(&k->lock);
    advance(k);
    if (k->running != running) {
        k->running = running;
        k->started = now();
        k->produced = 0;
        if (running) snd_input_start(k->input);
        else snd_input_stop(k->input);
    }
    pthread_mutex_unlock(&k->lock);
}

BRIDGE(b_alcCaptureStart) { run(c, 1); }
BRIDGE(b_alcCaptureStop) { run(c, 0); }

BRIDGE(b_alcCaptureSamples)
{
    struct capture *k = capture_of(A(c, 0));
    uint32_t out = A(c, 1), frames = A(c, 2);
    if (!k) return;
    pthread_mutex_lock(&k->lock);
    advance(k);
    if (out && frames <= k->stored) {
        uint32_t n = frames * k->channels;
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t at = (k->head + i / k->channels) % k->limit;
            float v = k->ring[(size_t)at * k->channels + i % k->channels];
            float clipped = v < -1 ? -1 : v > 1 ? 1 : v;
            if (k->bits == 32) memcpy(g2h(out + 4 * i), &v, 4);
            else if (k->bits == 16) gw16(out + 2 * i, (uint16_t)(int16_t)lrintf(clipped * 32767.0f));
            else gw8(out + i, (uint8_t)(lrintf(clipped * 127.0f) + 128));
        }
        k->head = (k->head + frames) % k->limit;
        k->stored -= frames;
    }
    pthread_mutex_unlock(&k->lock);
}

BRIDGE(b_alcGetIntegerv)
{
    struct capture *k = capture_of(A(c, 0));
    if (!k) {
        alcGetIntegerv(handle_host(A(c, 0)), (ALCenum)A(c, 1), (ALCsizei)A(c, 2), gp(A(c, 3)));
        return;
    }
    if (!A(c, 3) || (int32_t)A(c, 2) < 1) return;
    switch (A(c, 1)) {
    case ALC_CAPTURE_SAMPLES:
        pthread_mutex_lock(&k->lock);
        advance(k);
        gw32(A(c, 3), k->stored);
        pthread_mutex_unlock(&k->lock);
        break;
    case ALC_MAJOR_VERSION:
    case ALC_MINOR_VERSION: gw32(A(c, 3), 1); break;
    }
}

BRIDGE(b_alcGetError)
{
    struct capture *k = capture_of(A(c, 0));
    if (k) {
        R32(c, ALC_NO_ERROR);
        return;
    }
    ALCenum host = alcGetError(handle_host(A(c, 0)));
    if (!A(c, 0) && host == ALC_INVALID_DEVICE && captures) host = ALC_NO_ERROR;
    R32(c, (uint32_t)host);
}

BRIDGE(b_alcGetString)
{
    struct capture *k = capture_of(A(c, 0));
    ALCenum id = (ALCenum)A(c, 1);
    if (id == ALC_CAPTURE_DEVICE_SPECIFIER || id == ALC_CAPTURE_DEFAULT_DEVICE_SPECIFIER) {
        R32(c, capture_name(id == ALC_CAPTURE_DEVICE_SPECIFIER));
        return;
    }
    const char *text = (const char *)alcGetString(k ? NULL : handle_host(A(c, 0)), id);
    R32(c, s32_static_string(text));
}

BRIDGE(b_alGetError)
{
    keep_host_error();
    R32(c, (uint32_t)first_error);
    first_error = AL_NO_ERROR;
}

BRIDGE(b_alSourceUnqueueBuffers)
{
    ALuint source = A(c, 0);
    ALsizei n = (ALsizei)A(c, 1);
    if (n < 0) {
        fail(AL_INVALID_VALUE);
        return;
    }
    if (n > 0 && alIsSource(source)) {
        ALint state = 0, processed = 0, queued = 0;
        alGetSourcei(source, AL_BUFFERS_PROCESSED, &processed);
        if (n > processed) {
            alGetSourcei(source, AL_SOURCE_STATE, &state);
            alGetSourcei(source, AL_BUFFERS_QUEUED, &queued);
            if (n <= queued) {
                if (state != AL_INITIAL) fail(AL_INVALID_OPERATION);
                return;
            }
        }
    }
    alSourceUnqueueBuffers(source, n, gp(A(c, 2)));
}

static void rewind_source(ALuint source)
{
    alSourceRewind(source);
    if (alIsSource(source)) alSourcei(source, AL_SAMPLE_OFFSET, 0);
}

BRIDGE(b_alSourceRewind) { rewind_source(A(c, 0)); }

BRIDGE(b_alSourceRewindv)
{
    int32_t n = (int32_t)A(c, 0);
    if (n < 0 || (n && !A(c, 1))) {
        fail(AL_INVALID_VALUE);
        return;
    }
    for (int32_t k = 0; k < n; ++k) rewind_source(gr32(A(c, 1) + 4 * (uint32_t)k));
}

static void get_source(struct gcall *c, void (*get)(ALuint, ALenum, ALint *))
{
    ALint *out = gp(A(c, 2));
    get(A(c, 0), (ALenum)A(c, 1), out);
    if (A(c, 1) != AL_SOURCE_TYPE || !out || *out != AL_UNDETERMINED) return;
    ALint queued = 0;
    alGetSourcei(A(c, 0), AL_BUFFERS_QUEUED, &queued);
    if (queued > 0) *out = AL_STREAMING;
}

BRIDGE(b_alGetSourcei) { get_source(c, alGetSourcei); }
BRIDGE(b_alGetSourceiv) { get_source(c, alGetSourceiv); }

static pthread_mutex_t empty_lock = PTHREAD_MUTEX_INITIALIZER;
static ALuint *empty_buffers;
static size_t empty_count, empty_room;

static int is_empty(ALuint buffer, int forget)
{
    int found = 0;
    pthread_mutex_lock(&empty_lock);
    for (size_t k = 0; k < empty_count && !found; ++k) {
        if (empty_buffers[k] != buffer) continue;
        found = 1;
        if (forget) empty_buffers[k] = empty_buffers[--empty_count];
    }
    pthread_mutex_unlock(&empty_lock);
    return found;
}

static void mark_empty(ALuint buffer)
{
    pthread_mutex_lock(&empty_lock);
    if (empty_count == empty_room) {
        size_t room = empty_room ? empty_room * 2 : 64;
        ALuint *grown = realloc(empty_buffers, room * sizeof(*grown));
        if (grown) {
            empty_buffers = grown;
            empty_room = room;
        }
    }
    if (empty_count < empty_room) empty_buffers[empty_count++] = buffer;
    pthread_mutex_unlock(&empty_lock);
}

BRIDGE(b_alIsBuffer) { R32(c, (uint32_t)known_buffer(A(c, 0))); }

BRIDGE(b_alBufferData)
{
    static const uint8_t silence[8], silence8[2] = {0x80, 0x80};
    ALuint buffer = A(c, 0);
    ALenum format = (ALenum)A(c, 1);
    ALsizei size = (ALsizei)A(c, 3), rate = (ALsizei)A(c, 4);
    if (!known_buffer(buffer)) return;
    is_empty(buffer, 1);
    const struct sample_format *f = buffer && !size ? sample_format(format) : NULL;
    if (!f) {
        alBufferData(buffer, format, gp(A(c, 2)), size, rate);
        return;
    }
    alBufferData(buffer, format, f->bits == 8 ? silence8 : silence, (ALsizei)(f->channels * f->bits / 8), rate);
    mark_empty(buffer);
}

BRIDGE(b_alGetBufferi)
{
    ALint *out = gp(A(c, 2));
    alGetBufferi(A(c, 0), (ALenum)A(c, 1), out);
    if (A(c, 1) == AL_SIZE && out && is_empty(A(c, 0), 0)) *out = 0;
}

static struct {
    ALCcontext *context;
    float gain;
} gains[MAX_CONTEXTS];

static float *context_gain(void)
{
    ALCcontext *context = alcGetCurrentContext();
    if (!context) return NULL;
    unsigned k = 0;
    while (k < MAX_CONTEXTS - 1 && gains[k].context && gains[k].context != context) ++k;
    if (gains[k].context != context) {
        gains[k].context = context;
        gains[k].gain = 1;
    }
    return &gains[k].gain;
}

static void keep_gain(float wanted)
{
    float *gain = context_gain();
    if (gain && wanted >= 0) *gain = wanted;
    alListenerf(AL_GAIN, wanted >= 0 ? 0 : wanted);
}

BRIDGE(b_muted_alListenerf)
{
    if (A(c, 0) == AL_GAIN) keep_gain(AF(c, 1));
    else alListenerf((ALenum)A(c, 0), AF(c, 1));
}

BRIDGE(b_muted_alListenerfv)
{
    float value;
    if (A(c, 0) == AL_GAIN && A(c, 1)) {
        memcpy(&value, AP(c, 1), sizeof(value));
        keep_gain(value);
    } else {
        alListenerfv((ALenum)A(c, 0), AP(c, 1));
    }
}

static void muted_get_listener(struct gcall *c, void (*get)(ALenum, ALfloat *))
{
    float *gain = A(c, 0) == AL_GAIN && A(c, 1) ? context_gain() : NULL;
    if (gain) memcpy(AP(c, 1), gain, sizeof(*gain));
    else get((ALenum)A(c, 0), AP(c, 1));
}

BRIDGE(b_muted_alGetListenerf) { muted_get_listener(c, alGetListenerf); }
BRIDGE(b_muted_alGetListenerfv) { muted_get_listener(c, alGetListenerfv); }

int s32_al_make_current(ALCcontext *context)
{
    ALCboolean ok = alcMakeContextCurrent(context);
    if (s32_muted() && alcGetCurrentContext()) alListenerf(AL_GAIN, 0);
    return ok;
}

void s32_al_forget_context(ALCcontext *context)
{
    for (unsigned k = 0; k < MAX_CONTEXTS; ++k)
        if (gains[k].context == context) gains[k].gain = 1;
}

BRIDGE(b_alcMakeContextCurrent)
{
    if (A(c, 0) && !handle_host(A(c, 0))) {
        R32(c, 1);
        return;
    }
    R32(c, s32_al_make_current(handle_host(A(c, 0))));
}

BRIDGE(b_muted_alcDestroyContext)
{
    ALCcontext *context = handle_host(A(c, 0));
    s32_al_forget_context(context);
    alcDestroyContext(context);
}

static const struct bridge_def defs[] = {
    BFN("_alcCaptureOpenDevice", b_alcCaptureOpenDevice),
    BFN("_alcCaptureCloseDevice", b_alcCaptureCloseDevice),
    BFN("_alcCaptureStart", b_alcCaptureStart),
    BFN("_alcCaptureStop", b_alcCaptureStop),
    BFN("_alcCaptureSamples", b_alcCaptureSamples),
    BFN("_alcGetIntegerv", b_alcGetIntegerv),
    BFN("_alcGetError", b_alcGetError),
    BFN("_alcGetString", b_alcGetString),
    BFN("_alGetError", b_alGetError),
    BFN("_alSourceUnqueueBuffers", b_alSourceUnqueueBuffers),
    BFN("_alSourceRewind", b_alSourceRewind),
    BFN("_alSourceRewindv", b_alSourceRewindv),
    BFN("_alGetSourcei", b_alGetSourcei),
    BFN("_alGetSourceiv", b_alGetSourceiv),
    BFN("_alIsBuffer", b_alIsBuffer),
    BFN("_alBufferData", b_alBufferData),
    BFN("_alGetBufferi", b_alGetBufferi),
    BFN("_alGetBufferiv", b_alGetBufferi),
    BFN("_alcMakeContextCurrent", b_alcMakeContextCurrent),
};

static const struct bridge_def muted[] = {
    BFN("_alListenerf", b_muted_alListenerf),
    BFN("_alListenerfv", b_muted_alListenerfv),
    BFN("_alGetListenerf", b_muted_alGetListenerf),
    BFN("_alGetListenerfv", b_muted_alGetListenerfv),
    BFN("_alcDestroyContext", b_muted_alcDestroyContext),
};

void bridge_openal_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
    if (s32_muted()) bridge_register(muted, sizeof(muted) / sizeof(muted[0]));
}
