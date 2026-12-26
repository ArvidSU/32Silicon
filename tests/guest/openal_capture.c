// sdk: 10.6
// OpenAL capture: a program finds no input, or records from the file that S32_SOUND_INPUT names, and never opens the
// user's microphone on its own.
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { RATE = 22050, ROOM = 8192 };

static short buffer[ROOM * 2];

static int available(ALCdevice *d)
{
    ALCint n = -7;
    alcGetIntegerv(d, ALC_CAPTURE_SAMPLES, 1, &n);
    return n;
}

static void write_tone(const char *path)
{
    static short tone[RATE * 6];
    struct {
        char riff[4];
        unsigned size;
        char wave[4], fmt[4];
        unsigned length;
        short tag, channels;
        unsigned rate, bytes;
        short align, bits;
        char data[4];
        unsigned count;
    } head = {{'R', 'I', 'F', 'F'}, 36 + sizeof(tone), {'W', 'A', 'V', 'E'}, {'f', 'm', 't', ' '}, 16, 1, 1, RATE,
              RATE * 2, 2, 16, {'d', 'a', 't', 'a'}, sizeof(tone)};
    for (int k = 0; k < RATE * 6; ++k) tone[k] = (short)lrint(8000 * sin(k * 2 * M_PI * 441 / RATE));
    FILE *f = fopen(path, "wb");
    fwrite(&head, 1, sizeof(head), f);
    fwrite(tone, 1, sizeof(tone), f);
    fclose(f);
}

static void without_input(void)
{
    setenv("S32_SOUND_INPUT", "none", 1);
    const char *name = alcGetString(NULL, ALC_CAPTURE_DEFAULT_DEVICE_SPECIFIER);
    ALCdevice *d = alcCaptureOpenDevice(NULL, RATE, AL_FORMAT_MONO16, ROOM);
    printf("no input configured: extension %d, name %d, opens %d\n", alcIsExtensionPresent(NULL, "ALC_EXT_CAPTURE"),
           name && *name, d != NULL);
    if (d) alcCaptureCloseDevice(d);
}

static void formats(void)
{
    static const ALenum all[] = {AL_FORMAT_MONO8, AL_FORMAT_MONO16, AL_FORMAT_STEREO8, AL_FORMAT_STEREO16, 0x10010,
                                 0x10011, 0x7777};
    static const int sizes[] = {1, 2, 2, 4, 4, 8, 1};
    for (int k = 0; k < 7; ++k) {
        ALCdevice *d = alcCaptureOpenDevice(NULL, RATE, all[k], ROOM);
        printf("format %x: %d", all[k], d != NULL);
        if (d) {
            alcCaptureStart(d);
            for (int n = 0; n < 300 && available(d) < 1000; ++n) usleep(10000);
            memset(buffer, 0x5a, sizeof(buffer));
            alcCaptureSamples(d, buffer, 1000);
            const unsigned char *b = (const unsigned char *)buffer;
            int same = 1;
            for (int n = 1000 * sizes[k]; n < 1000 * sizes[k] + 64; ++n) same = same && b[n] == 0x5a;
            printf(", error %x, writes no more than asked %d", alcGetError(d), same);
            alcCaptureStop(d);
            printf(", closes %d", alcCaptureCloseDevice(d));
        }
        printf("\n");
    }
}

static void record(void)
{
    char name[256] = "";
    const char *p = alcGetString(NULL, ALC_CAPTURE_DEFAULT_DEVICE_SPECIFIER);
    if (p) snprintf(name, sizeof(name), "%s", p);
    printf("name: %d", name[0] != 0);
    p = alcGetString(NULL, ALC_CAPTURE_DEVICE_SPECIFIER);
    printf(", listed %d, list ends %d\n", p && !strcmp(p, name), p && p[strlen(p) + 1] == 0);
    ALCdevice *d = alcCaptureOpenDevice(name, RATE, AL_FORMAT_MONO16, ROOM);
    if (!d) {
        printf("does not open\n");
        return;
    }
    printf("opened: error %x, same name %d, waiting %d", alcGetError(d),
           !strcmp(alcGetString(d, ALC_CAPTURE_DEVICE_SPECIFIER), name), available(d));
    usleep(50000);
    printf(", before the start %d\n", available(d));
    alcCaptureStart(d);
    printf("started: error %x", alcGetError(d));
    for (int k = 0; k < 300 && available(d) < RATE / 10; ++k) usleep(10000);
    printf(", a tenth of a second arrives %d", available(d) >= RATE / 10);
    alcCaptureSamples(d, buffer, RATE / 10);
    int peak = 0, crossings = 0;
    for (int k = 0; k < RATE / 10; ++k) {
        if (abs(buffer[k]) > peak) peak = abs(buffer[k]);
        if (k && (buffer[k] >= 0) != (buffer[k - 1] >= 0)) ++crossings;
    }
    printf(", taken %x\n", alcGetError(d));
    printf("heard: peak near 8000 %d, near 441 Hz %d\n", abs(peak - 8000) < 100, abs(crossings - 88) <= 2);
    int waiting = available(d);
    memset(buffer, 0x5a, sizeof(buffer));
    alcCaptureSamples(d, buffer, ROOM * 2);
    printf("more than there is: error %x, nothing given %d, nothing lost %d\n", alcGetError(d), buffer[0] == 0x5a5a,
           available(d) >= waiting);
    usleep(600000);
    printf("left alone: %d of %d\n", available(d), ROOM);
    alcCaptureStop(d);
    waiting = available(d);
    usleep(100000);
    printf("stopped: error %x, stands still %d", alcGetError(d), available(d) == waiting);
    alcCaptureStart(d);
    printf(", started again keeps them %d\n", available(d) >= waiting);
    alcCaptureStop(d);
    waiting = available(d);
    alcCaptureSamples(d, buffer, 100);
    printf("reading after the stop: %d\n", waiting - available(d));
    ALCint version = 0, unknown = -7;
    alcGetIntegerv(d, ALC_MAJOR_VERSION, 1, &version);
    alcGetIntegerv(d, 0x7777, 1, &unknown);
    printf("version %d, unknown value %d, closes %d\n", version, unknown, alcCaptureCloseDevice(d));
}

int main(void)
{
    char path[256];
    snprintf(path, sizeof(path), "/tmp/openal_capture_%d.wav", (int)getpid());
    without_input();
    write_tone(path);
    setenv("S32_SOUND_INPUT", path, 1);
    formats();
    record();
    unlink(path);
    return 0;
}
