// sdk: 10.6
// OpenAL's devices, contexts, listener and source properties: what is set reads back, and what alGetError and
// alcGetError answer for values and names that are not accepted.
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof(a[0])))

static ALCdevice *device;
static ALCcontext *context;

static void err(void) { printf(" (%x)", alGetError()); }

static void devices(void)
{
    static const char *extensions[] = {"ALC_ENUMERATION_EXT", "ALC_EXT_CAPTURE", "ALC_EXT_MAC_OSX", "ALC_EXT_ASA",
                                       "alc_ext_capture", "ALC_EXT", "ALC_EXT_EFX", "nonsense"};
    static const char *names[] = {"ALC_NO_ERROR", "ALC_FREQUENCY", "ALC_REFRESH", "ALC_SYNC", "ALC_MONO_SOURCES",
                                  "ALC_STEREO_SOURCES", "ALC_DEVICE_SPECIFIER", "ALC_DEFAULT_DEVICE_SPECIFIER",
                                  "ALC_CAPTURE_SAMPLES", "ALC_ATTRIBUTES_SIZE", "ALC_ALL_ATTRIBUTES",
                                  "ALC_MAJOR_VERSION", "ALC_INVALID_DEVICE", "ALC_OUT_OF_MEMORY", "nonsense"};
    printf("before a context: current %d, gain", alcGetCurrentContext() != NULL);
    alGetError();
    alListenerf(AL_GAIN, 1);
    err();
    printf(", no device %x\n", alcGetError(NULL));
    printf("extensions:");
    for (int k = 0; k < COUNT(extensions); ++k) printf(" %d", alcIsExtensionPresent(NULL, extensions[k]));
    printf("\nenum values:");
    for (int k = 0; k < COUNT(names); ++k) printf(" %x", alcGetEnumValue(NULL, names[k]));
    printf("\n");
    const char *name = alcGetString(NULL, ALC_DEFAULT_DEVICE_SPECIFIER);
    device = alcOpenDevice(NULL);
    printf("open: %d, error %x, named as the default %d\n", device != NULL, alcGetError(device),
           name && !strcmp(name, alcGetString(device, ALC_DEVICE_SPECIFIER)));
    ALCdevice *other = alcOpenDevice("no such device");
    printf("a name nobody has: %d", other != NULL);
    if (other) printf(", closes %d", alcCloseDevice(other));
    printf("\n");
}

static void integers(const char *label)
{
    static const ALCenum what[] = {ALC_MAJOR_VERSION, ALC_MINOR_VERSION, ALC_ATTRIBUTES_SIZE, ALC_FREQUENCY,
                                   ALC_MONO_SOURCES, ALC_CAPTURE_SAMPLES, 0x9999};
    printf("%s:", label);
    for (int k = 0; k < COUNT(what); ++k) {
        ALCint v = 77;
        alcGetIntegerv(device, what[k], 1, &v);
        printf(" %x=%d", what[k], v);
    }
    ALCint all[32];
    for (int k = 0; k < 32; ++k) all[k] = -1;
    alcGetIntegerv(device, ALC_ALL_ATTRIBUTES, 32, all);
    printf(", attributes");
    for (int k = 0; k < 32 && all[k] != -1; ++k) printf(" %x", all[k]);
    printf(", error %x\n", alcGetError(device));
}

static void contexts(void)
{
    static const ALCint wanted[] = {ALC_FREQUENCY, 22050, ALC_MONO_SOURCES, 16, ALC_STEREO_SOURCES, 2, 0};
    integers("without a context");
    context = alcCreateContext(device, wanted);
    printf("context: %d, current %d", context != NULL, alcGetCurrentContext() == context);
    printf(", made current %d %d", alcMakeContextCurrent(context), alcGetCurrentContext() == context);
    printf(", its device %d\n", alcGetContextsDevice(context) == device);
    integers("with a context");
    printf("a context nobody made: %d", alcMakeContextCurrent((ALCcontext *)0x1234));
    printf(", still current %d\n", alcGetCurrentContext() == context);

    ALuint buffer = 0, source = 0;
    alGenBuffers(1, &buffer);
    alGenSources(1, &source);
    ALCcontext *second = alcCreateContext(device, NULL);
    alcMakeContextCurrent(second);
    printf("second context: %d, sees the source %d, the buffer %d", second != NULL, alIsSource(source),
           alIsBuffer(buffer));
    alcSuspendContext(second);
    printf(", suspend %x", alcGetError(device));
    alcProcessContext(second);
    printf(", process %x", alcGetError(device));
    alcMakeContextCurrent(context);
    alcDestroyContext(second);
    printf(", destroyed %x, source is back %d\n", alcGetError(device), alIsSource(source));
    alDeleteSources(1, &source);
    alDeleteBuffers(1, &buffer);
    alGetError();
}

