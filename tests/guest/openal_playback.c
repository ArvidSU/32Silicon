// sdk: 10.6
// OpenAL buffers and sources: sample data in every format, one buffer played, paused, rewound and looped, and a
// queue whose buffers are taken back as they finish.
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <stdio.h>
#include <unistd.h>

enum { FRAMES = 4410, BUFFERS = 8, MONO_FLOAT = 0x10010, STEREO_FLOAT = 0x10011 };

static short samples[FRAMES * 4];
static ALuint buffers[BUFFERS], source;

static void err(void) { printf(" (%x)", alGetError()); }

static ALint get(ALenum what)
{
    ALint v = -9;
    alGetSourcei(source, what, &v);
    return v;
}

static int number(ALuint buffer)
{
    for (int k = 0; k < BUFFERS; ++k)
        if (buffers[k] == buffer) return k + 1;
    return 0;
}

static void show(const char *label)
{
    const char *state = "?";
    switch (get(AL_SOURCE_STATE)) {
    case AL_INITIAL: state = "initial"; break;
    case AL_PLAYING: state = "playing"; break;
    case AL_PAUSED: state = "paused"; break;
    case AL_STOPPED: state = "stopped"; break;
    }
    printf("%s: %s, queued %d, processed %d, buffer %d, type %x", label, state, get(AL_BUFFERS_QUEUED),
           get(AL_BUFFERS_PROCESSED), number((ALuint)get(AL_BUFFER)), get(AL_SOURCE_TYPE));
    err();
    printf("\n");
}

static void fresh(void)
{
    alDeleteSources(1, &source);
    alGenSources(1, &source);
    alGetError();
}

static void until(ALenum what, int wanted)
{
    for (int k = 0; k < 500 && get(what) < wanted; ++k) usleep(10000);
}

static void finish(void)
{
    for (int k = 0; k < 500 && get(AL_SOURCE_STATE) == AL_PLAYING; ++k) usleep(10000);
}

static void describe(const char *label, ALuint buffer)
{
    ALint size = -9, rate = -9, bits = -9, channels = -9;
    printf("%s", label);
    err();
    alGetBufferi(buffer, AL_SIZE, &size);
    alGetBufferi(buffer, AL_FREQUENCY, &rate);
    alGetBufferi(buffer, AL_BITS, &bits);
    alGetBufferi(buffer, AL_CHANNELS, &channels);
    printf(": %d bytes, %d Hz, %d bits, %d channels", size, rate, bits, channels);
    err();
    printf("\n");
}

static void data(void)
{
    static const ALenum formats[] = {AL_FORMAT_MONO8, AL_FORMAT_MONO16, AL_FORMAT_STEREO8, AL_FORMAT_STEREO16,
                                     MONO_FLOAT, STEREO_FLOAT, 0x7777};
    char label[32];
    describe("a new buffer", buffers[0]);
    for (int k = 0; k < 7; ++k) {
        snprintf(label, sizeof(label), "format %x", formats[k]);
        alBufferData(buffers[0], formats[k], samples, 800, 11025 * (k % 4 + 1));
        describe(label, buffers[0]);
    }
    alBufferData(buffers[0], AL_FORMAT_STEREO16, samples, 802, 22050);
    describe("half a frame", buffers[0]);
    alBufferData(buffers[0], AL_FORMAT_MONO16, samples, 0, 22050);
    describe("no samples", buffers[0]);
    printf("a buffer nobody made");
    alBufferData(9999, AL_FORMAT_MONO16, samples, 100, 22050);
    err();
    printf(", known %d\n", alIsBuffer(9999));
    alSourcei(source, AL_BUFFER, (ALint)buffers[0]);
    show("no samples set");
    alSourcePlay(source);
    finish();
    show("no samples played");
}

static void one_buffer(void)
{
    fresh();
    alSourcePlay(source);
    show("play without a buffer");
    alSourceStop(source);
    show("stop without a buffer");
    alSourcei(source, AL_BUFFER, 12345);
    printf("unknown buffer");
    err();
    printf("\n");
    alSourcei(source, AL_BUFFER, (ALint)buffers[1]);
    show("set");
    alSourcePlay(source);
    show("play");
    printf("while it plays: another buffer");
    alSourcei(source, AL_BUFFER, (ALint)buffers[2]);
    err();
    printf(", new samples");
    alBufferData(buffers[1], AL_FORMAT_MONO16, samples, 100, 44100);
    err();
    printf(", deleting the buffer");
    alDeleteBuffers(1, &buffers[1]);
    err();
    printf(", queueing");
    alSourceQueueBuffers(source, 1, &buffers[2]);
    err();
    printf("\n");
    finish();
    show("finished");
    alSourcePlay(source);
    show("play again");
    alSourceStop(source);
    show("stop");
    alSourceRewind(source);
    printf("rewound: state %x, at %d", get(AL_SOURCE_STATE), get(AL_SAMPLE_OFFSET));
    err();
    printf("\n");
    alSourcei(source, AL_LOOPING, 1);
    alSourcePlay(source);
    usleep(300000);
    show("looping");
    alSourcei(source, AL_LOOPING, 0);
    finish();
    show("loop ended");
    alSourceUnqueueBuffers(source, 1, &(ALuint){0});
    show("its buffer unqueued");
    alSourcei(source, AL_BUFFER, 0);
    show("no buffer");
}

