// sdk: 10.6
// OpenAL's getters and setters: every type of call on the listener, sources, buffers and the library's own state, with wrong
// names, wrong enums and wrong values among them, the lists of sources, and Apple's extensions. Nothing is played.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <OpenAL/MacOSX_OALExtensions.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static const char *error(void)
{
    static char other[20];
    switch (alGetError()) {
    case AL_NO_ERROR: return "ok";
    case AL_INVALID_NAME: return "invalid name";
    case AL_INVALID_ENUM: return "invalid enum";
    case AL_INVALID_VALUE: return "invalid value";
    case AL_INVALID_OPERATION: return "invalid operation";
    case AL_OUT_OF_MEMORY: return "out of memory";
    }
    snprintf(other, sizeof(other), "?");
    return other;
}
#define TRY(call) (call, printf(" %s", error()))

static const struct {
    ALenum id;
    const char *name;
    int count;
} source_ids[] = {
    {AL_PITCH, "pitch", 1}, {AL_GAIN, "gain", 1}, {AL_MIN_GAIN, "min gain", 1}, {AL_MAX_GAIN, "max gain", 1}, {AL_MAX_DISTANCE, "max distance", 1}, {AL_ROLLOFF_FACTOR, "rolloff", 1}, {AL_CONE_OUTER_GAIN, "outer gain", 1},
    {AL_CONE_INNER_ANGLE, "inner angle", 1}, {AL_CONE_OUTER_ANGLE, "outer angle", 1}, {AL_REFERENCE_DISTANCE, "reference", 1}, {AL_POSITION, "position", 3}, {AL_VELOCITY, "velocity", 3}, {AL_DIRECTION, "direction", 3},
    {AL_SOURCE_RELATIVE, "relative", 1}, {AL_LOOPING, "looping", 1}, {AL_BUFFER, "buffer", 1}, {AL_SOURCE_STATE, "state", 1}, {AL_BUFFERS_QUEUED, "queued", 1}, {AL_BUFFERS_PROCESSED, "processed", 1}, {AL_SEC_OFFSET, "seconds", 1},
    {AL_SAMPLE_OFFSET, "samples", 1}, {AL_BYTE_OFFSET, "bytes", 1}, {AL_SOURCE_TYPE, "type", 1}, {AL_FREQUENCY, "frequency", 1}, {0x7777, "junk", 1},
};
enum { SOURCE_IDS = sizeof(source_ids) / sizeof(source_ids[0]) };

static void source_state(const char *label, ALuint s)
{
    printf("%s\n", label);
    for (int k = 0; k < SOURCE_IDS; ++k) {
        ALfloat f = -77, fv[3] = {-77, -77, -77};
        ALint i = -77, iv[3] = {-77, -77, -77}, a = -77, b = -77, c = -77;
        ALenum id = source_ids[k].id;
        printf("  %s:", source_ids[k].name);
        alGetSourcef(s, id, &f);
        printf(" f %s", error());
        if (f != -77) printf(" %.3g", f);
        alGetSourcei(s, id, &i);
        printf(" i %s", error());
        if (i != -77) printf(" %d", (int)i);
        alGetSourcefv(s, id, fv);
        printf(" fv %s", error());
        for (int n = 0; n < 3 && fv[n] != -77; ++n) printf(" %.3g", fv[n]);
        alGetSourceiv(s, id, iv);
        printf(" iv %s", error());
        for (int n = 0; n < 3 && iv[n] != -77; ++n) printf(" %d", (int)iv[n]);
        if (source_ids[k].count == 3) {
            alGetSource3i(s, id, &a, &b, &c);
            printf(" 3i %s %d %d %d", error(), (int)a, (int)b, (int)c);
        }
        printf("\n");
    }
}

