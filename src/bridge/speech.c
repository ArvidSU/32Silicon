#include "audio.h"
#include "cf.h"
#include "handles.h"
#include "window.h"
#include "../log.h"

#include <ApplicationServices/ApplicationServices.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static void *speech_function(const char *name)
{
    return dlsym(RTLD_DEFAULT, name);
}

#define SPEECH_FN(name) ((__typeof__(&name))speech_function(#name))
#define NewSpeechChannel SPEECH_FN(NewSpeechChannel)
#define DisposeSpeechChannel SPEECH_FN(DisposeSpeechChannel)
#define SpeakText SPEECH_FN(SpeakText)
#define SpeakBuffer SPEECH_FN(SpeakBuffer)
#define SpeakCFString SPEECH_FN(SpeakCFString)
#define StopSpeech SPEECH_FN(StopSpeech)
#define StopSpeechAt SPEECH_FN(StopSpeechAt)
#define PauseSpeechAt SPEECH_FN(PauseSpeechAt)
#define ContinueSpeech SPEECH_FN(ContinueSpeech)
#define SetSpeechRate SPEECH_FN(SetSpeechRate)
#define GetSpeechRate SPEECH_FN(GetSpeechRate)
#define SetSpeechPitch SPEECH_FN(SetSpeechPitch)
#define GetSpeechPitch SPEECH_FN(GetSpeechPitch)
#define SpeechManagerVersion SPEECH_FN(SpeechManagerVersion)
#define SetSpeechInfo SPEECH_FN(SetSpeechInfo)
#define GetSpeechInfo SPEECH_FN(GetSpeechInfo)
#define SetSpeechProperty SPEECH_FN(SetSpeechProperty)
#define CopySpeechProperty SPEECH_FN(CopySpeechProperty)
#define UseSpeechDictionary SPEECH_FN(UseSpeechDictionary)
#define CopyPhonemesFromText SPEECH_FN(CopyPhonemesFromText)
#define SpeechBusySystemWide SPEECH_FN(SpeechBusySystemWide)
#define GetVoiceDescription SPEECH_FN(GetVoiceDescription)

static CFStringRef speech_constant(const char *name)
{
    void *symbol = dlsym(RTLD_DEFAULT, name);
    return symbol ? *(CFStringRef const *)symbol : NULL;
}

#define kSpeechCharacterModeProperty speech_constant("kSpeechCharacterModeProperty")
#define kSpeechCommandDelimiterProperty speech_constant("kSpeechCommandDelimiterProperty")
#define kSpeechCommandPrefix speech_constant("kSpeechCommandPrefix")
#define kSpeechCommandSuffix speech_constant("kSpeechCommandSuffix")
#define kSpeechCurrentVoiceProperty speech_constant("kSpeechCurrentVoiceProperty")
#define kSpeechDictionaryAbbreviations speech_constant("kSpeechDictionaryAbbreviations")
#define kSpeechDictionaryEntryPhonemes speech_constant("kSpeechDictionaryEntryPhonemes")
#define kSpeechDictionaryEntrySpelling speech_constant("kSpeechDictionaryEntrySpelling")
#define kSpeechDictionaryLocaleIdentifier speech_constant("kSpeechDictionaryLocaleIdentifier")
#define kSpeechDictionaryModificationDate speech_constant("kSpeechDictionaryModificationDate")
#define kSpeechDictionaryPronunciations speech_constant("kSpeechDictionaryPronunciations")
#define kSpeechErrorCFCallBack speech_constant("kSpeechErrorCFCallBack")
#define kSpeechErrorCallbackCharacterOffset speech_constant("kSpeechErrorCallbackCharacterOffset")
#define kSpeechErrorCallbackSpokenString speech_constant("kSpeechErrorCallbackSpokenString")
#define kSpeechErrorCount speech_constant("kSpeechErrorCount")
#define kSpeechErrorNewest speech_constant("kSpeechErrorNewest")
#define kSpeechErrorNewestCharacterOffset speech_constant("kSpeechErrorNewestCharacterOffset")
#define kSpeechErrorOldest speech_constant("kSpeechErrorOldest")
#define kSpeechErrorOldestCharacterOffset speech_constant("kSpeechErrorOldestCharacterOffset")
#define kSpeechErrorsProperty speech_constant("kSpeechErrorsProperty")
#define kSpeechInputModeProperty speech_constant("kSpeechInputModeProperty")
#define kSpeechModeLiteral speech_constant("kSpeechModeLiteral")
#define kSpeechModeNormal speech_constant("kSpeechModeNormal")
#define kSpeechModePhoneme speech_constant("kSpeechModePhoneme")
#define kSpeechModeText speech_constant("kSpeechModeText")
#define kSpeechNoEndingProsody speech_constant("kSpeechNoEndingProsody")
#define kSpeechNoSpeechInterrupt speech_constant("kSpeechNoSpeechInterrupt")
#define kSpeechNumberModeProperty speech_constant("kSpeechNumberModeProperty")
#define kSpeechOutputToAudioDeviceProperty speech_constant("kSpeechOutputToAudioDeviceProperty")
#define kSpeechOutputToExtAudioFileProperty speech_constant("kSpeechOutputToExtAudioFileProperty")
#define kSpeechOutputToFileDescriptorProperty speech_constant("kSpeechOutputToFileDescriptorProperty")
#define kSpeechOutputToFileURLProperty speech_constant("kSpeechOutputToFileURLProperty")
#define kSpeechPhonemeCallBack speech_constant("kSpeechPhonemeCallBack")
#define kSpeechPhonemeInfoExample speech_constant("kSpeechPhonemeInfoExample")
#define kSpeechPhonemeInfoHiliteEnd speech_constant("kSpeechPhonemeInfoHiliteEnd")
#define kSpeechPhonemeInfoHiliteStart speech_constant("kSpeechPhonemeInfoHiliteStart")
#define kSpeechPhonemeInfoOpcode speech_constant("kSpeechPhonemeInfoOpcode")
#define kSpeechPhonemeInfoSymbol speech_constant("kSpeechPhonemeInfoSymbol")
#define kSpeechPhonemeOptionsProperty speech_constant("kSpeechPhonemeOptionsProperty")
#define kSpeechPhonemeSymbolsProperty speech_constant("kSpeechPhonemeSymbolsProperty")
#define kSpeechPitchBaseProperty speech_constant("kSpeechPitchBaseProperty")
#define kSpeechPitchModProperty speech_constant("kSpeechPitchModProperty")
#define kSpeechPreflightThenPause speech_constant("kSpeechPreflightThenPause")
#define kSpeechRateProperty speech_constant("kSpeechRateProperty")
#define kSpeechRecentSyncProperty speech_constant("kSpeechRecentSyncProperty")
#define kSpeechRefConProperty speech_constant("kSpeechRefConProperty")
#define kSpeechResetProperty speech_constant("kSpeechResetProperty")
#define kSpeechSpeechDoneCallBack speech_constant("kSpeechSpeechDoneCallBack")
#define kSpeechStatusNumberOfCharactersLeft speech_constant("kSpeechStatusNumberOfCharactersLeft")
#define kSpeechStatusOutputBusy speech_constant("kSpeechStatusOutputBusy")
#define kSpeechStatusOutputPaused speech_constant("kSpeechStatusOutputPaused")
#define kSpeechStatusPhonemeCode speech_constant("kSpeechStatusPhonemeCode")
#define kSpeechStatusProperty speech_constant("kSpeechStatusProperty")
#define kSpeechSyncCallBack speech_constant("kSpeechSyncCallBack")
#define kSpeechSynthesizerInfoIdentifier speech_constant("kSpeechSynthesizerInfoIdentifier")
#define kSpeechSynthesizerInfoManufacturer speech_constant("kSpeechSynthesizerInfoManufacturer")
#define kSpeechSynthesizerInfoProperty speech_constant("kSpeechSynthesizerInfoProperty")
#define kSpeechSynthesizerInfoVersion speech_constant("kSpeechSynthesizerInfoVersion")
#define kSpeechTextDoneCallBack speech_constant("kSpeechTextDoneCallBack")
#define kSpeechVoiceCreator speech_constant("kSpeechVoiceCreator")
#define kSpeechVoiceID speech_constant("kSpeechVoiceID")
#define kSpeechVolumeProperty speech_constant("kSpeechVolumeProperty")
#define kSpeechWordCFCallBack speech_constant("kSpeechWordCFCallBack")

