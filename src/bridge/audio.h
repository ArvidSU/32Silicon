#ifndef S32_AUDIO_H
#define S32_AUDIO_H

#include "bridge.h"

#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreMIDI/CoreMIDI.h>
#include <pthread.h>

struct __attribute__((packed, aligned(4))) g_audio_buffer {
    uint32_t channels;
    uint32_t size;
    uint32_t data;
};
_Static_assert(sizeof(struct g_audio_buffer) == 12, "i386 AudioBuffer");

struct __attribute__((packed, aligned(4))) g_callback_struct {
    uint32_t proc;
    uint32_t refcon;
};

_Static_assert(sizeof(AudioTimeStamp) == 64, "AudioTimeStamp");
_Static_assert(sizeof(AudioStreamBasicDescription) == 40, "AudioStreamBasicDescription");
_Static_assert(sizeof(AudioValueRange) == 16, "AudioValueRange");
_Static_assert(sizeof(AudioStreamRangedDescription) == 56, "AudioStreamRangedDescription");
_Static_assert(sizeof(AudioComponentDescription) == 20, "ComponentDescription");
_Static_assert(sizeof(AudioObjectPropertyAddress) == 12, "AudioObjectPropertyAddress");

enum {
    AUDIO_MAX_BUFFERS = 64,
    G_ABL_HEADER = 4,
    G_TIMESTAMP_SIZE = 64,
};

static inline uint32_t g_abl_size(uint32_t buffers)
{
    return G_ABL_HEADER + buffers * 12;
}

/* A guest AudioBufferList with guest-owned data buffers that mirrors a host one. */
struct gabl {
    uint32_t list;
    uint32_t capacity;
    uint32_t count;
    uint32_t data[AUDIO_MAX_BUFFERS];
    uint32_t data_capacity[AUDIO_MAX_BUFFERS];
    uint32_t sent_data[AUDIO_MAX_BUFFERS];
    uint32_t sent_size[AUDIO_MAX_BUFFERS];
};

void gabl_free(struct gabl *g);
uint32_t gabl_from_host(struct gabl *g, const AudioBufferList *host, int copy);
void gabl_to_host(struct gabl *g, AudioBufferList *host);

/* A host AudioBufferList that points into a guest one's buffers. */
struct habl {
    AudioBufferList *list;
    uint8_t storage[sizeof(AudioBufferList) + 8 * sizeof(AudioBuffer)] __attribute__((aligned(16)));
    void *heap;
};

AudioBufferList *habl_from_guest(struct habl *h, uint32_t guest_list);
void habl_to_guest(struct habl *h, uint32_t guest_list, struct gabl *scratch);
void habl_free(struct habl *h);

/* Everything that reaches an output device passes through a tap: capture, mute, measurement. */
struct audio_tap;

struct audio_tap *audio_tap_new(const char *kind);
void audio_tap_set_format(struct audio_tap *tap, const AudioStreamBasicDescription *format);
void audio_tap_process(struct audio_tap *tap, AudioBufferList *list, UInt32 frames);
int audio_tap_wanted(void);
void audio_tap_flush(struct audio_tap *tap);
int audio_tap_frames_seen(const struct audio_tap *tap);

int audio_trace(void);
void audio_log(const char *format, ...) __attribute__((format(printf, 1, 2)));
const char *audio_fourcc(uint32_t value, char text[16]);

uint32_t audio_guest_cf(CFTypeRef object);
CFTypeRef audio_host_cf(uint32_t value);

uint64_t audio_guest_call(uint32_t function, const uint32_t *args, unsigned count);
void *s32_dispatch_queue_host(uint32_t guest);
uint32_t s32_block_copy(uint32_t block);
void s32_block_release(uint32_t block);

int s32_au_kind(uint32_t handle);
uint32_t s32_au_find_next(uint32_t previous, uint32_t description);
uint32_t s32_au_count(uint32_t description);
int32_t s32_au_info(uint32_t component, uint32_t cd, uint32_t name_handle, uint32_t info_handle);
int32_t s32_au_open(uint32_t component, uint32_t *instance);
int32_t s32_au_close(uint32_t instance);
uint32_t s32_au_version(uint32_t handle);
uint32_t s32_au_instance_component(uint32_t instance);
AudioComponentInstance s32_au_unit_host(uint32_t handle);
uint32_t s32_au_handle_for_host(AudioComponentInstance host);
AUGraph s32_au_graph_host(uint32_t handle);
AudioFileID s32_audio_file_host(uint32_t handle);

int audio_player_property(AudioUnitPropertyID id);
uint32_t audio_player_size(AudioUnitPropertyID id, UInt32 host_size);
OSStatus audio_player_set(AudioUnit unit, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element,
                          uint32_t data, uint32_t size);
void audio_player_forget(AudioUnit unit);

void bridge_audio_hal_register(void);
void bridge_audio_unit_register(void);
void bridge_audio_toolbox_register(void);
void bridge_sound_register(void);
void bridge_audio_codec_register(void);
void bridge_audio_misc_register(void);
void bridge_au_listener_register(void);
void bridge_audio_queue_register(void);
void bridge_midi_register(void);
void bridge_speech_register(void);
void bridge_audio_register(void);

struct audio_output {
    AudioComponentInstance unit;
    struct audio_tap *tap;
};

OSStatus audio_output_open(struct audio_output *o, const AudioStreamBasicDescription *format, AURenderCallback render,
                           void *refcon, const char *kind);
OSStatus audio_output_set_format(struct audio_output *o, const AudioStreamBasicDescription *format);
OSStatus audio_output_start(struct audio_output *o);
OSStatus audio_output_stop(struct audio_output *o);
void audio_output_close(struct audio_output *o);

OSStatus s32_midi_client(CFStringRef name, MIDINotifyProc proc, void *user, MIDIClientRef *out);

#endif