int main(void)
{
    ALCdevice *device = alcOpenDevice(NULL);
    ALCcontext *context = alcCreateContext(device, NULL);
    printf("device %d context %d current %d\n", device != NULL, context != NULL, alcMakeContextCurrent(context));
    alGetError();
    ALuint sources[3] = {0, 0, 0}, buffers[2] = {0, 0};
    alGenSources(3, sources);
    alGenBuffers(2, buffers);
    printf("made %s\n", error());

    static const struct { ALenum id; const char *name; } globals[] = {{AL_DOPPLER_FACTOR, "doppler factor"}, {AL_DOPPLER_VELOCITY, "doppler velocity"}, {AL_SPEED_OF_SOUND, "speed of sound"}, {AL_DISTANCE_MODEL, "distance model"}, {AL_VERSION, "version"}, {0x7777, "junk"}};
    for (int pass = 0; pass < 2; ++pass) {
        for (int k = 0; k < 6; ++k) {
            ALfloat f = -77;
            ALint i = -77;
            ALdouble d = -77;
            ALboolean b = 77;
            printf("%s: float %.4g", globals[k].name, alGetFloat(globals[k].id));
            printf(" %s int %d", error(), (int)alGetInteger(globals[k].id));
            printf(" %s double %.4g", error(), alGetDouble(globals[k].id));
            printf(" %s bool %d", error(), alGetBoolean(globals[k].id));
            printf(" %s", error());
            alGetFloatv(globals[k].id, &f);
            printf(" v %.4g %s", f, error());
            alGetIntegerv(globals[k].id, &i);
            printf(" %d %s", (int)i, error());
            alGetDoublev(globals[k].id, &d);
            printf(" %.4g %s", d, error());
            alGetBooleanv(globals[k].id, &b);
            printf(" %d %s\n", b, error());
        }
        if (pass) break;
        printf("set");
        TRY(alDopplerFactor(2));
        TRY(alDopplerVelocity(100));
        TRY(alSpeedOfSound(500));
        TRY(alDistanceModel(AL_LINEAR_DISTANCE));
        printf(" bad values");
        TRY(alDopplerFactor(-1));
        TRY(alDopplerVelocity(-1));
        TRY(alSpeedOfSound(-5));
        TRY(alSpeedOfSound(0));
        TRY(alDistanceModel(12));
        printf("\n");
    }
    printf("enable");
    TRY(alEnable(0x7777));
    TRY(alDisable(0x7777));
    printf(" is it %d", alIsEnabled(0x7777));
    printf(" %s\n", error());
    printf("distance models");
    static const ALenum models[] = {AL_NONE, AL_INVERSE_DISTANCE, AL_INVERSE_DISTANCE_CLAMPED, AL_LINEAR_DISTANCE, AL_LINEAR_DISTANCE_CLAMPED, AL_EXPONENT_DISTANCE, AL_EXPONENT_DISTANCE_CLAMPED};
    for (int k = 0; k < 7; ++k) {
        alDistanceModel(models[k]);
        printf(" %s %x", error(), (int)alGetInteger(AL_DISTANCE_MODEL));
    }
    printf("\n");

    ALfloat f3[6] = {1.5, -2.5, 3.5, 0, 1, 0};
    ALint i3[6] = {4, 5, 6, 0, 0, 1};
    printf("listener");
    TRY(alListenerf(AL_GAIN, 0.5));
    TRY(alListenerf(AL_GAIN, -1));
    TRY(alListener3f(AL_POSITION, 1, 2, 3));
    TRY(alListener3i(AL_VELOCITY, 7, 8, 9));
    TRY(alListeneriv(AL_ORIENTATION, i3));
    TRY(alListeneri(AL_GAIN, 1));
    TRY(alListenerfv(0x7777, f3));
    TRY(alListener3f(AL_GAIN, 1, 1, 1));
    printf("\n");
    static const struct { ALenum id; const char *name; int n; } ears[] = {{AL_GAIN, "gain", 1}, {AL_POSITION, "position", 3}, {AL_VELOCITY, "velocity", 3}, {AL_ORIENTATION, "orientation", 6}, {0x7777, "junk", 1}};
    for (int pass = 0; pass < 2; ++pass) {
        for (int k = 0; k < 5; ++k) {
            ALfloat f = -77, fv[6] = {-77, -77, -77, -77, -77, -77};
            ALint i = -77, iv[6] = {-77, -77, -77, -77, -77, -77}, a = -77, b = -77, c = -77;
            printf("  %s:", ears[k].name);
            alGetListenerf(ears[k].id, &f);
            printf(" f %s", error());
            if (f != -77) printf(" %.3g", f);
            alGetListeneri(ears[k].id, &i);
            printf(" i %s", error());
            if (i != -77) printf(" %d", (int)i);
            alGetListenerfv(ears[k].id, fv);
            printf(" fv %s", error());
            for (int n = 0; n < 6 && fv[n] != -77; ++n) printf(" %.3g", fv[n]);
            alGetListeneriv(ears[k].id, iv);
            printf(" iv %s", error());
            for (int n = 0; n < 6 && iv[n] != -77; ++n) printf(" %d", (int)iv[n]);
            alGetListener3i(ears[k].id, &a, &b, &c);
            printf(" 3i %s", error());
            if (a != -77) printf(" %d %d %d", (int)a, (int)b, (int)c);
            printf("\n");
        }
        if (!pass) {
            printf("again");
            TRY(alListener3i(AL_POSITION, -4, 5, -6));
            TRY(alListener3f(AL_VELOCITY, 0.5, 1.75, -2.25));
            TRY(alListenerfv(AL_ORIENTATION, f3));
            printf("\n");
        }
    }

    source_state("a new source", sources[0]);
    printf("set");
    TRY(alSourcef(sources[0], AL_PITCH, 1.5));
    TRY(alSourcef(sources[0], AL_GAIN, 0.25));
    TRY(alSourcef(sources[0], AL_CONE_INNER_ANGLE, 90.5));
    TRY(alSourcef(sources[0], AL_CONE_OUTER_ANGLE, 180));
    TRY(alSourcef(sources[0], AL_CONE_OUTER_GAIN, 0.75));
    TRY(alSourcef(sources[0], AL_REFERENCE_DISTANCE, 2));
    TRY(alSourcei(sources[0], AL_MAX_DISTANCE, 300));
    TRY(alSourcei(sources[0], AL_ROLLOFF_FACTOR, 3));
    TRY(alSource3f(sources[0], AL_POSITION, 1.5, 2.5, -3.5));
    TRY(alSource3i(sources[0], AL_VELOCITY, 4, 5, -6));
    TRY(alSourceiv(sources[0], AL_DIRECTION, i3));
    TRY(alSourcei(sources[0], AL_LOOPING, AL_TRUE));
    TRY(alSourcei(sources[0], AL_SOURCE_RELATIVE, AL_TRUE));
    printf("\nbad values");
    TRY(alSourcef(sources[0], AL_PITCH, -1));
    TRY(alSourcef(sources[0], AL_GAIN, -1));
    TRY(alSourcef(sources[0], AL_MIN_GAIN, 2));
    TRY(alSourcef(sources[0], AL_MAX_GAIN, -2));
    TRY(alSourcef(sources[0], AL_REFERENCE_DISTANCE, -2));
    TRY(alSourcef(sources[0], AL_ROLLOFF_FACTOR, -2));
    TRY(alSourcef(sources[0], AL_CONE_OUTER_GAIN, 2));
    TRY(alSourcei(sources[0], AL_LOOPING, 5));
    TRY(alSourcei(sources[0], AL_BUFFER, 999));
    TRY(alSourcei(sources[0], AL_SOURCE_STATE, AL_PLAYING));
    TRY(alSourcef(sources[0], 0x7777, 1));
    TRY(alSourcef(9999, AL_GAIN, 1));
    printf("\n");
    source_state("changed", sources[0]);

    static short sound[4410];
    for (int k = 0; k < 4410; ++k) sound[k] = (short)(k * 7);
    printf("data");
    TRY(alBufferData(buffers[0], AL_FORMAT_MONO16, sound, sizeof(sound), 22050));
    TRY(alBufferData(buffers[1], AL_FORMAT_STEREO8, sound, 1000, 44100));
    TRY(alBufferData(buffers[1], 0x7777, sound, 1000, 44100));
    TRY(alBufferData(9999, AL_FORMAT_MONO16, sound, 1000, 44100));
    printf("\n");
    static const struct { ALenum id; const char *name; } facts[] = {{AL_FREQUENCY, "frequency"}, {AL_BITS, "bits"}, {AL_CHANNELS, "channels"}, {AL_SIZE, "size"}, {0x7777, "junk"}};
    for (int b = 0; b < 2; ++b) {
        for (int k = 0; k < 5; ++k) {
            ALfloat f = -77, x = -77, y = -77, z = -77, fv[3] = {-77, -77, -77};
            ALint i = -77, iv[3] = {-77, -77, -77}, p = -77, q = -77, r = -77;
            alGetBufferi(buffers[b], facts[k].id, &i);
            printf("  %s: i %s %d", facts[k].name, error(), (int)i);
            alGetBufferf(buffers[b], facts[k].id, &f);
            printf(" f %s %.0f", error(), f);
            alGetBufferiv(buffers[b], facts[k].id, iv);
            printf(" iv %s %d", error(), (int)iv[0]);
            alGetBufferfv(buffers[b], facts[k].id, fv);
            printf(" fv %s %.0f", error(), fv[0]);
            alGetBuffer3i(buffers[b], facts[k].id, &p, &q, &r);
            printf(" 3i %s %d", error(), (int)p);
            alGetBuffer3f(buffers[b], facts[k].id, &x, &y, &z);
            printf(" 3f %s %.0f\n", error(), x);
        }
    }
    printf("set a buffer's facts");
    TRY(alBufferf(buffers[0], AL_FREQUENCY, 1));
    TRY(alBuffer3f(buffers[0], AL_FREQUENCY, 1, 2, 3));
    TRY(alBufferfv(buffers[0], AL_FREQUENCY, f3));
    TRY(alBufferi(buffers[0], AL_FREQUENCY, 1));
    TRY(alBuffer3i(buffers[0], AL_FREQUENCY, 1, 2, 3));
    TRY(alBufferiv(buffers[0], AL_FREQUENCY, i3));
    printf("\n");
    alSourcei(sources[1], AL_BUFFER, (ALint)buffers[0]);
    printf("static source %s", error());
    TRY(alSourceQueueBuffers(sources[1], 1, &buffers[1]));
    ALint type = 0, set = -1, n = -1;
    alGetSourcei(sources[1], AL_SOURCE_TYPE, &type);
    alGetSourcei(sources[1], AL_BUFFER, &set);
    printf(" type %x its buffer %d", (int)type, set == (ALint)buffers[0]);
    alSourceQueueBuffers(sources[2], 2, (ALuint[]){buffers[0], buffers[0]});
    printf(" queue %s", error());
    alGetSourcei(sources[2], AL_BUFFERS_QUEUED, &n);
    alGetSourcei(sources[2], AL_SOURCE_TYPE, &type);
    printf(" %d type %x", (int)n, (int)type);
    alSourcef(sources[1], AL_SEC_OFFSET, 0.05f);
    ALfloat at = -1;
    alGetSourcef(sources[1], AL_SEC_OFFSET, &at);
    printf(" offset %s %.3f", error(), at);
    TRY(alSourcef(sources[1], AL_SEC_OFFSET, 5));
    TRY(alDeleteBuffers(1, &buffers[0]));
    printf(" still a buffer %d\n", alIsBuffer(buffers[0]));
    printf("lists");
    TRY(alSourceStopv(3, sources));
    TRY(alSourceRewindv(3, sources));
    TRY(alSourcePausev(3, sources));
    TRY(alSourcePlayv(0, sources));
    ALuint wrong[2] = {sources[0], 9999};
    TRY(alSourceStopv(2, wrong));
    TRY(alSourcePausev(2, wrong));
    TRY(alSourceRewindv(2, wrong));
    printf("\n");

    printf("enum values %x %x %x %x", alGetEnumValue("AL_GAIN"), alGetEnumValue("AL_FORMAT_STEREO16"), alGetEnumValue("AL_LINEAR_DISTANCE_CLAMPED"), alGetEnumValue("AL_FORMAT_MONO_FLOAT32"));
    alGetError();
    printf(" unknown %d %s\n", alGetEnumValue("AL_NOTHING"), error());
    printf("extensions");
    static const char *const names[] = {"AL_EXT_OFFSET", "AL_EXT_LINEAR_DISTANCE", "AL_EXT_EXPONENT_DISTANCE", "AL_EXT_STATIC_BUFFER", "AL_EXT_SOURCE_NOTIFICATIONS", "AL_EXT_SOURCE_SPATIALIZATION", "AL_EXT_FLOAT32", "al_ext_offset", "AL_NOTHING"};
    for (int k = 0; k < 9; ++k) printf(" %d", alIsExtensionPresent(names[k]));
    printf(" %s\n", error());
    static const char *const strings[] = {"AL_VENDOR", "AL_VERSION", "AL_RENDERER"};
    for (int k = 0; k < 3; ++k) {
        const ALchar *t = alGetString(alGetEnumValue(strings[k]));
        printf("%s %s\n", strings[k], t ? t : "NULL");
    }

    alcMacOSXMixerOutputRateProcPtr set_rate = (alcMacOSXMixerOutputRateProcPtr)alcGetProcAddress(NULL, (const ALCchar *)"alcMacOSXMixerOutputRate");
    alcMacOSXGetMixerOutputRateProcPtr get_rate = (alcMacOSXGetMixerOutputRateProcPtr)alcGetProcAddress(NULL, (const ALCchar *)"alcMacOSXGetMixerOutputRate");
    ALvoid (*quality)(ALint) = (ALvoid (*)(ALint))alcGetProcAddress(NULL, (const ALCchar *)"alcMacOSXRenderingQuality");
    ALint (*get_quality)(void) = (ALint(*)(void))alcGetProcAddress(NULL, (const ALCchar *)"alcMacOSXGetRenderingQuality");
    ALvoid (*channels)(ALint) = (ALvoid (*)(ALint))alGetProcAddress((const ALchar *)"alMacOSXRenderChannelCount");
    ALint (*get_channels)(void) = (ALint(*)(void))alGetProcAddress((const ALchar *)"alMacOSXGetRenderChannelCount");
    ALvoid (*busses)(ALint) = (ALvoid (*)(ALint))alcGetProcAddress(NULL, (const ALCchar *)"alcMacOSXMixerMaxiumumBusses");
    ALint (*get_busses)(void) = (ALint(*)(void))alcGetProcAddress(NULL, (const ALCchar *)"alcMacOSXGetMixerMaxiumumBusses");
    printf("procs %d %d %d %d %d %d %d %d\n", set_rate != NULL, get_rate != NULL, quality != NULL, get_quality != NULL, channels != NULL, get_channels != NULL, busses != NULL, get_busses != NULL);
    if (set_rate && get_rate) {
        set_rate(22050);
        printf("rate %s %.0f\n", error(), get_rate());
    }
    if (quality && get_quality) {
        printf("quality %c%c%c%c", (char)(get_quality() >> 24), (char)(get_quality() >> 16), (char)(get_quality() >> 8), (char)get_quality());
        quality(ALC_MAC_OSX_SPATIAL_RENDERING_QUALITY_LOW);
        printf(" %s %c%c%c%c\n", error(), (char)(get_quality() >> 24), (char)(get_quality() >> 16), (char)(get_quality() >> 8), (char)get_quality());
    }
    if (channels && get_channels) {
        channels(ALC_MAC_OSX_RENDER_CHANNEL_COUNT_STEREO);
        printf("channels %s %c%c%c%c\n", error(), (char)(get_channels() >> 24), (char)(get_channels() >> 16), (char)(get_channels() >> 8), (char)get_channels());
    }
    if (busses && get_busses) {
        busses(80);
        printf("busses %s %d\n", error(), (int)get_busses());
    }
    alcASASetListenerProcPtr asa_set = (alcASASetListenerProcPtr)alcGetProcAddress(NULL, (const ALCchar *)"alcASASetListener");
    alcASAGetListenerProcPtr asa_read = (alcASAGetListenerProcPtr)alcGetProcAddress(NULL, (const ALCchar *)"alcASAGetListener");
    alcASASetSourceProcPtr asa_source = (alcASASetSourceProcPtr)alcGetProcAddress(NULL, (const ALCchar *)"alcASASetSource");
    alcASAGetSourceProcPtr asa_source_read = (alcASAGetSourceProcPtr)alcGetProcAddress(NULL, (const ALCchar *)"alcASAGetSource");
    printf("asa %d %d %d %d", asa_set != NULL, asa_read != NULL, asa_source != NULL, asa_source_read != NULL);
    if (asa_set && asa_read && asa_source && asa_source_read) {
        ALfloat level = 0.4f, got = -1;
        ALboolean on = 1, is = 9;
        ALuint size = 1;
        ALint room = ALC_ASA_REVERB_ROOM_TYPE_Cathedral;
        printf(" on %d", asa_set(ALC_ASA_REVERB_ON, &on, 1));
        printf(" read %d", asa_read(ALC_ASA_REVERB_ON, &is, &size));
        printf(" %d room %d junk %d", is, asa_set(ALC_ASA_REVERB_ROOM_TYPE, &room, 4), asa_set('junk', &room, 4));
        printf(" send %d", asa_source(ALC_ASA_REVERB_SEND_LEVEL, sources[1], &level, 4));
        size = 4;
        printf(" read %d", asa_source_read(ALC_ASA_REVERB_SEND_LEVEL, sources[1], &got, &size));
        printf(" %.2f", got);
    }
    printf("\n");
    alcMakeContextCurrent(NULL);
    alGetFloat(AL_DOPPLER_FACTOR);
    alcDestroyContext(context);
    printf("closed %d\n", alcCloseDevice(device));
    return 0;
}
