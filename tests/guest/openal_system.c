#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <stdio.h>

int main(void)
{
    ALCdevice *device = alcOpenDevice(NULL);
    printf("device %d\n", device != NULL);
    ALCcontext *context = alcCreateContext(device, NULL);
    printf("context %d, current %d, same device %d\n", context != NULL, alcMakeContextCurrent(context),
           alcGetContextsDevice(context) == device);
    ALuint buffers[2] = {0, 0}, source = 0;
    alGenBuffers(2, buffers);
    alGenSources(1, &source);
    printf("names %d\n", buffers[0] && buffers[1] && buffers[0] != buffers[1] && source);
    short pcm[64] = {0};
    alBufferData(buffers[0], AL_FORMAT_MONO16, pcm, sizeof(pcm), 22050);
    ALint size = 0;
    alGetBufferi(buffers[0], AL_SIZE, &size);
    printf("buffer size %d\n", size);
    alListenerf(AL_GAIN, 1.0f);
    ALfloat gain = -1;
    alGetListenerf(AL_GAIN, &gain);
    printf("listener gain %.1f, vendor %d\n", gain, alGetString(AL_VENDOR) != NULL);
    alDeleteSources(1, &source);
    alDeleteBuffers(2, buffers);
    alcMakeContextCurrent(NULL);
    alcDestroyContext(context);
    printf("closed %d\n", alcCloseDevice(device));
    return 0;
}
