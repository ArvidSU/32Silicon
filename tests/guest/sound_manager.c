#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "audio_check.h"

#pragma pack(push, 2)
typedef struct {
    uint16_t cmd;
    int16_t param1;
    int32_t param2;
} SndCommand;

typedef struct SndChannel SndChannel;
typedef void (*SndCallBackProc)(SndChannel *chan, SndCommand *cmd);
struct SndChannel {
    SndChannel *nextChan;
    void *firstMod;
    SndCallBackProc callBack;
    long userInfo;
    long wait;
    SndCommand cmdInProgress;
    short flags;
    short qLength;
    short qHead;
    short qTail;
    SndCommand queue[128];
};

typedef struct {
    char *samplePtr;
    uint32_t numChannels;
    uint32_t sampleRate;
    uint32_t loopStart;
    uint32_t loopEnd;
    uint8_t encode;
    uint8_t baseFrequency;
    uint32_t numFrames;
    uint8_t AIFFSampleRate[10];
    char *markerChunk;
    uint32_t format;
    uint32_t futureUse2;
    void *stateVars;
    void *leftOverSamples;
    short compressionID;
    uint16_t packetSize;
    uint16_t snthID;
    uint16_t sampleSize;
    uint8_t sampleArea[1];
} CmpSoundHeader;

typedef struct {
    char *samplePtr;
    uint32_t length;
    uint32_t sampleRate;
    uint32_t loopStart;
    uint32_t loopEnd;
    uint8_t encode;
    uint8_t baseFrequency;
    uint8_t sampleArea[1];
} SoundHeader;

typedef struct {
    long recordSize;
    uint32_t format;
    short compressionID;
    uint16_t samplesPerPacket;
    uint16_t bytesPerPacket;
    uint16_t bytesPerFrame;
    uint16_t bytesPerSample;
    uint16_t futureUse1;
} CompressionInfo;

typedef struct {
    uint32_t scStartTime;
    uint32_t scEndTime;
    uint32_t scCurrentTime;
    uint8_t scChannelBusy;
    uint8_t scChannelDisposed;
    uint8_t scChannelPaused;
    uint8_t scUnused;
    uint32_t scChannelAttributes;
    long scCPULoad;
} SCStatus;
#pragma pack(pop)

_Static_assert(sizeof(SndChannel) == 1060, "SndChannel");
_Static_assert(sizeof(CmpSoundHeader) == 66, "CmpSoundHeader");
_Static_assert(sizeof(SCStatus) == 24, "SCStatus");

typedef SndCallBackProc SndCallBackUPP;
SndCallBackUPP NewSndCallBackUPP(SndCallBackProc proc);
void DisposeSndCallBackUPP(SndCallBackUPP upp);
short SndNewChannel(SndChannel **chan, short synth, long init, SndCallBackUPP callback);
short SndDisposeChannel(SndChannel *chan, unsigned char quietNow);
short SndDoCommand(SndChannel *chan, const SndCommand *cmd, unsigned char noWait);
short SndDoImmediate(SndChannel *chan, const SndCommand *cmd);
short SndChannelStatus(SndChannel *chan, short length, SCStatus *status);
uint32_t SndSoundManagerVersion(void);
short GetDefaultOutputVolume(long *level);
short SetDefaultOutputVolume(long level);
short GetCompressionInfo(short compressionID, uint32_t format, short numChannels, short sampleSize,
                         CompressionInfo *info);
short SPBOpenDevice(const unsigned char *name, short permission, long *refnum);

enum {
    callBackCmd = 13, quietCmd = 3, flushCmd = 4, ampCmd = 43, getAmpCmd = 45, volumeCmd = 46, bufferCmd = 81,
    waitCmd = 10, sampledSynth = 5, initStereo = 0xc0, fixedCompression = -1, FRAMES = 2048,
};

#define FOURCC(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

static short buffers[2][FRAMES * 2];
static CmpSoundHeader headers[2];
static double phase;
static volatile int callbacks;
static volatile int wrong_channel;
static volatile int stop_refilling;
static SndChannel *stream;

static void fill(int which)
{
    for (int i = 0; i < FRAMES; ++i) {
        short v = (short)lrint(16384 * sin(phase));
        buffers[which][2 * i] = v;
        buffers[which][2 * i + 1] = (short)-v;
        phase = fmod(phase + 2 * M_PI * 440 / 22050, 2 * M_PI);
    }
}

static void queue_buffer(SndChannel *chan, int which)
{
    SndCommand play = {bufferCmd, 0, (int32_t)(intptr_t)&headers[which]};
    SndCommand done = {callBackCmd, 7, which};
    SndDoCommand(chan, &play, 1);
    SndDoCommand(chan, &done, 1);
}