enum {
    SPEECH_MAGIC = 0x73706368,
    RATE = 44100,
    WORD_GAP = RATE / 50,
    SENTENCE_GAP = RATE * 3 / 20,
    NO_POINT = -1,
    synthNotReady_ = -242,
    paramErr_ = -50,
    siUnknownInfoType_ = -231,
    G_STATUS = 8,
    G_ERRORS = 14,
};

struct speech;

struct capture {
    struct speech *owner;
    AudioFileID file;
    ExtAudioFileRef ext;
    uint8_t *header;
    size_t header_size, header_capacity;
    uint64_t data_offset;
    size_t base;
    uint64_t size;
};

struct speech {
    uint32_t magic;
    uint32_t handle;
    SpeechChannel host;
    int dead;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    dispatch_queue_t queue;
    uint32_t refcon;
    uint32_t text_done, speech_done, sync, error, phoneme, word, word_cf, error_cf;
    uint32_t cells;
    CFTypeRef direct;
    int direct_ext;
    uint32_t direct_guest;
    AudioDeviceID device;
    struct capture *capture;
    struct audio_output out;
    int out_open, out_running;
    float *audio;
    size_t frames, capacity, played;
    long pause_at, stop_at;
    int active, synthesizing, paused, host_finished, play_finished, reported;
    unsigned pending_host;
    uint32_t bytes;
    struct capture *retired;
    struct speech *next;
};

static pthread_mutex_t all_lock = PTHREAD_MUTEX_INITIALIZER;
static struct speech *all;
static struct speech *system_channel;

static void attach(void)
{
    if (!gthread_current()) gthread_attach_sized(512 * 1024);
}

static struct speech *speech_of(uint32_t handle)
{
    struct speech *r = handle && handle_is(handle) ? handle_host(handle) : NULL;
    return r && r->magic == SPEECH_MAGIC && !r->dead ? r : NULL;
}

static const AudioStreamBasicDescription stream_format = {
    RATE, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, 4, 1, 4, 1, 32, 0};

static int grow(struct speech *r, size_t frames)
{
    if (frames <= r->capacity) return 1;
    size_t capacity = r->capacity ? r->capacity : RATE;
    while (capacity < frames) capacity *= 2;
    float *bigger = realloc(r->audio, capacity * sizeof(float));
    if (!bigger) return 0;
    r->audio = bigger;
    r->capacity = capacity;
    return 1;
}

static OSStatus capture_read(void *client, SInt64 position, UInt32 count, void *buffer, UInt32 *actual)
{
    struct capture *k = client;
    struct speech *r = k->owner;
    pthread_mutex_lock(&r->lock);
    UInt32 got = 0;
    uint8_t *out = buffer;
    while (got < count) {
        uint64_t at = (uint64_t)position + got;
        if (k->data_offset && at >= k->data_offset) {
            size_t frame = k->base + (size_t)((at - k->data_offset) / 4);
            if (frame >= r->frames) break;
            size_t bytes = (r->frames - frame) * 4;
            size_t skip = (size_t)((at - k->data_offset) % 4);
            size_t n = bytes - skip < count - got ? bytes - skip : count - got;
            memcpy(out + got, (uint8_t *)(r->audio + frame) + skip, n);
            got += (UInt32)n;
        } else if (at < k->header_size) {
            size_t n = k->header_size - (size_t)at < count - got ? k->header_size - (size_t)at : count - got;
            memcpy(out + got, k->header + at, n);
            got += (UInt32)n;
        } else {
            break;
        }
    }
    pthread_mutex_unlock(&r->lock);
    *actual = got;
    return got ? noErr : kAudioFileEndOfFileError;
}

static OSStatus capture_write(void *client, SInt64 position, UInt32 count, const void *buffer, UInt32 *actual)
{
    struct capture *k = client;
    struct speech *r = k->owner;
    pthread_mutex_lock(&r->lock);
    const uint8_t *in = buffer;
    if (k->data_offset && (uint64_t)position >= k->data_offset) {
        uint64_t offset = (uint64_t)position - k->data_offset;
        size_t frame = k->base + (size_t)(offset / 4);
        size_t frames = count / 4;
        if (!(offset % 4) && grow(r, frame + frames)) {
            if (frame > r->frames) memset(r->audio + r->frames, 0, (frame - r->frames) * sizeof(float));
            memcpy(r->audio + frame, in, frames * 4);
            if (frame + frames > r->frames) r->frames = frame + frames;
        }
    } else {
        size_t end = (size_t)position + count;
        if (end > k->header_capacity) {
            size_t capacity = end + 4096;
            uint8_t *bigger = realloc(k->header, capacity);
            if (bigger) {
                memset(bigger + k->header_capacity, 0, capacity - k->header_capacity);
                k->header = bigger;
                k->header_capacity = capacity;
            }
        }
        if (end <= k->header_capacity) {
            memcpy(k->header + position, in, count);
            if (end > k->header_size) k->header_size = end;
        }
        if (!k->data_offset && count >= 12 && !memcmp(in, "data", 4)) k->data_offset = (uint64_t)position + 16;
    }
    if ((uint64_t)position + count > k->size) k->size = (uint64_t)position + count;
    pthread_mutex_unlock(&r->lock);
    *actual = count;
    return noErr;
}

