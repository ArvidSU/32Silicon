// sdk: 10.6
// The OpenAL Utility Toolkit that OpenAL.framework exports without a header: sounds from files and from memory, whose
// numbers it reads as a PowerPC does, and as they are in the file.
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void alutInit(int *argc, char **argv);
void alutExit(void);
void alutLoadWAVFile(ALbyte *file, ALenum *format, ALvoid **data, ALsizei *size, ALsizei *rate);
void alutLoadWAVMemory(ALbyte *memory, ALenum *format, ALvoid **data, ALsizei *size, ALsizei *rate);
void alutUnloadWAV(ALenum format, ALvoid *data, ALsizei size, ALsizei rate);

static unsigned char wave[1024];
static int length, turned;

static void p32(unsigned v) { if (turned) v = __builtin_bswap32(v); memcpy(wave + length, &v, 4); length += 4; }
static void p16(unsigned short v) { if (turned) v = __builtin_bswap16(v); memcpy(wave + length, &v, 2); length += 2; }
static void name(const char *s) { memcpy(wave + length, s, 4); length += 4; }

static void make(int tag, int channels, int rate, int bits, int bytes, int extra, int before, int after)
{
    memset(wave, 0, sizeof(wave));
    length = 0;
    name("RIFF"); p32(0); name("WAVE");
    if (before) { name("LIST"); p32(before); length += before; }
    name("fmt "); p32(16 + extra);
    p16(tag); p16(channels); p32(rate); p32(rate * channels * bits / 8); p16(channels * bits / 8); p16(bits);
    length += extra;
    name("data"); p32(bytes);
    for (int k = 0; k < bytes; ++k) wave[length++] = k * 3 + 1;
    length += bytes & 1;
    if (after) { name("LIST"); p32(after); length += after; }
    int end = length;
    length = 4;
    p32(end - 8);
    length = end;
}

static ALuint loaded(const char *label, const char *file)
{
    ALenum format = -11;
    ALsizei size = -12, rate = -13;
    ALvoid *data = (void *)0x77;
    ALuint buffer = 0;
    if (file) alutLoadWAVFile((ALbyte *)file, &format, &data, &size, &rate);
    else alutLoadWAVMemory((ALbyte *)wave, &format, &data, &size, &rate);
    printf("%s: format %x size %d rate %d", label, format, size, rate);
    if (!data) {
        printf(" none\n");
        return 0;
    }
    for (int k = 0; k < 6 && k < size; ++k) printf(" %02x", ((unsigned char *)data)[k]);
    if (alcGetCurrentContext()) {
        ALint bytes = -1, frequency = -1;
        alGenBuffers(1, &buffer);
        alBufferData(buffer, format, data, size, rate);
        alGetBufferi(buffer, AL_SIZE, &bytes);
        alGetBufferi(buffer, AL_FREQUENCY, &frequency);
        printf(" buffer %d %d", bytes, frequency);
    }
    printf("\n");
    alutUnloadWAV(format, data, size, rate);
    return buffer;
}

static const char *written(void)
{
    static char path[1024];
    if (!path[0]) snprintf(path, sizeof(path), "%s/alut-%d.wav", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)getpid());
    FILE *f = fopen(path, "wb");
    fwrite(wave, 1, length, f);
    fclose(f);
    return path;
}

int main(int argc, char **argv)
{
    static const struct { const char *label; int tag, channels, rate, bits, bytes, extra, before, after; } kinds[] = {
        {"mono 8", 1, 1, 22050, 8, 16}, {"stereo 8", 1, 2, 11025, 8, 16}, {"mono 16", 1, 1, 44100, 16, 16},
        {"stereo 16", 1, 2, 48000, 16, 16}, {"long format", 1, 1, 22050, 16, 16, 2}, {"list before", 1, 1, 22050, 16, 16, 0, 26},
        {"list after", 1, 1, 22050, 16, 16, 0, 0, 12}, {"odd length", 1, 1, 22050, 8, 15}, {"no samples", 1, 1, 22050, 16, 0},
        {"mu-law", 7, 1, 8000, 8, 16}, {"adpcm", 17, 1, 11025, 4, 256, 4},
    };
    printf("context before %d\n", alcGetCurrentContext() != NULL);
    alutInit(&argc, argv);
    ALCcontext *context = alcGetCurrentContext();
    printf("context %d device %d\n", context != NULL, context && alcGetContextsDevice(context));
    for (turned = 1; turned >= 0; --turned) {
        printf(turned ? "memory, turned around\n" : "memory\n");
        for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k) {
            make(kinds[k].tag, kinds[k].channels, kinds[k].rate, kinds[k].bits, kinds[k].bytes, kinds[k].extra, kinds[k].before, kinds[k].after);
            loaded(kinds[k].label, NULL);
        }
    }
    printf("file\n");
    turned = 0;
    ALuint last = 0;
    for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k) {
        make(kinds[k].tag, kinds[k].channels, kinds[k].rate, kinds[k].bits, kinds[k].bytes, kinds[k].extra, kinds[k].before, kinds[k].after);
        ALuint buffer = loaded(kinds[k].label, written());
        if (buffer) last = buffer;
    }
    make(3, 1, 22050, 32, 16, 0, 0, 0);
    loaded("float", written());
    memcpy(wave, "text", 4);
    loaded("not a sound", written());
    unlink(written());
    loaded("no such file", "/no/such/file.wav");
    ALuint source = 0;
    ALint state = 0;
    alGenSources(1, &source);
    alSourcei(source, AL_BUFFER, last);
    alSourcePlay(source);
    alGetSourcei(source, AL_SOURCE_STATE, &state);
    printf("playing %d\n", state == AL_PLAYING);
    alutExit();
    printf("context after %d\n", alcGetCurrentContext() != NULL);
    alutExit();
    return 0;
}
