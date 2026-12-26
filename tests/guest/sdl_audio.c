#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

typedef struct {
    int freq;
    uint16_t format;
    uint8_t channels;
    uint8_t silence;
    uint16_t samples;
    uint16_t padding;
    uint32_t size;
    void (*callback)(void *user, uint8_t *stream, int length);
    void *userdata;
} SDL_AudioSpec;

enum { SDL_INIT_AUDIO = 0x10, AUDIO_S16SYS = 0x8010 };

static volatile int calls;
static volatile int bad;
static double phase;

static void fill(void *user, uint8_t *stream, int length)
{
    if (user != (void *)0x5d1 || length != 1024 * 4) ++bad;
    int16_t *samples = (int16_t *)stream;
    for (int i = 0; i < length / 4; ++i) {
        int16_t v = (int16_t)lrint(0.25 * 32767 * sin(phase));
        samples[2 * i] = v;
        samples[2 * i + 1] = (int16_t)-v;
        phase = fmod(phase + 2 * M_PI * 480 / 44100, 2 * M_PI);
    }
    ++calls;
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    void *lib = dlopen("../games/FeedingFrenzy.app/Contents/MacOS/SDL.dylib", RTLD_NOW);
    printf("dlopen game SDL: %s\n", lib ? "yes" : "no");
    if (!lib) return 1;
    int (*init)(uint32_t) = dlsym(lib, "SDL_Init");
    int (*open_audio)(SDL_AudioSpec *, SDL_AudioSpec *) = dlsym(lib, "SDL_OpenAudio");
    void (*pause_audio)(int) = dlsym(lib, "SDL_PauseAudio");
    void (*close_audio)(void) = dlsym(lib, "SDL_CloseAudio");
    void (*quit)(void) = dlsym(lib, "SDL_Quit");
    const char *(*error)(void) = dlsym(lib, "SDL_GetError");
    printf("symbols: %s\n", init && open_audio && pause_audio && close_audio && quit && error ? "all" : "missing");
    printf("SDL_Init(audio): %d\n", init(SDL_INIT_AUDIO));
    SDL_AudioSpec want = {44100, AUDIO_S16SYS, 2, 0, 1024, 0, 0, fill, (void *)0x5d1}, have;
    memset(&have, 0, sizeof(have));
    int s = open_audio(&want, &have);
    printf("SDL_OpenAudio: %d %s, %d Hz, %d channels, %d samples\n", s, s ? error() : "ok", have.freq, have.channels,
           have.samples);
    if (s) return 1;
    pause_audio(0);
    for (int k = 0; k < 300 && calls < 22; ++k) usleep(10000);
    pause_audio(1);
    close_audio();
    printf("callbacks kept coming: %s, bad calls %d\n", calls >= 22 ? "yes" : "no", bad);
    quit();
    audio_check_capture_tap(1, 480, 0.25, 1);
    return 0;
}