static SInt64 capture_get_size(void *client)
{
    struct capture *k = client;
    return (SInt64)k->size;
}

static OSStatus capture_set_size(void *client, SInt64 size)
{
    struct capture *k = client;
    k->size = (uint64_t)size;
    return noErr;
}

static void free_capture(struct capture *k)
{
    if (!k) return;
    if (k->ext) ExtAudioFileDispose(k->ext);
    else if (k->file) AudioFileClose(k->file);
    free(k->header);
    free(k);
}

static struct capture *new_capture(struct speech *r)
{
    struct capture *k = calloc(1, sizeof(*k));
    if (!k) return NULL;
    k->owner = r;
    k->base = r->frames;
    OSStatus s = AudioFileInitializeWithCallbacks(k, capture_read, capture_write, capture_get_size, capture_set_size,
                                                  kAudioFileCAFType, &stream_format, 0, &k->file);
    if (!s) s = ExtAudioFileWrapAudioFileID(k->file, true, &k->ext);
    if (s) {
        free_capture(k);
        return NULL;
    }
    return k;
}

static void call_done(struct speech *r)
{
    if (r->dead || !r->speech_done) return;
    attach();
    uint32_t args[2] = {r->handle, r->refcon};
    audio_guest_call(r->speech_done, args, 2);
}

static void set_number(SpeechChannel chan, CFStringRef key, long long value)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongLongType, &value);
    if (n) {
        SetSpeechProperty(chan, key, n);
        CFRelease(n);
    }
}

static void finish(struct speech *r)
{
    dispatch_async(r->queue, ^{
        pthread_mutex_lock(&r->lock);
        int running = r->out_running;
        r->out_running = 0;
        struct capture *k = r->capture;
        r->capture = NULL;
        pthread_mutex_unlock(&r->lock);
        if (running) audio_output_stop(&r->out);
        if (k) {
            pthread_mutex_lock(&r->lock);
            struct capture *old = r->retired;
            r->retired = k;
            pthread_mutex_unlock(&r->lock);
            free_capture(old);
        }
        call_done(r);
        pthread_mutex_lock(&r->lock);
        r->frames = r->played = 0;
        r->paused = 0;
        r->pause_at = r->stop_at = NO_POINT;
        r->active = 0;
        pthread_cond_broadcast(&r->cond);
        pthread_mutex_unlock(&r->lock);
    });
}

static void check_done(struct speech *r)
{
    if (r->active && r->host_finished && r->play_finished && !r->reported) {
        r->reported = 1;
        finish(r);
    }
}

static OSStatus render(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                       UInt32 frames, AudioBufferList *io)
{
    struct speech *r = refcon;
    float *out = io->mNumberBuffers ? io->mBuffers[0].mData : NULL;
    if (!out) return noErr;
    UInt32 n = 0;
    pthread_mutex_lock(&r->lock);
    if (r->active && !r->play_finished && !r->paused) {
        size_t limit = r->frames;
        if (r->pause_at >= 0 && (size_t)r->pause_at < limit) limit = (size_t)r->pause_at;
        if (r->stop_at >= 0 && (size_t)r->stop_at < limit) limit = (size_t)r->stop_at;
        size_t available = limit > r->played ? limit - r->played : 0;
        n = available < frames ? (UInt32)available : frames;
        if (n) memcpy(out, r->audio + r->played, n * sizeof(float));
        r->played += n;
        if (r->pause_at >= 0 && r->played >= (size_t)r->pause_at) {
            r->paused = 1;
            r->pause_at = NO_POINT;
        }
        if ((r->stop_at >= 0 && r->played >= (size_t)r->stop_at) || (r->host_finished && r->played >= r->frames)) {
            r->play_finished = 1;
            check_done(r);
        }
    }
    pthread_mutex_unlock(&r->lock);
    if (n < frames) memset(out + n, 0, (frames - n) * sizeof(float));
    for (UInt32 k = 1; k < io->mNumberBuffers; ++k) {
        if (io->mBuffers[k].mData) memcpy(io->mBuffers[k].mData, out, io->mBuffers[k].mDataByteSize);
    }
    return noErr;
}

static OSStatus start_output(struct speech *r)
{
    if (!r->out_open) {
        OSStatus s = audio_output_open(&r->out, &stream_format, render, r, "speech");
        if (s) return s;
        r->out_open = 1;
    }
    if (r->device) {
        AudioUnitSetProperty(r->out.unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &r->device,
                             sizeof(r->device));
    }
    if (r->out_running) return noErr;
    OSStatus s = audio_output_start(&r->out);
    if (!s) r->out_running = 1;
    return s;
}

static void host_done(SpeechChannel chan, SRefCon refcon)
{
    struct speech *r = (struct speech *)refcon;
    pthread_mutex_lock(&r->lock);
    if (r->pending_host) --r->pending_host;
    if (!r->pending_host && r->active && !r->host_finished) {
        r->synthesizing = 0;
        r->host_finished = 1;
        if (r->direct || !r->out_running) r->play_finished = 1;
        check_done(r);
    }
    pthread_mutex_unlock(&r->lock);
}

static void host_text_done(SpeechChannel chan, SRefCon refcon, const void **next, unsigned long *bytes, SInt32 *flags)
{
    struct speech *r = (struct speech *)refcon;
    if (next) *next = NULL;
    if (bytes) *bytes = 0;
    if (r->dead || !r->text_done) return;
    attach();
    gw32(r->cells, 0);
    gw32(r->cells + 4, 0);
    gw32(r->cells + 8, flags ? (uint32_t)*flags : 0);
    uint32_t args[5] = {r->handle, r->refcon, r->cells, r->cells + 4, r->cells + 8};
    audio_guest_call(r->text_done, args, 5);
    uint32_t buffer = gr32(r->cells), length = gr32(r->cells + 4);
    if (next) *next = buffer && length && gmem_is_mapped(buffer, length) ? g2h(buffer) : NULL;
    if (bytes) *bytes = next && *next ? length : 0;
    if (flags) *flags = (SInt32)gr32(r->cells + 8);
}

static void host_sync(SpeechChannel chan, SRefCon refcon, OSType message)
{
    struct speech *r = (struct speech *)refcon;
    if (r->dead || !r->sync) return;
    attach();
    uint32_t args[3] = {r->handle, r->refcon, message};
    audio_guest_call(r->sync, args, 3);
}

static void host_error(SpeechChannel chan, SRefCon refcon, OSErr error, long position)
{
    struct speech *r = (struct speech *)refcon;
    if (r->dead || !r->error) return;
    attach();
    uint32_t args[4] = {r->handle, r->refcon, (uint32_t)(int32_t)error, (uint32_t)position};
    audio_guest_call(r->error, args, 4);
}

static void host_phoneme(SpeechChannel chan, SRefCon refcon, SInt16 opcode)
{
    struct speech *r = (struct speech *)refcon;
    if (r->dead || !r->phoneme) return;
    attach();
    uint32_t args[3] = {r->handle, r->refcon, (uint32_t)(int32_t)opcode};
    audio_guest_call(r->phoneme, args, 3);
}

