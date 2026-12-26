#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

enum {
    AL_BUFFER = 0x1009, AL_SOURCE_STATE = 0x1010, AL_PLAYING = 0x1012, AL_STOPPED = 0x1014,
    AL_FORMAT_STEREO16 = 0x1103, AL_VENDOR = 0xB001, RATE = 44100,
};

static void *(*alcOpenDevice)(const char *name);
static void *(*alcCreateContext)(void *device, const int *attributes);
static char (*alcMakeContextCurrent)(void *context);
static void (*alcDestroyContext)(void *context);
static char (*alcCloseDevice)(void *device);
static int (*alGetError)(void);
static const char *(*alGetString)(int name);
static void (*alGenBuffers)(int n, unsigned *buffers);
static void (*alBufferData)(unsigned buffer, int format, const void *data, int size, int rate);
static void (*alGenSources)(int n, unsigned *sources);
static void (*alSourcei)(unsigned source, int param, int value);
static void (*alSourcePlay)(unsigned source);
static void (*alGetSourcei)(unsigned source, int param, int *value);
static void (*alDeleteSources)(int n, const unsigned *sources);
static void (*alDeleteBuffers)(int n, const unsigned *buffers);

static int16_t samples[RATE * 2];

#define LOAD(name) (*(void **)&name = dlsym(lib, #name))

int main(void)
{
    if (!audio_check_muted()) return 1;
    void *lib = dlopen("../games/FeedingFrenzy.app/Contents/MacOS/openal.dylib", RTLD_NOW);
    printf("dlopen game openal: %s\n", lib ? "yes" : "no");
    if (!lib) return 1;
    int found = LOAD(alcOpenDevice) && LOAD(alcCreateContext) && LOAD(alcMakeContextCurrent) &&
                LOAD(alcDestroyContext) && LOAD(alcCloseDevice) && LOAD(alGetError) && LOAD(alGetString) &&
                LOAD(alGenBuffers) && LOAD(alBufferData) && LOAD(alGenSources) && LOAD(alSourcei) &&
                LOAD(alSourcePlay) && LOAD(alGetSourcei) && LOAD(alDeleteSources) && LOAD(alDeleteBuffers);
    printf("symbols: %s\n", found ? "all" : "missing");
    if (!found) return 1;
    void *device = alcOpenDevice(NULL);
    printf("open device: %s\n", device ? "ok" : "failed");
    if (!device) return 1;
    void *context = alcCreateContext(device, NULL);
    printf("create context: %s\n", context ? "ok" : "failed");
    printf("make current: %s\n", alcMakeContextCurrent(context) ? "ok" : "failed");
    const char *vendor = alGetString(AL_VENDOR);
    printf("vendor: %s\n", vendor ? vendor : "(none)");
    for (int i = 0; i < RATE; ++i) {
        int16_t v = (int16_t)lrint(0.35 * 32767 * sin(2 * M_PI * 600 * i / RATE));
        samples[2 * i] = v;
        samples[2 * i + 1] = v;
    }
    unsigned buffer = 0, source = 0;
    alGenBuffers(1, &buffer);
    alBufferData(buffer, AL_FORMAT_STEREO16, samples, sizeof(samples), RATE);
    alGenSources(1, &source);
    alSourcei(source, AL_BUFFER, (int)buffer);
    printf("buffer and source: %s\n", buffer && source && alGetError() == 0 ? "ok" : "failed");
    alSourcePlay(source);
    int state = 0;
    alGetSourcei(source, AL_SOURCE_STATE, &state);
    printf("playing: %s\n", state == AL_PLAYING ? "yes" : "no");
    for (int k = 0; k < 300 && state == AL_PLAYING; ++k) {
        usleep(10000);
        alGetSourcei(source, AL_SOURCE_STATE, &state);
    }
    printf("played to the end: %s\n", state == AL_STOPPED ? "yes" : "no");
    alDeleteSources(1, &source);
    alDeleteBuffers(1, &buffer);
    alcMakeContextCurrent(NULL);
    alcDestroyContext(context);
    alcCloseDevice(device);
    printf("closed: %s\n", alGetError() == 0 ? "ok" : "error");
    audio_check_capture_tap(1, 600, -1, 0);
    return 0;
}