static void globals(void)
{
    static const ALenum models[] = {AL_NONE, AL_INVERSE_DISTANCE, AL_INVERSE_DISTANCE_CLAMPED, AL_LINEAR_DISTANCE,
                                    AL_LINEAR_DISTANCE_CLAMPED, AL_EXPONENT_DISTANCE, AL_EXPONENT_DISTANCE_CLAMPED,
                                    0x1234};
    static const ALenum errors[] = {AL_NO_ERROR, AL_INVALID_NAME, AL_INVALID_ENUM, AL_INVALID_VALUE,
                                    AL_INVALID_OPERATION, AL_OUT_OF_MEMORY};
    printf("strings: %s", alGetString(AL_VERSION));
    err();
    printf(", unknown %d", alGetString(0x7777) != NULL);
    err();
    for (int k = 0; k < COUNT(errors); ++k) printf(", %s", alGetString(errors[k]));
    printf("\ndefaults: doppler %.2f, speed of sound %.2f, model %x", alGetFloat(AL_DOPPLER_FACTOR),
           alGetFloat(AL_SPEED_OF_SOUND), alGetInteger(AL_DISTANCE_MODEL));
    err();
    printf(", unknown %.2f", alGetFloat(0x7777));
    err();
    printf("\ndistance models:");
    for (int k = 0; k < COUNT(models); ++k) {
        alDistanceModel(models[k]);
        printf(" %x", models[k]);
        err();
        printf(" reads %x", alGetInteger(AL_DISTANCE_MODEL));
    }
    alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
    printf("\ndoppler and speed:");
    alDopplerFactor(-1);
    err();
    alDopplerFactor(2);
    err();
    alSpeedOfSound(0);
    err();
    alSpeedOfSound(100);
    err();
    printf(" reads %.1f %.1f\n", alGetFloat(AL_DOPPLER_FACTOR), alGetFloat(AL_SPEED_OF_SOUND));
    alDopplerFactor(1);
    alSpeedOfSound(343.3f);
}

static void listener(void)
{
    ALfloat f[6];
    static const ALfloat turned[6] = {0, 0, 1, 0, -1, 0};
    alGetListenerfv(AL_ORIENTATION, f);
    printf("listener faces %.1f %.1f %.1f, up %.1f %.1f %.1f\n", f[0], f[1], f[2], f[3], f[4], f[5]);
    alListener3f(AL_POSITION, 1, 2, 3);
    alListener3f(AL_VELOCITY, 4, 5, 6);
    alListenerfv(AL_ORIENTATION, turned);
    alListenerf(AL_GAIN, 0.25f);
    printf("listener set");
    err();
    alGetListenerfv(AL_POSITION, f);
    printf(": position %.1f %.1f %.1f", f[0], f[1], f[2]);
    alGetListener3f(AL_VELOCITY, f, f + 1, f + 2);
    printf(", velocity %.1f %.1f %.1f", f[0], f[1], f[2]);
    alGetListenerfv(AL_ORIENTATION, f);
    printf(", faces %.1f, up %.1f", f[2], f[4]);
    alGetListenerf(AL_GAIN, f);
    printf(", gain %.2f\n", f[0]);
    printf("listener refuses: three gains");
    alListener3f(AL_GAIN, 1, 1, 1);
    err();
    printf(", unknown");
    alListener3f(0x7777, 1, 1, 1);
    err();
    printf(", negative gain");
    alListenerf(AL_GAIN, -1);
    err();
    printf(", one number for a position");
    alListenerf(AL_POSITION, 1);
    err();
    printf(", not a number");
    alListener3f(AL_POSITION, NAN, 0, 0);
    err();
    alGetListenerf(AL_GAIN, f);
    printf(", gain is still %.2f\n", f[0]);
}