static void host_word(SpeechChannel chan, SRefCon refcon, SRefCon position, UInt16 length)
{
    struct speech *r = (struct speech *)refcon;
    if (r->dead || !r->word) return;
    attach();
    uint32_t args[4] = {r->handle, r->refcon, (uint32_t)(uintptr_t)position, length};
    audio_guest_call(r->word, args, 4);
}

static void host_word_cf(SpeechChannel chan, SRefCon refcon, CFStringRef text, CFRange range)
{
    struct speech *r = (struct speech *)refcon;
    if (r->dead || !r->word_cf) return;
    attach();
    uint32_t args[5] = {r->handle, r->refcon, audio_guest_cf(text), (uint32_t)range.location, (uint32_t)range.length};
    audio_guest_call(r->word_cf, args, 5);
}

static void host_error_cf(SpeechChannel chan, SRefCon refcon, CFErrorRef error)
{
    struct speech *r = (struct speech *)refcon;
    if (r->dead || !r->error_cf) return;
    attach();
    uint32_t args[3] = {r->handle, r->refcon, audio_guest_cf(error)};
    audio_guest_call(r->error_cf, args, 3);
}


static void install(struct speech *r)
{
    SetSpeechInfo(r->host, soRefCon, r);
    SetSpeechInfo(r->host, soSpeechDoneCallBack, (void *)host_done);
    SetSpeechInfo(r->host, soTextDoneCallBack, (void *)host_text_done);
    SetSpeechInfo(r->host, soSyncCallBack, (void *)host_sync);
    SetSpeechInfo(r->host, soErrorCallBack, (void *)host_error);
    SetSpeechInfo(r->host, soPhonemeCallBack, (void *)host_phoneme);
    SetSpeechInfo(r->host, soWordCallBack, (void *)host_word);
}

static struct speech *new_record(SpeechChannel host)
{
    struct speech *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->magic = SPEECH_MAGIC;
    r->host = host;
    r->pause_at = r->stop_at = NO_POINT;
    r->cells = gcalloc(1, 16);
    r->queue = dispatch_queue_create("32silicon.speech", NULL);
    pthread_mutex_init(&r->lock, NULL);
    pthread_cond_init(&r->cond, NULL);
    r->handle = handle_for_opaque(r);
    install(r);
    pthread_mutex_lock(&all_lock);
    r->next = all;
    all = r;
    pthread_mutex_unlock(&all_lock);
    return r;
}

static int busy(struct speech *r)
{
    return r->active;
}

static void wait_idle(struct speech *r)
{
    pthread_mutex_lock(&r->lock);
    for (int k = 0; k < 40 && r->active; ++k) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 50000000;
        if (ts.tv_nsec >= 1000000000) {
            ts.tv_sec += 1;
            ts.tv_nsec -= 1000000000;
        }
        pthread_cond_timedwait(&r->cond, &r->lock, &ts);
    }
    pthread_mutex_unlock(&r->lock);
}

static void stop_playing(struct speech *r)
{
    pthread_mutex_lock(&r->lock);
    r->stop_at = (long)r->played;
    r->play_finished = 1;
    check_done(r);
    pthread_mutex_unlock(&r->lock);
}

static OSStatus halt(struct speech *r)
{
    stop_playing(r);
    OSStatus s = StopSpeech(r->host);
    wait_idle(r);
    return s;
}

enum speak_kind { SPEAK_TEXT, SPEAK_BUFFER, SPEAK_CF };

static OSStatus speak(struct speech *r, enum speak_kind kind, const void *text, uint32_t bytes, SInt32 flags,
                      CFStringRef string, CFDictionaryRef options)
{
    if (kind == SPEAK_CF ? !CFStringGetLength(string) : !bytes) return busy(r) ? halt(r) : noErr;
    r->bytes = kind == SPEAK_CF ? (uint32_t)CFStringGetLength(string) : bytes;
    if (r->direct) {
        if (busy(r)) {
            if (kind == SPEAK_BUFFER && (flags & kNoSpeechInterrupt)) return synthNotReady_;
            halt(r);
        }
        pthread_mutex_lock(&r->lock);
        r->active = 1;
        r->synthesizing = 1;
        r->host_finished = r->reported = 0;
        ++r->pending_host;
        r->play_finished = 1;
        pthread_mutex_unlock(&r->lock);
        OSStatus s;
        if (kind == SPEAK_CF) s = SpeakCFString(r->host, string, options);
        else s = kind == SPEAK_BUFFER ? SpeakBuffer(r->host, text, bytes, flags) : SpeakText(r->host, text, bytes);
        if (s) {
            pthread_mutex_lock(&r->lock);
            r->active = r->synthesizing = 0;
            r->reported = 1;
            --r->pending_host;
            pthread_mutex_unlock(&r->lock);
        }
        return s;
    }
    if (busy(r)) {
        if (kind == SPEAK_BUFFER && (flags & kNoSpeechInterrupt)) return synthNotReady_;
        halt(r);
    }
    struct capture *k = new_capture(r);
    if (!k) return synthNotReady_;
    long long ext = (long long)(intptr_t)k->ext;
    CFNumberRef target = CFNumberCreate(NULL, kCFNumberLongLongType, &ext);
    OSStatus s = target ? SetSpeechProperty(r->host, kSpeechOutputToExtAudioFileProperty, target) : synthNotReady_;
    if (target) CFRelease(target);
    if (s) {
        s32_warn("speech: could not keep speech channel 0x%08x off the device (%d); not speaking", r->handle, (int)s);
        free_capture(k);
        return synthNotReady_;
    }
    pthread_mutex_lock(&r->lock);
    struct capture *retired = r->retired;
    r->retired = NULL;
    r->capture = k;
    r->frames = r->played = 0;
    k->base = 0;
    r->active = 1;
    r->synthesizing = 1;
    r->host_finished = r->play_finished = r->reported = 0;
    ++r->pending_host;
    r->paused = kind == SPEAK_BUFFER && (flags & kPreflightThenPause);
    r->pause_at = r->stop_at = NO_POINT;
    pthread_mutex_unlock(&r->lock);
    free_capture(retired);
    if (start_output(r)) {
        s32_warn("speech: no output for channel 0x%08x; its speech is not heard", r->handle);
        pthread_mutex_lock(&r->lock);
        r->play_finished = 1;
        pthread_mutex_unlock(&r->lock);
    }
    if (kind == SPEAK_CF) s = SpeakCFString(r->host, string, options);
    else if (kind == SPEAK_BUFFER) s = SpeakBuffer(r->host, text, bytes, flags);
    else s = SpeakText(r->host, text, bytes);
    if (s) {
        pthread_mutex_lock(&r->lock);
        --r->pending_host;
        r->synthesizing = 0;
        r->active = 0;
        r->reported = 1;
        pthread_mutex_unlock(&r->lock);
        dispatch_async(r->queue, ^{
            pthread_mutex_lock(&r->lock);
            int running = r->out_running;
            r->out_running = 0;
            struct capture *old = r->capture;
            r->capture = NULL;
            pthread_cond_broadcast(&r->cond);
            pthread_mutex_unlock(&r->lock);
            if (running) audio_output_stop(&r->out);
            free_capture(old);
        });
    }
    return s;
}