static void refill(SndChannel *chan, SndCommand *cmd)
{
    if (chan != stream || cmd->cmd != callBackCmd || cmd->param1 != 7) {
        ++wrong_channel;
        return;
    }
    ++callbacks;
    if (stop_refilling) return;
    fill(cmd->param2);
    queue_buffer(chan, cmd->param2);
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    uint32_t version = SndSoundManagerVersion();
    printf("sound manager version 3 or later: %s\n", (version >> 24) >= 3 ? "yes" : "no");
    CompressionInfo info;
    memset(&info, 0xee, sizeof(info));
    short s = GetCompressionInfo(fixedCompression, FOURCC('t', 'w', 'o', 's'), 2, 16, &info);
    printf("compression info: %d record %ld packet %u frame %u sample %u spp %u\n", s, info.recordSize,
           info.bytesPerPacket, info.bytesPerFrame, info.bytesPerSample, info.samplesPerPacket);
    long level = 0;
    GetDefaultOutputVolume(&level);
    printf("default output volume: 0x%08lx\n", level);
    long refnum = 99;
    s = SPBOpenDevice((const unsigned char *)"\0", 1, &refnum);
    printf("sound input: %d\n", s);

    SndCallBackUPP upp = NewSndCallBackUPP(refill);
    printf("callback upp is the proc: %s\n", upp == refill ? "yes" : "no");
    s = SndNewChannel(&stream, sampledSynth, initStereo, upp);
    printf("new channel: %d, queue length %d, head %d\n", s, stream ? stream->qLength : -1, stream ? stream->qHead : 9);
    for (int k = 0; k < 2; ++k) {
        memset(&headers[k], 0, sizeof(headers[k]));
        headers[k].samplePtr = (char *)buffers[k];
        headers[k].numChannels = 2;
        headers[k].sampleRate = 22050u << 16;
        headers[k].encode = 0xfe;
        headers[k].baseFrequency = 60;
        headers[k].numFrames = FRAMES;
        headers[k].format = FOURCC('N', 'O', 'N', 'E');
        headers[k].compressionID = fixedCompression;
        headers[k].sampleSize = 16;
        fill(k);
    }
    queue_buffer(stream, 0);
    queue_buffer(stream, 1);
    for (int k = 0; k < 400 && callbacks < 12; ++k) usleep(10000);
    printf("double buffering kept going: %s, wrong callbacks %d\n", callbacks >= 12 ? "yes" : "no", wrong_channel);
    SCStatus status;
    memset(&status, 0, sizeof(status));
    for (int k = 0; k < 100; ++k, usleep(10000)) {
        s = SndChannelStatus(stream, sizeof(status), &status);
        if (status.scChannelBusy) break;
    }
    printf("status: %d busy %d paused %d\n", s, status.scChannelBusy, status.scChannelPaused);
    SndCommand amp = {getAmpCmd, 0, 0};
    short amplitude = 0;
    amp.param2 = (int32_t)(intptr_t)&amplitude;
    SndDoImmediate(stream, &amp);
    printf("amplitude: %d\n", amplitude);
    stop_refilling = 1;
    usleep(150000);
    SndCommand quiet = {quietCmd, 0, 0}, flush = {flushCmd, 0, 0};
    s = SndDoImmediate(stream, &flush);
    printf("flush: %d\n", s);
    s = SndDoImmediate(stream, &quiet);
    printf("quiet: %d\n", s);
    usleep(50000);
    memset(&status, 0, sizeof(status));
    SndChannelStatus(stream, sizeof(status), &status);
    printf("idle after quiet: %s\n", status.scChannelBusy ? "no" : "yes");
    s = SndDisposeChannel(stream, 1);
    printf("dispose: %d\n", s);

    static unsigned char bytes[11025];
    for (int i = 0; i < 11025; ++i) bytes[i] = (unsigned char)lrint(128 + 127 * sin(2 * M_PI * 300 * i / 11025.0));
    static SoundHeader header;
    header.samplePtr = (char *)bytes;
    header.length = sizeof(bytes);
    header.sampleRate = 11025u << 16;
    header.encode = 0;
    header.baseFrequency = 60;
    SndChannel *mono = NULL;
    s = SndNewChannel(&mono, sampledSynth, 0, NULL);
    printf("mono channel: %d\n", s);
    SndCommand set_amp = {ampCmd, 128, 0};
    SndDoCommand(mono, &set_amp, 0);
    SndCommand wait = {waitCmd, 100, 0};
    SndDoCommand(mono, &wait, 0);
    SndCommand play = {bufferCmd, 0, (int32_t)(intptr_t)&header};
    s = SndDoCommand(mono, &play, 0);
    printf("queue 8-bit sound: %d\n", s);
    s = SndDisposeChannel(mono, 0);
    printf("dispose after it played: %d\n", s);
    DisposeSndCallBackUPP(upp);

    audio_check_capture_tap(1, 440, 0.5, 1);
    audio_check_capture_tap(2, 300, 0.5, 0);
    return 0;
}