static void sources(void)
{
    static const ALenum floats[] = {AL_PITCH, AL_GAIN, AL_MIN_GAIN, AL_MAX_GAIN, AL_REFERENCE_DISTANCE,
                                    AL_ROLLOFF_FACTOR, AL_MAX_DISTANCE, AL_CONE_INNER_ANGLE, AL_CONE_OUTER_ANGLE,
                                    AL_CONE_OUTER_GAIN, AL_SEC_OFFSET};
    static const ALenum integers[] = {AL_SOURCE_RELATIVE, AL_LOOPING, AL_BUFFER, AL_SOURCE_STATE, AL_BUFFERS_QUEUED,
                                      AL_BUFFERS_PROCESSED, AL_SOURCE_TYPE, AL_REFERENCE_DISTANCE, AL_MAX_DISTANCE,
                                      AL_CONE_INNER_ANGLE, AL_ROLLOFF_FACTOR, AL_SAMPLE_OFFSET, AL_PITCH, AL_GAIN,
                                      0x7777};
    static const ALfloat at[3] = {7, 8, 9};
    ALuint s[4] = {0};
    ALfloat f[3];
    alGenSources(4, s);
    printf("sources");
    err();
    printf(": distinct %d, known %d, zero is one %d", s[0] != s[1] && s[1] != s[2], alIsSource(s[3]), alIsSource(0));
    printf(", buffer zero is one %d, count -1", alIsBuffer(0));
    alGenSources(-1, s);
    err();
    printf("\n");
    for (int k = 0; k < COUNT(floats); ++k) {
        ALfloat first = -9, then = -9;
        alGetSourcef(s[0], floats[k], &first);
        printf("float %x: %g", floats[k], first);
        alGetError();
        alSourcef(s[0], floats[k], -1);
        printf(", -1");
        err();
        alSourcef(s[0], floats[k], 0.5f);
        printf(", 0.5");
        err();
        alGetSourcef(s[0], floats[k], &then);
        printf(", reads %g\n", then);
    }
    for (int k = 0; k < COUNT(integers); ++k) {
        ALint first = -9, then = -9;
        alGetSourcei(s[1], integers[k], &first);
        printf("integer %x: %x", integers[k], first);
        err();
        alSourcei(s[1], integers[k], 1);
        printf(", 1");
        err();
        alGetSourcei(s[1], integers[k], &then);
        alGetError();
        printf(", reads %x\n", then);
    }
    alSource3f(s[2], AL_POSITION, 1, 2, 3);
    alSourcefv(s[2], AL_VELOCITY, at);
    alSource3f(s[2], AL_DIRECTION, 0, 0, -1);
    printf("vectors");
    err();
    alGetSourcefv(s[2], AL_POSITION, f);
    printf(": %g %g %g", f[0], f[1], f[2]);
    alGetSource3f(s[2], AL_VELOCITY, f, f + 1, f + 2);
    printf(", %g %g %g", f[0], f[1], f[2]);
    alGetSourcefv(s[2], AL_DIRECTION, f);
    printf(", %g %g %g\n", f[0], f[1], f[2]);
    printf("sources refuse: three gains");
    alSource3f(s[2], AL_GAIN, 1, 2, 3);
    err();
    printf(", one number for a position");
    alSourcef(s[2], AL_POSITION, 1);
    err();
    printf(", unknown name");
    alSource3f(9999, AL_POSITION, 1, 2, 3);
    err();
    printf(", unknown property");
    alSourcef(s[2], 0x7777, 1);
    err();
    printf(", not a number");
    alSource3f(s[2], AL_POSITION, NAN, 1, 1);
    err();
    alSourcef(9999, AL_GAIN, 1);
    alSourcef(s[2], AL_GAIN, -1);
    printf(", the first of two errors is kept");
    err();
    printf(", then none");
    err();
    printf("\n");
    alDeleteSources(4, s);
    printf("deleted");
    err();
    printf(", known %d, again", alIsSource(s[0]));
    alDeleteSources(1, s);
    err();
    printf("\n");
}

int main(void)
{
    devices();
    contexts();
    globals();
    listener();
    sources();
    alcMakeContextCurrent(NULL);
    printf("no context: current %d", alcGetCurrentContext() != NULL);
    alcDestroyContext(context);
    printf(", destroyed %x, closes %d\n", alcGetError(device), alcCloseDevice(device));
    return 0;
}
