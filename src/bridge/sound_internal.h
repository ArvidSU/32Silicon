#ifndef S32_SOUND_INTERNAL_H
#define S32_SOUND_INTERNAL_H

#include "audio.h"

#define SND_FOURCC(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

enum {
    snd_noErr = 0,
    snd_unimpErr = -4,
    snd_fnOpnErr = -38,
    snd_paramErr = -50,
    snd_memFullErr = -108,
    snd_nilHandleErr = -109,
    snd_permErr = -54,
    snd_abortErr = -27,
    snd_userCanceledErr = -128,
    snd_resNotFound = -192,
    snd_resProblem = -204,
    snd_badChannel = -205,
    snd_badFormat = -206,
    snd_badFileFormat = -208,
    snd_notEnoughHardwareErr = -201,
    siNoSoundInHardware_ = -220,
    siBadSoundInDevice_ = -221,
    siNoBufferSpecified_ = -222,
    siInvalidCompression_ = -223,
    siInvalidSampleRate_ = -225,
    siInvalidSampleSize_ = -226,
    siDeviceBusyErr_ = -227,
    siBadDeviceName_ = -228,
    siBadRefNum_ = -229,
    siUnknownInfoType_ = -231,
    siUnknownQuality_ = -232,
    snd_badComponentInstance = (int32_t)0x80008001,
};

struct snd_cinfo {
    uint32_t format;
    int16_t id;
    uint16_t samples_per_packet;
    uint16_t bytes_per_packet;
    uint16_t bytes_per_sample;
};

int snd_compression(int16_t id, uint32_t format, int16_t bits, struct snd_cinfo *out);
int snd_is_compressed(uint32_t format);
void snd_x80_words(uint32_t rate, uint16_t words[5]);
uint32_t snd_x80_fixed(const uint16_t words[5]);
int16_t snd_header_offset(uint32_t data, uint32_t size, uint32_t *offset);

struct snd_mace {
    int gain, level, factor, last, before;
};

struct snd_decoder {
    uint32_t format;
    struct snd_mace mace[2];
};

static inline int snd_is_mace(uint32_t format)
{
    return format == SND_FOURCC('M', 'A', 'C', '3') || format == SND_FOURCC('M', 'A', 'C', '6');
}

void snd_mace_decode(struct snd_mace state[2], uint32_t format, uint32_t channels, const uint8_t *in, uint32_t packets,
                     int8_t *out);
int16_t *snd_decode(struct snd_decoder *state, uint32_t format, uint32_t channels, double rate, const uint8_t *bytes,
                    uint32_t packets, uint32_t *frames);

int snd_is_wave_adpcm(uint32_t format);
int16_t *snd_decode_blocks(uint32_t format, uint32_t channels, double rate, const uint8_t *bytes, uint32_t blocks,
                           uint32_t block_bytes, uint32_t block_frames, uint32_t *frames);

int snd_is_mp3(uint32_t format);
struct snd_mp3 {
    AudioConverterRef converter;
    AudioStreamBasicDescription in;
    uint8_t *bytes;
    uint32_t size, room;
};
int16_t *snd_mp3_decode(struct snd_mp3 *state, uint32_t channels, const uint8_t *bytes, uint32_t size, uint32_t *frames);
void snd_mp3_reset(struct snd_mp3 *state);

struct ref;
int snd_input_name(char *utf8, size_t size);
struct ref *snd_input_open(double *rate);
void snd_input_start(struct ref *r);
void snd_input_stop(struct ref *r);
void snd_input_read(struct ref *r, double position, double step, uint32_t frames, uint32_t channels, float *out);
void snd_input_close(struct ref *r);

float *snd_load_file(const char *path, uint32_t *frames, uint32_t *channels, double *rate, uint32_t *bits);

void bridge_sound_headers_register(void);
void bridge_sound_system_register(void);
void bridge_sound_converter_register(void);
void bridge_sound_input_register(void);
void bridge_openal_register(void);
void bridge_alut_register(void);
void bridge_music_register(void);

#endif
