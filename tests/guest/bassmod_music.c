#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

typedef uint32_t DWORD;
typedef int BOOL;

static DWORD (*BASSMOD_GetVersion)(void);
static BOOL (*BASSMOD_Init)(int device, DWORD freq, DWORD flags);
static int (*BASSMOD_ErrorGetCode)(void);
static BOOL (*BASSMOD_MusicLoad)(BOOL mem, void *file, DWORD offset, DWORD length, DWORD flags);
static BOOL (*BASSMOD_MusicPlay)(void);
static DWORD (*BASSMOD_MusicIsActive)(void);
static DWORD (*BASSMOD_MusicGetPosition)(void);
static const char *(*BASSMOD_MusicGetName)(void);
static BOOL (*BASSMOD_SetVolume)(DWORD volume);
static int (*BASSMOD_GetVolume)(void);
static BOOL (*BASSMOD_MusicStop)(void);
static void (*BASSMOD_MusicFree)(void);
static void (*BASSMOD_Free)(void);

enum { SAMPLE_WORDS = 16, PATTERN = 1084, SAMPLE = PATTERN + 1024 };

static unsigned char module[SAMPLE + SAMPLE_WORDS * 2];

static void put16be(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}

static void build_module(void)
{
    memcpy(module, "32silicon test", 14);
    unsigned char *s1 = module + 20;
    memcpy(s1, "sine", 4);
    put16be(s1 + 22, SAMPLE_WORDS);
    s1[24] = 0;
    s1[25] = 64;
    put16be(s1 + 26, 0);
    put16be(s1 + 28, SAMPLE_WORDS);
    module[950] = 1;
    module[951] = 127;
    module[952] = 0;
    memcpy(module + 1080, "M.K.", 4);
    unsigned period = 428;
    unsigned char *note = module + PATTERN;
    note[0] = (unsigned char)(0x00 | (period >> 8));
    note[1] = (unsigned char)period;
    note[2] = 0x10;
    note[3] = 0;
    for (int i = 0; i < SAMPLE_WORDS * 2; ++i) module[SAMPLE + i] = (unsigned char)(signed char)lrint(100 * sin(2 * M_PI * i / 32));
}

#define LOAD(name) (*(void **)&name = dlsym(lib, #name))

int main(void)
{
    if (!audio_check_muted()) return 1;
    void *lib = dlopen("../games/Bejeweled2.app/Contents/MacOS/libbassmod.dylib", RTLD_NOW);
    printf("dlopen game libbassmod: %s\n", lib ? "yes" : "no");
    if (!lib) return 1;
    int found = LOAD(BASSMOD_GetVersion) && LOAD(BASSMOD_Init) && LOAD(BASSMOD_ErrorGetCode) &&
                LOAD(BASSMOD_MusicLoad) && LOAD(BASSMOD_MusicPlay) && LOAD(BASSMOD_MusicIsActive) &&
                LOAD(BASSMOD_MusicGetPosition) && LOAD(BASSMOD_MusicGetName) && LOAD(BASSMOD_SetVolume) &&
                LOAD(BASSMOD_GetVolume) && LOAD(BASSMOD_MusicStop) && LOAD(BASSMOD_MusicFree) && LOAD(BASSMOD_Free);
    printf("symbols: %s\n", found ? "all" : "missing");
    if (!found) return 1;
    DWORD version = BASSMOD_GetVersion();
    printf("bassmod version: %u.%u\n", version & 0xffff, version >> 16);
    BOOL ok = BASSMOD_Init(-1, 44100, 0);
    printf("BASSMOD_Init: %s (error %d)\n", ok ? "ok" : "failed", ok ? 0 : BASSMOD_ErrorGetCode());
    if (!ok) return 1;
    printf("set volume: %s, volume %d\n", BASSMOD_SetVolume(100) ? "ok" : "failed", BASSMOD_GetVolume());
    build_module();
    ok = BASSMOD_MusicLoad(1, module, 0, sizeof(module), 0);
    printf("music load: %s (error %d)\n", ok ? "ok" : "failed", ok ? 0 : BASSMOD_ErrorGetCode());
    const char *name = BASSMOD_MusicGetName();
    printf("music name: %s\n", name ? name : "(none)");
    printf("music play: %s\n", BASSMOD_MusicPlay() ? "ok" : "failed");
    usleep(700000);
    printf("music active: %s, at order 0: %s\n", BASSMOD_MusicIsActive() ? "yes" : "no",
           (BASSMOD_MusicGetPosition() & 0xffff) == 0 ? "yes" : "no");
    printf("music stop: %s\n", BASSMOD_MusicStop() ? "ok" : "failed");
    BASSMOD_MusicFree();
    BASSMOD_Free();
    printf("BASSMOD_Free: done\n");
    audio_check_capture_tap(1, 7093789.2 / (428 * 2) / 32, -1, 0);
    return 0;
}
