/* The five functions of the old OpenAL Utility Toolkit that OpenAL.framework exports without a header. On the Mac they
   have no loop argument. */
#include "audio.h"
#include "sound_internal.h"

#include <AudioToolbox/AudioToolbox.h>
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

int s32_al_make_current(ALCcontext *context);
void s32_al_forget_context(ALCcontext *context);

enum { FORMAT_MONO_FLOAT = 0x10010, FORMAT_STEREO_FLOAT = 0x10011, SPARE = 31, WAVE_PCM = 1 };

BRIDGE(b_alutInit)
{
    ALCdevice *device = alcOpenDevice(NULL);
    ALCcontext *context = device ? alcCreateContext(device, NULL) : NULL;
    if (context) s32_al_make_current(context);
    else if (device) alcCloseDevice(device);
}

BRIDGE(b_alutExit)
{
    ALCcontext *context = alcGetCurrentContext();
    if (!context) return;
    ALCdevice *device = alcGetContextsDevice(context);
    s32_al_make_current(NULL);
    s32_al_forget_context(context);
    alcDestroyContext(context);
    if (device) alcCloseDevice(device);
}

static uint32_t word_at(uint32_t address, int swapped)
{
    return swapped ? __builtin_bswap32(gr32(address)) : gr32(address);
}

static uint32_t half_at(uint32_t address, int swapped)
{
    return swapped ? __builtin_bswap16(gr16(address)) : gr16(address);
}

static void put(uint32_t address, uint32_t value)
{
    if (address) gw32(address, value);
}

/* Apple's reads the numbers as a PowerPC does, so programs for Intel Macs turn the file around before they pass it. */
BRIDGE(b_alutLoadWAVMemory)
{
    uint32_t memory = A(c, 0), data = 0, size = 0, rate = 22050, bits = 16, tag = 0;
    ALenum format = AL_FORMAT_MONO16;
    if (memory && gmem_is_mapped(memory, 20)) {
        int swapped = word_at(memory + 16, 1) < word_at(memory + 16, 0);
        uint32_t left = word_at(memory + 4, swapped), at = memory + 12;
        left = left > 4 ? left - 4 : 0;
        while (left >= 8 && gmem_is_mapped(at, 8)) {
            char name[4];
            memcpy(name, g2h(at), 4);
            uint32_t length = word_at(at + 4, swapped);
            at += 8;
            left -= 8;
            if (length > left) length = left;
            if (!memcmp(name, "fmt ", 4) && length >= 16 && gmem_is_mapped(at, 16)) {
                tag = half_at(at, swapped);
                rate = word_at(at + 4, swapped);
                bits = half_at(at + 14, swapped);
                int mono = half_at(at + 2, swapped) == 1;
                if (tag == WAVE_PCM)
                    format = mono ? (bits == 8 ? AL_FORMAT_MONO8 : AL_FORMAT_MONO16) : (bits == 8 ? AL_FORMAT_STEREO8 : AL_FORMAT_STEREO16);
            } else if (!memcmp(name, "data", 4) && tag == WAVE_PCM && !data && (!length || gmem_is_mapped(at, length))) {
                data = gcalloc(1, (size_t)length + SPARE);
                size = data ? length : 0;
                memcpy(g2h(data), g2h(at), size);
                for (uint32_t k = 0; swapped && bits == 16 && k + 1 < size; k += 2) gw16(data + k, half_at(data + k, 1));
            }
            uint32_t step = length + (length & 1);
            if (step > left) step = left;
            at += step;
            left -= step;
        }
        if (tag && tag != WAVE_PCM) rate = 22050;
    }
    put(A(c, 1), (uint32_t)format);
    put(A(c, 2), data);
    put(A(c, 3), size);
    put(A(c, 4), rate);
}

static ALenum playable(const AudioStreamBasicDescription *d)
{
    int mono = d->mChannelsPerFrame == 1;
    if (d->mFormatID != kAudioFormatLinearPCM || !d->mChannelsPerFrame || d->mChannelsPerFrame > 2) return 0;
    if (d->mFormatFlags & kAudioFormatFlagIsFloat)
        return d->mBitsPerChannel != 32 ? 0 : mono ? FORMAT_MONO_FLOAT : FORMAT_STEREO_FLOAT;
    if (d->mBitsPerChannel == 8) return mono ? AL_FORMAT_MONO8 : AL_FORMAT_STEREO8;
    if (d->mBitsPerChannel == 16) return mono ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
    return 0;
}

BRIDGE(b_alutLoadWAVFile)
{
    put(A(c, 2), 0);
    if (!A(c, 0)) return;
    const char *path = s32_system_file(AS(c, 0));
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    AudioFileID file = NULL;
    OSStatus status = url ? AudioFileOpenURL(url, kAudioFileReadPermission, 0, &file) : kAudioFileUnspecifiedError;
    if (url) CFRelease(url);
    if (status || !file) return;
    AudioStreamBasicDescription d = {0};
    UInt64 bytes = 0;
    UInt32 size = sizeof(d);
    status = AudioFileGetProperty(file, kAudioFilePropertyDataFormat, &size, &d);
    size = sizeof(bytes);
    if (!status) status = AudioFileGetProperty(file, kAudioFilePropertyAudioDataByteCount, &size, &bytes);
    ALenum format = status ? 0 : playable(&d);
    put(A(c, 1), (uint32_t)format);
    uint32_t data = format && bytes < 0x7fffffff ? gcalloc(1, (size_t)bytes + SPARE) : 0;
    if (data) {
        UInt32 length = (UInt32)bytes;
        if (length) AudioFileReadBytes(file, false, 0, &length, g2h(data));
        put(A(c, 2), data);
        put(A(c, 3), length);
        put(A(c, 4), (uint32_t)d.mSampleRate);
    }
    AudioFileClose(file);
}

BRIDGE(b_alutUnloadWAV)
{
    if (A(c, 1)) gfree(A(c, 1));
}

static const struct bridge_def defs[] = {
    BFN("_alutInit", b_alutInit),
    BFN("_alutExit", b_alutExit),
    BFN("_alutLoadWAVMemory", b_alutLoadWAVMemory),
    BFN("_alutLoadWAVFile", b_alutLoadWAVFile),
    BFN("_alutUnloadWAV", b_alutUnloadWAV),
};

void bridge_alut_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
