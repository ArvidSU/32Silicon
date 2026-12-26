#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

typedef uint32_t DWORD;
typedef uint64_t QWORD;
typedef int BOOL;
typedef DWORD STREAMPROC(DWORD handle, void *buffer, DWORD length, void *user);

static DWORD (*BASS_GetVersion)(void);
static int (*BASS_ErrorGetCode)(void);
static BOOL (*BASS_Init)(int device, DWORD freq, DWORD flags, void *win, void *clsid);
static BOOL (*BASS_Free)(void);
static DWORD (*BASS_SampleCreate)(DWORD length, DWORD freq, DWORD chans, DWORD max, DWORD flags);
static BOOL (*BASS_SampleSetData)(DWORD handle, const void *buffer);
static DWORD (*BASS_SampleGetChannel)(DWORD handle, BOOL onlynew);
static BOOL (*BASS_SampleFree)(DWORD handle);
static BOOL (*BASS_ChannelPlay)(DWORD handle, BOOL restart);
static DWORD (*BASS_ChannelIsActive)(DWORD handle);
static QWORD (*BASS_ChannelGetPosition)(DWORD handle, DWORD mode);
static DWORD (*BASS_StreamCreate)(DWORD freq, DWORD chans, DWORD flags, STREAMPROC *proc, void *user);

enum { RATE = 44100, BASS_ACTIVE_STOPPED = 0, BASS_POS_BYTE = 0 };

static int16_t samples[RATE * 2];
static double stream_phase;
static volatile unsigned stream_calls;
static volatile unsigned stream_bad;

static DWORD tone(DWORD handle, void *buffer, DWORD length, void *user)
{
    if (user != (void *)0xba55) {
        ++stream_bad;
        return 0;
    }
    int16_t *out = buffer;
    for (DWORD i = 0; i < length / 4; ++i) {
        int16_t v = (int16_t)lrint(0.3 * 32767 * sin(stream_phase));
        out[2 * i] = v;
        out[2 * i + 1] = (int16_t)-v;
        stream_phase = fmod(stream_phase + 2 * M_PI * 700 / RATE, 2 * M_PI);
    }
    ++stream_calls;
    return length;
}

#define LOAD(name) (*(void **)&name = dlsym(lib, #name))

int main(void)
{
    if (!audio_check_muted()) return 1;
    void *lib = dlopen("../games/Peggle.app/Contents/MacOS/libbass.dylib", RTLD_NOW);
    printf("dlopen game libbass: %s\n", lib ? "yes" : "no");
    if (!lib) return 1;
    int found = LOAD(BASS_GetVersion) && LOAD(BASS_ErrorGetCode) && LOAD(BASS_Init) && LOAD(BASS_Free) &&
                LOAD(BASS_SampleCreate) && LOAD(BASS_SampleSetData) && LOAD(BASS_SampleGetChannel) &&
                LOAD(BASS_SampleFree) && LOAD(BASS_ChannelPlay) && LOAD(BASS_ChannelIsActive) &&
                LOAD(BASS_ChannelGetPosition) && LOAD(BASS_StreamCreate);
    printf("symbols: %s\n", found ? "all" : "missing");
    if (!found) return 1;
    DWORD version = BASS_GetVersion();
    printf("bass version: %u.%u\n", version >> 24, (version >> 16) & 0xff);
    BOOL ok = BASS_Init(-1, RATE, 0, NULL, NULL);
    printf("BASS_Init: %s (error %d)\n", ok ? "ok" : "failed", ok ? 0 : BASS_ErrorGetCode());
    if (!ok) return 1;

    for (int i = 0; i < RATE; ++i) {
        int16_t v = (int16_t)lrint(0.4 * 32767 * sin(2 * M_PI * 520 * i / RATE));
        samples[2 * i] = v;
        samples[2 * i + 1] = (int16_t)-v;
    }
    DWORD sample = BASS_SampleCreate(sizeof(samples), RATE, 2, 1, 0);
    printf("sample create: %s\n", sample ? "ok" : "failed");
    printf("sample set data: %s\n", BASS_SampleSetData(sample, samples) ? "ok" : "failed");
    DWORD channel = BASS_SampleGetChannel(sample, 0);
    printf("sample channel: %s\n", channel ? "ok" : "failed");
    printf("play: %s\n", BASS_ChannelPlay(channel, 0) ? "ok" : "failed");
    int k = 0;
    while (k++ < 300 && BASS_ChannelIsActive(channel) != BASS_ACTIVE_STOPPED) usleep(10000);
    printf("sample played to the end: %s\n", BASS_ChannelIsActive(channel) == BASS_ACTIVE_STOPPED ? "yes" : "no");
    BASS_SampleFree(sample);
    printf("BASS_Free: %s\n", BASS_Free() ? "ok" : "failed");
    ok = BASS_Init(-1, RATE, 0, NULL, NULL);
    printf("BASS_Init again: %s\n", ok ? "ok" : "failed");

    DWORD stream = BASS_StreamCreate(RATE, 2, 0, tone, (void *)0xba55);
    printf("stream create: %s\n", stream ? "ok" : "failed");
    printf("stream play: %s\n", BASS_ChannelPlay(stream, 0) ? "ok" : "failed");
    for (k = 0; k < 300 && BASS_ChannelGetPosition(stream, BASS_POS_BYTE) < RATE * 2; ++k) usleep(10000);
    printf("stream proc fed half a second: %s, bad calls %u\n",
           BASS_ChannelGetPosition(stream, BASS_POS_BYTE) >= RATE * 2 && stream_calls ? "yes" : "no", stream_bad);
    printf("BASS_Free: %s\n", BASS_Free() ? "ok" : "failed");

    audio_check_capture_tap(1, 520, 0.4, 1);
    audio_check_capture_tap(2, 700, 0.3, 1);
    return 0;
}