static void offsets(void)
{
    fresh();
    alSourcei(source, AL_BUFFER, (ALint)buffers[1]);
    printf("offset");
    alSourcef(source, AL_SEC_OFFSET, 0.05f);
    err();
    ALfloat seconds = -9;
    alGetSourcef(source, AL_SEC_OFFSET, &seconds);
    printf(": %.3f s, frame %d, byte %d", seconds, get(AL_SAMPLE_OFFSET), get(AL_BYTE_OFFSET));
    printf(", past the end");
    alSourcei(source, AL_SAMPLE_OFFSET, 100000);
    err();
    alSourcePlay(source);
    alSourcePause(source);
    usleep(50000);
    ALint at = get(AL_SAMPLE_OFFSET);
    usleep(50000);
    printf("\npaused: state %x, from the offset on %d, stands still %d\n", get(AL_SOURCE_STATE), at >= 2205,
           at == get(AL_SAMPLE_OFFSET));
    alSourcePlay(source);
    printf("resumed: state %x", get(AL_SOURCE_STATE));
    finish();
    printf(", then %x\n", get(AL_SOURCE_STATE));
}

static void queue(void)
{
    ALuint taken[4] = {0};
    fresh();
    alSourceQueueBuffers(source, 3, buffers + 1);
    show("three queued");
    printf("before playing: unqueue");
    alSourceUnqueueBuffers(source, 1, taken);
    err();
    printf(" gives %d, one buffer", number(taken[0]));
    alSourcei(source, AL_BUFFER, (ALint)buffers[4]);
    err();
    printf(", none");
    alSourceQueueBuffers(source, 0, buffers);
    err();
    printf(", unknown");
    ALuint mixed[2] = {buffers[4], 9999};
    alSourceQueueBuffers(source, 2, mixed);
    err();
    printf("\n");
    show("still queued");
    alSourcePlay(source);
    show("play");
    until(AL_BUFFERS_PROCESSED, 1);
    taken[0] = 0;
    alSourceUnqueueBuffers(source, 1, taken);
    printf("first done: unqueue");
    err();
    printf(" gives %d, type %x\n", number(taken[0]), get(AL_SOURCE_TYPE));
    alSourceQueueBuffers(source, 1, taken);
    printf("queued again");
    err();
    printf(": %d queued\n", get(AL_BUFFERS_QUEUED));
    finish();
    show("all done");
    printf("unqueue: five");
    alSourceUnqueueBuffers(source, 5, taken);
    err();
    printf(", three");
    alSourceUnqueueBuffers(source, 3, taken);
    err();
    printf(" gives %d %d %d\n", number(taken[0]), number(taken[1]), number(taken[2]));
    show("empty");
    alSourceQueueBuffers(source, 2, buffers + 1);
    show("queued after the end");
    alSourcePlay(source);
    printf("playing: unqueue");
    alSourceUnqueueBuffers(source, 2, taken);
    err();
    printf("\n");
    alSourceStop(source);
    show("stopped early");
    alSourceUnqueueBuffers(source, 2, taken);
    printf("unqueue");
    err();
    printf(" gives %d %d\n", number(taken[0]), number(taken[1]));
}

static void names(void)
{
    ALuint none = 0;
    printf("unknown source: play");
    alSourcePlay(77777);
    err();
    printf(", queue");
    alSourceQueueBuffers(77777, 1, buffers + 1);
    err();
    printf(", unqueue");
    alSourceUnqueueBuffers(77777, 1, &none);
    err();
    alSourcei(source, AL_BUFFER, (ALint)buffers[1]);
    alSourcePlay(source);
    printf("\ndelete: while playing");
    alDeleteSources(1, &source);
    err();
    printf(", again");
    alDeleteSources(1, &source);
    err();
    printf(", buffers");
    alDeleteBuffers(BUFFERS, buffers);
    err();
    printf(", known %d, buffer zero", alIsBuffer(buffers[1]));
    alDeleteBuffers(1, &none);
    err();
    printf("\n");
}

int main(void)
{
    ALCdevice *device = alcOpenDevice(NULL);
    ALCcontext *context = alcCreateContext(device, NULL);
    alcMakeContextCurrent(context);
    alGenBuffers(BUFFERS, buffers);
    alGenSources(1, &source);
    data();
    for (int k = 1; k < BUFFERS; ++k) alBufferData(buffers[k], AL_FORMAT_MONO16, samples, FRAMES * 2, 44100);
    one_buffer();
    offsets();
    queue();
    names();
    alcMakeContextCurrent(NULL);
    alcDestroyContext(context);
    printf("closes %d\n", alcCloseDevice(device));
    return 0;
}