static long find_gap(struct speech *r, size_t from, size_t gap)
{
    size_t run = 0;
    for (size_t k = from; k < r->frames; ++k) {
        if (fabsf(r->audio[k]) < 1e-3f) {
            if (++run >= gap) return (long)(k + 1 - run);
        } else {
            run = 0;
        }
    }
    return (long)r->frames;
}

static long boundary(struct speech *r, SInt32 where)
{
    if (where == kEndOfWord) return find_gap(r, r->played, WORD_GAP);
    if (where == kEndOfSentence) return find_gap(r, r->played, SENTENCE_GAP);
    return (long)r->played;
}

BRIDGE(b_NewSpeechChannel)
{
    VoiceSpec voice;
    if (A(c, 0)) memcpy(&voice, AP(c, 0), sizeof(voice));
    SpeechChannel host = NULL;
    OSStatus s = NewSpeechChannel(A(c, 0) ? &voice : NULL, &host);
    struct speech *r = s ? NULL : new_record(host);
    if (!s && !r) {
        DisposeSpeechChannel(host);
        s = -108;
    }
    if (A(c, 1)) gw32(A(c, 1), r ? r->handle : 0);
    R32(c, (uint32_t)s);
}

static void dispose(struct speech *r)
{
    if (busy(r)) halt(r);
    pthread_mutex_lock(&r->lock);
    r->dead = 1;
    pthread_mutex_unlock(&r->lock);
    DisposeSpeechChannel(r->host);
    dispatch_sync(r->queue, ^{
    });
    free_capture(r->retired);
    r->retired = NULL;
    free_capture(r->capture);
    r->capture = NULL;
    if (r->out_open) audio_output_close(&r->out);
    r->out_open = 0;
    if (r->direct) CFRelease(r->direct);
    r->direct = NULL;
    handle_drop(r->handle);
    pthread_mutex_lock(&all_lock);
    for (struct speech **p = &all; *p; p = &(*p)->next) {
        if (*p == r) {
            *p = r->next;
            break;
        }
    }
    pthread_mutex_unlock(&all_lock);
}

BRIDGE(b_DisposeSpeechChannel)
{
    struct speech *r = speech_of(A(c, 0));
    if (!r) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    dispose(r);
    R32(c, 0);
}

#define CHANNEL(i)                                                                                                     \
    struct speech *r = speech_of(A(c, i));                                                                            \
    if (!r) {                                                                                                          \
        R32(c, (uint32_t)paramErr_);                                                                                   \
        return;                                                                                                        \
    }

BRIDGE(b_SpeakText)
{
    CHANNEL(0);
    if (A(c, 2) && !gmem_is_mapped(A(c, 1), A(c, 2))) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    R32(c, (uint32_t)speak(r, SPEAK_TEXT, AP(c, 1), A(c, 2), 0, NULL, NULL));
}

BRIDGE(b_SpeakBuffer)
{
    CHANNEL(0);
    if (A(c, 2) && !gmem_is_mapped(A(c, 1), A(c, 2))) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    R32(c, (uint32_t)speak(r, SPEAK_BUFFER, AP(c, 1), A(c, 2), (SInt32)A(c, 3), NULL, NULL));
}

BRIDGE(b_SpeakCFString)
{
    CHANNEL(0);
    if (!A(c, 1)) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    R32(c, (uint32_t)speak(r, SPEAK_CF, NULL, 0, 0, (CFStringRef)audio_host_cf(A(c, 1)),
                           (CFDictionaryRef)audio_host_cf(A(c, 2))));
}

BRIDGE(b_SpeakString)
{
    uint32_t text = A(c, 0);
    uint32_t length = text ? gr8(text) : 0;
    pthread_mutex_lock(&all_lock);
    struct speech *r = system_channel;
    pthread_mutex_unlock(&all_lock);
    if (!length) {
        if (r && busy(r)) halt(r);
        R32(c, 0);
        return;
    }
    if (!r) {
        SpeechChannel host = NULL;
        OSStatus s = NewSpeechChannel(NULL, &host);
        r = s ? NULL : new_record(host);
        if (!r) {
            R32(c, (uint32_t)(s ? s : -108));
            return;
        }
        pthread_mutex_lock(&all_lock);
        system_channel = r;
        pthread_mutex_unlock(&all_lock);
    }
    CFStringRef string = CFStringCreateWithBytes(NULL, g2h(text + 1), length, kCFStringEncodingMacRoman, false);
    OSStatus s = string ? speak(r, SPEAK_CF, NULL, 0, 0, string, NULL) : (OSStatus)paramErr_;
    if (string) CFRelease(string);
    R32(c, (uint32_t)s);
}

/* Current macOS gives a voice's name and comment in UTF-8; a program that reads Pascal strings expects Mac Roman. */
static void mac_roman_pascal(uint32_t address)
{
    uint8_t *text = g2h(address);
    CFStringRef string = CFStringCreateWithBytes(NULL, text + 1, text[0], kCFStringEncodingUTF8, false);
    if (!string) return;
    CFIndex used = 0;
    uint8_t out[255];
    CFStringGetBytes(string, CFRangeMake(0, CFStringGetLength(string)), kCFStringEncodingMacRoman, '?', false, out, text[0], &used);
    memcpy(text + 1, out, (size_t)used);
    text[0] = (uint8_t)used;
    CFRelease(string);
}

BRIDGE(b_GetVoiceDescription)
{
    uint32_t info = A(c, 1);
    int32_t length = (int32_t)A(c, 2);
    OSErr err = GetVoiceDescription(A(c, 0) ? (const VoiceSpec *)g2h(A(c, 0)) : NULL, info ? (VoiceDescription *)g2h(info) : NULL, length);
    if (err == noErr && info) {
        if (length >= (int32_t)offsetof(VoiceDescription, comment)) mac_roman_pascal(info + offsetof(VoiceDescription, name));
        if (length >= (int32_t)offsetof(VoiceDescription, gender)) mac_roman_pascal(info + offsetof(VoiceDescription, comment));
    }
    R32(c, (uint32_t)(int32_t)err);
}

static int count_busy(void)
{
    int n = 0;
    pthread_mutex_lock(&all_lock);
    for (struct speech *r = all; r; r = r->next) n += !r->dead && busy(r) && !r->paused;
    pthread_mutex_unlock(&all_lock);
    return n;
}

static int count_synthesizing(void)
{
    int n = 0;
    pthread_mutex_lock(&all_lock);
    for (struct speech *r = all; r; r = r->next) n += !r->dead && r->synthesizing;
    pthread_mutex_unlock(&all_lock);
    return n;
}

BRIDGE(b_SpeechBusy) { R32(c, (uint32_t)(int16_t)count_busy()); }

BRIDGE(b_SpeechBusySystemWide)
{
    int others = SpeechBusySystemWide() - count_synthesizing();
    R32(c, (uint32_t)(int16_t)((others > 0 ? others : 0) + count_busy()));
}

BRIDGE(b_StopSpeech)
{
    CHANNEL(0);
    if (!r->direct) stop_playing(r);
    R32(c, (uint32_t)StopSpeech(r->host));
}

BRIDGE(b_StopSpeechAt)
{
    CHANNEL(0);
    SInt32 where = (SInt32)A(c, 1);
    if (r->direct) {
        R32(c, (uint32_t)StopSpeechAt(r->host, where));
        return;
    }
    if (where == kImmediate) {
        stop_playing(r);
        R32(c, (uint32_t)StopSpeech(r->host));
        return;
    }
    if (where != kEndOfWord && where != kEndOfSentence) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    OSStatus s = StopSpeechAt(r->host, where);
    pthread_mutex_lock(&r->lock);
    if (r->active && !r->play_finished) r->stop_at = boundary(r, where);
    pthread_mutex_unlock(&r->lock);
    R32(c, (uint32_t)s);
}

BRIDGE(b_PauseSpeechAt)
{
    CHANNEL(0);
    SInt32 where = (SInt32)A(c, 1);
    if (where != kImmediate && where != kEndOfWord && where != kEndOfSentence) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    OSStatus s = PauseSpeechAt(r->host, where);
    if (!r->direct) {
        s = noErr;
        pthread_mutex_lock(&r->lock);
        if (where == kImmediate) r->paused = 1;
        else r->pause_at = boundary(r, where);
        pthread_mutex_unlock(&r->lock);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_ContinueSpeech)
{
    CHANNEL(0);
    OSStatus s = ContinueSpeech(r->host);
    if (!r->direct) s = noErr;
    pthread_mutex_lock(&r->lock);
    r->paused = 0;
    r->pause_at = NO_POINT;
    pthread_mutex_unlock(&r->lock);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SetSpeechRate)
{
    CHANNEL(0);
    R32(c, (uint32_t)SetSpeechRate(r->host, (Fixed)A(c, 1)));
}

BRIDGE(b_GetSpeechRate)
{
    CHANNEL(0);
    Fixed v = 0;
    OSStatus s = GetSpeechRate(r->host, &v);
    if (!s && A(c, 1)) gw32(A(c, 1), (uint32_t)v);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SetSpeechPitch)
{
    CHANNEL(0);
    R32(c, (uint32_t)SetSpeechPitch(r->host, (Fixed)A(c, 1)));
}

BRIDGE(b_GetSpeechPitch)
{
    CHANNEL(0);
    Fixed v = 0;
    OSStatus s = GetSpeechPitch(r->host, &v);
    if (!s && A(c, 1)) gw32(A(c, 1), (uint32_t)v);
    R32(c, (uint32_t)s);
}

BRIDGE(b_SpeechManagerVersion)
{
    NumVersion v = SpeechManagerVersion();
    uint32_t word;
    memcpy(&word, &v, 4);
    R32(c, word);
}

static uint32_t *callback_slot(struct speech *r, OSType selector)
{
    switch (selector) {
    case soTextDoneCallBack: return &r->text_done;
    case soSpeechDoneCallBack: return &r->speech_done;
    case soSyncCallBack: return &r->sync;
    case soErrorCallBack: return &r->error;
    case soPhonemeCallBack: return &r->phoneme;
    case soWordCallBack: return &r->word;
    }
    return NULL;
}

static void put_status(struct speech *r, uint32_t out)
{
    SpeechStatusInfo s;
    memset(&s, 0, sizeof(s));
    GetSpeechInfo(r->host, soStatus, &s);
    pthread_mutex_lock(&r->lock);
    if (!r->direct) {
        s.outputPaused = (Boolean)(r->paused && busy(r));
        s.outputBusy = (Boolean)(busy(r) && !r->paused);
        uint64_t spoken = r->host_finished && r->frames ? (uint64_t)r->bytes * r->played / r->frames : 0;
        s.inputBytesLeft = busy(r) && spoken < r->bytes ? (long)(r->bytes - spoken) : 0;
    }
    if (!s.outputBusy) s.phonemeCode = -1;
    pthread_mutex_unlock(&r->lock);
    gw8(out, s.outputBusy);
    gw8(out + 1, s.outputPaused);
    gw32(out + 2, (uint32_t)s.inputBytesLeft);
    gw16(out + 6, (uint16_t)s.phonemeCode);
}

static OSStatus set_output(struct speech *r, CFTypeRef target, int ext)
{
    if (busy(r)) halt(r);
    CFNumberRef none = NULL;
    if (ext && !target) {
        long long zero = 0;
        none = CFNumberCreate(NULL, kCFNumberLongLongType, &zero);
    }
    OSStatus s = SetSpeechProperty(r->host, ext ? kSpeechOutputToExtAudioFileProperty : kSpeechOutputToFileURLProperty,
                                   none ? (CFTypeRef)none : target);
    if (none) CFRelease(none);
    if (s) return s;
    if (r->direct) CFRelease(r->direct);
    r->direct = target ? CFRetain(target) : NULL;
    r->direct_ext = ext;
    if (!target) r->direct_guest = 0;
    return noErr;
}

void *s32_extfile_host(uint32_t handle);

static CFNumberRef ext_target(uint32_t guest)
{
    void *host = guest ? s32_extfile_host(guest) : NULL;
    if (!host) return NULL;
    long long value = (long long)(intptr_t)host;
    return CFNumberCreate(NULL, kCFNumberLongLongType, &value);
}

BRIDGE(b_SetSpeechInfo)
{
    CHANNEL(0);
    OSType selector = A(c, 1);
    uint32_t info = A(c, 2);
    uint32_t *slot = callback_slot(r, selector);
    if (slot) {
        *slot = info;
        R32(c, 0);
        return;
    }
    OSStatus s;
    switch (selector) {
    case soRefCon:
        r->refcon = info;
        s = noErr;
        break;
    case soCurrentA5:
        s = noErr;
        break;
    case soOutputToFileWithCFURL:
        s = info ? set_output(r, audio_host_cf(info), 0) : (r->direct ? set_output(r, NULL, r->direct_ext) : noErr);
        if (!s) r->direct_guest = info;
        break;
    case soOutputToExtAudioFile: {
        if (!info) {
            s = r->direct ? set_output(r, NULL, r->direct_ext) : noErr;
            break;
        }
        CFNumberRef target = ext_target(info);
        s = target ? set_output(r, target, 1) : (OSStatus)paramErr_;
        if (target) CFRelease(target);
        if (!s) r->direct_guest = info;
        break;
    }
    case soOutputToAudioDevice:
        r->device = info;
        s = r->direct ? set_output(r, NULL, r->direct_ext) : noErr;
        break;
    case soReset:
        if (busy(r)) halt(r);
        s = SetSpeechInfo(r->host, soReset, NULL);
        install(r);
        break;
    case soInputMode:
    case soCharacterMode:
    case soNumberMode:
    case soRate:
    case soPitchBase:
    case soPitchMod:
    case soVolume:
    case soPhonemeOptions:
    case soCurrentVoice:
    case soCommandDelimiter:
    case soSynthExtension:
        s = SetSpeechInfo(r->host, selector, gp(info));
        if (!s && selector == soCurrentVoice) install(r);
        break;
    default:
        s = SetSpeechInfo(r->host, selector, gp(info));
        if (s == paramErr_) s = siUnknownInfoType_;
        break;
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_GetSpeechInfo)
{
    CHANNEL(0);
    OSType selector = A(c, 1);
    uint32_t out = A(c, 2);
    uint32_t *slot = callback_slot(r, selector);
    if (!out) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    if (slot || selector == soRefCon || selector == soCurrentVoice) {
        R32(c, (uint32_t)siUnknownInfoType_);
        return;
    }
    OSStatus s = noErr;
    switch (selector) {
    case soStatus:
        put_status(r, out);
        break;
    case soErrors: {
        SpeechErrorInfo e;
        memset(&e, 0, sizeof(e));
        if (GetSpeechInfo(r->host, soErrors, &e)) memset(&e, 0, sizeof(e));
        gw16(out, (uint16_t)e.count);
        gw16(out + 2, (uint16_t)e.oldest);
        gw32(out + 4, (uint32_t)e.oldPos);
        gw16(out + 8, (uint16_t)e.newest);
        gw32(out + 10, (uint32_t)e.newPos);
        break;
    }
    case soRecentSync:
        if (GetSpeechInfo(r->host, soRecentSync, gp(out))) gw32(out, 0);
        break;
    case soPhonemeSymbols: {
        Handle h = NULL;
        s = GetSpeechInfo(r->host, soPhonemeSymbols, &h);
        if (!s && h) {
            Size size = GetHandleSize(h);
            uint32_t guest = s32_handle_new((uint32_t)size, 0);
            if (guest) memcpy(g2h(gr32(guest)), *h, (size_t)size);
            DisposeHandle(h);
            gw32(out, guest);
            if (!guest) s = -108;
        }
        break;
    }
    case soOutputToFileWithCFURL:
    case soOutputToExtAudioFile:
        gw32(out, r->direct && r->direct_ext == (selector == soOutputToExtAudioFile) ? r->direct_guest : 0);
        break;
    case soOutputToAudioDevice:
        gw32(out, r->device);
        break;
    default:
        s = GetSpeechInfo(r->host, selector, gp(out));
        if (s == paramErr_) s = siUnknownInfoType_;
        break;
    }
    R32(c, (uint32_t)s);
}

static uint32_t *property_slot(struct speech *r, CFStringRef key)
{
    if (CFEqual(key, kSpeechTextDoneCallBack)) return &r->text_done;
    if (CFEqual(key, kSpeechSpeechDoneCallBack)) return &r->speech_done;
    if (CFEqual(key, kSpeechSyncCallBack)) return &r->sync;
    if (CFEqual(key, kSpeechPhonemeCallBack)) return &r->phoneme;
    if (CFEqual(key, kSpeechWordCFCallBack)) return &r->word_cf;
    if (CFEqual(key, kSpeechErrorCFCallBack)) return &r->error_cf;
    if (CFEqual(key, kSpeechRefConProperty)) return &r->refcon;
    return NULL;
}

static uint32_t number_value(CFTypeRef value)
{
    long long v = 0;
    if (value && CFGetTypeID(value) == CFNumberGetTypeID()) CFNumberGetValue(value, kCFNumberLongLongType, &v);
    return (uint32_t)v;
}

BRIDGE(b_SetSpeechProperty)
{
    CHANNEL(0);
    CFStringRef key = (CFStringRef)audio_host_cf(A(c, 1));
    CFTypeRef value = audio_host_cf(A(c, 2));
    if (!key) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    uint32_t *slot = property_slot(r, key);
    OSStatus s = noErr;
    if (slot) {
        *slot = number_value(value);
        if (CFEqual(key, kSpeechWordCFCallBack)) set_number(r->host, key, *slot ? (long long)(intptr_t)host_word_cf : 0);
        if (CFEqual(key, kSpeechErrorCFCallBack)) set_number(r->host, key, *slot ? (long long)(intptr_t)host_error_cf : 0);
    } else if (CFEqual(key, kSpeechOutputToFileURLProperty)) {
        s = value ? set_output(r, value, 0) : (r->direct ? set_output(r, NULL, r->direct_ext) : noErr);
    } else if (CFEqual(key, kSpeechOutputToExtAudioFileProperty)) {
        CFNumberRef target = value ? ext_target(number_value(value)) : NULL;
        if (value && !target) s = paramErr_;
        else s = target ? set_output(r, target, 1) : (r->direct ? set_output(r, NULL, r->direct_ext) : noErr);
        if (target) CFRelease(target);
    } else if (CFEqual(key, kSpeechOutputToAudioDeviceProperty)) {
        r->device = number_value(value);
        s = r->direct ? set_output(r, NULL, r->direct_ext) : noErr;
    } else if (CFEqual(key, kSpeechOutputToFileDescriptorProperty)) {
        s = paramErr_;
    } else if (CFEqual(key, kSpeechResetProperty)) {
        if (busy(r)) halt(r);
        s = SetSpeechProperty(r->host, key, value);
        install(r);
    } else {
        s = SetSpeechProperty(r->host, key, value);
        if (!s && CFEqual(key, kSpeechCurrentVoiceProperty)) install(r);
    }
    R32(c, (uint32_t)s);
}

BRIDGE(b_CopySpeechProperty)
{
    CHANNEL(0);
    CFStringRef key = (CFStringRef)audio_host_cf(A(c, 1));
    if (!key || !A(c, 2)) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    uint32_t *slot = property_slot(r, key);
    CFTypeRef value = NULL;
    OSStatus s = noErr;
    if (slot) {
        s = siUnknownInfoType_;
    } else if (CFEqual(key, kSpeechStatusProperty)) {
        CFDictionaryRef host = NULL;
        s = CopySpeechProperty(r->host, key, (CFTypeRef *)&host);
        if (!s && host) {
            CFMutableDictionaryRef copy = CFDictionaryCreateMutableCopy(NULL, 0, host);
            CFRelease(host);
            if (!r->direct && copy) {
                long long p = r->paused && busy(r), b = busy(r) && !p;
                CFNumberRef nb = CFNumberCreate(NULL, kCFNumberLongLongType, &b);
                CFNumberRef np = CFNumberCreate(NULL, kCFNumberLongLongType, &p);
                CFDictionarySetValue(copy, kSpeechStatusOutputBusy, nb);
                CFDictionarySetValue(copy, kSpeechStatusOutputPaused, np);
                CFRelease(nb);
                CFRelease(np);
            }
            value = copy;
        }
    } else if (CFEqual(key, kSpeechOutputToFileURLProperty)) {
        value = r->direct && !r->direct_ext ? CFRetain(r->direct) : NULL;
        if (!value) s = paramErr_;
    } else {
        s = CopySpeechProperty(r->host, key, &value);
    }
    gw32(A(c, 2), !s && value ? cf_give(value) : 0);
    R32(c, (uint32_t)s);
}

BRIDGE(b_UseSpeechDictionary)
{
    CHANNEL(0);
    R32(c, (uint32_t)UseSpeechDictionary(r->host, (CFDictionaryRef)audio_host_cf(A(c, 1))));
}

BRIDGE(b_CopyPhonemesFromText)
{
    CHANNEL(0);
    if (!A(c, 1) || !A(c, 2)) {
        R32(c, (uint32_t)paramErr_);
        return;
    }
    CFStringRef phonemes = NULL;
    OSStatus s = CopyPhonemesFromText(r->host, (CFStringRef)audio_host_cf(A(c, 1)), &phonemes);
    if (A(c, 2)) gw32(A(c, 2), !s && phonemes ? cf_give(phonemes) : 0);
    R32(c, (uint32_t)s);
}

#define SPEECH_CONSTANTS(X) X(kSpeechStatusProperty) X(kSpeechErrorsProperty) X(kSpeechInputModeProperty) \
    X(kSpeechCharacterModeProperty) X(kSpeechNumberModeProperty) X(kSpeechRateProperty) X(kSpeechPitchBaseProperty) \
    X(kSpeechPitchModProperty) X(kSpeechVolumeProperty) X(kSpeechSynthesizerInfoProperty) \
    X(kSpeechRecentSyncProperty) X(kSpeechPhonemeSymbolsProperty) X(kSpeechCurrentVoiceProperty) \
    X(kSpeechCommandDelimiterProperty) X(kSpeechResetProperty) X(kSpeechOutputToFileURLProperty) \
    X(kSpeechOutputToExtAudioFileProperty) X(kSpeechOutputToAudioDeviceProperty) X(kSpeechRefConProperty) \
    X(kSpeechTextDoneCallBack) X(kSpeechSpeechDoneCallBack) X(kSpeechSyncCallBack) X(kSpeechPhonemeCallBack) \
    X(kSpeechErrorCFCallBack) X(kSpeechWordCFCallBack) X(kSpeechPhonemeOptionsProperty) X(kSpeechModeText) \
    X(kSpeechModePhoneme) X(kSpeechModeNormal) X(kSpeechModeLiteral) X(kSpeechNoEndingProsody) \
    X(kSpeechNoSpeechInterrupt) X(kSpeechPreflightThenPause) X(kSpeechStatusOutputBusy) X(kSpeechStatusOutputPaused) \
    X(kSpeechStatusNumberOfCharactersLeft) X(kSpeechStatusPhonemeCode) X(kSpeechErrorCount) X(kSpeechErrorOldest) \
    X(kSpeechErrorOldestCharacterOffset) X(kSpeechErrorNewest) X(kSpeechErrorNewestCharacterOffset) \
    X(kSpeechSynthesizerInfoIdentifier) X(kSpeechSynthesizerInfoManufacturer) X(kSpeechSynthesizerInfoVersion) \
    X(kSpeechPhonemeInfoOpcode) X(kSpeechPhonemeInfoSymbol) X(kSpeechPhonemeInfoExample) \
    X(kSpeechPhonemeInfoHiliteStart) X(kSpeechPhonemeInfoHiliteEnd) X(kSpeechVoiceCreator) X(kSpeechVoiceID) \
    X(kSpeechCommandPrefix) X(kSpeechCommandSuffix) X(kSpeechDictionaryLocaleIdentifier) \
    X(kSpeechDictionaryModificationDate) X(kSpeechDictionaryPronunciations) X(kSpeechDictionaryAbbreviations) \
    X(kSpeechDictionaryEntrySpelling) X(kSpeechDictionaryEntryPhonemes) X(kSpeechErrorCallbackSpokenString) \
    X(kSpeechErrorCallbackCharacterOffset)

#define CONSTANT_INIT(name)                                                                                            \
    static void init_##name(uint32_t address)                                                                          \
    {                                                                                                                  \
        cf_make_immortal(name);                                                                                        \
        gw32(address, s32_cf_to_guest(name));                                                                          \
    }
SPEECH_CONSTANTS(CONSTANT_INIT)
#define CONSTANT_DATA(name) BDATA("_" #name, 4, init_##name),

static const struct bridge_def defs[] = {
    BFN("_NewSpeechChannel", b_NewSpeechChannel),
    BFN("_GetVoiceDescription", b_GetVoiceDescription),
    BFN("_DisposeSpeechChannel", b_DisposeSpeechChannel),
    BFN("_SpeakText", b_SpeakText),
    BFN("_SpeakBuffer", b_SpeakBuffer),
    BFN("_SpeakCFString", b_SpeakCFString),
    BFN("_SpeakString", b_SpeakString),
    BFN("_SpeechBusy", b_SpeechBusy),
    BFN("_SpeechBusySystemWide", b_SpeechBusySystemWide),
    BFN("_StopSpeech", b_StopSpeech),
    BFN("_StopSpeechAt", b_StopSpeechAt),
    BFN("_PauseSpeechAt", b_PauseSpeechAt),
    BFN("_ContinueSpeech", b_ContinueSpeech),
    BFN("_SetSpeechRate", b_SetSpeechRate),
    BFN("_GetSpeechRate", b_GetSpeechRate),
    BFN("_SetSpeechPitch", b_SetSpeechPitch),
    BFN("_GetSpeechPitch", b_GetSpeechPitch),
    BFN("_SpeechManagerVersion", b_SpeechManagerVersion),
    BFN("_SetSpeechInfo", b_SetSpeechInfo),
    BFN("_GetSpeechInfo", b_GetSpeechInfo),
    BFN("_SetSpeechProperty", b_SetSpeechProperty),
    BFN("_CopySpeechProperty", b_CopySpeechProperty),
    BFN("_UseSpeechDictionary", b_UseSpeechDictionary),
    BFN("_CopyPhonemesFromText", b_CopyPhonemesFromText),
    SPEECH_CONSTANTS(CONSTANT_DATA)
};

void bridge_speech_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
