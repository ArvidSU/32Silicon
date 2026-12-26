// sdk: 10.6
// The two generator units that play what a program schedules: AUAudioFilePlayer with a region of a sound file, and
// AUScheduledSoundPlayer with slices of samples. The units are rendered by the program itself, so nothing is played.
// The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreServices/CoreServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { BLOCK = 512, FRAMES = 4096 };

static char path[256];
static SInt16 written[FRAMES * 2];
static Float32 left[BLOCK], right[BLOCK], all[FRAMES * 2];
static volatile int file_calls, file_right, slice_calls, slice_right;
static OSStatus file_result = 99;
static UInt32 slice_flags;
static ScheduledAudioFileRegion region;
static ScheduledAudioSlice slices[2];

static AudioUnit make(OSType subtype)
{
    AudioComponentDescription d = {kAudioUnitType_Generator, subtype, kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent c = AudioComponentFindNext(NULL, &d);
    AudioUnit unit = NULL;
    if (c) AudioComponentInstanceNew(c, &unit);
    return unit;
}

static void info(AudioUnit unit, const char *label, AudioUnitPropertyID id)
{
    UInt32 size = 77;
    Boolean writable = 9;
    OSStatus s = AudioUnitGetPropertyInfo(unit, id, kAudioUnitScope_Global, 0, &size, &writable);
    printf("  %s: %d", label, (int)s);
    if (!s) printf(" %u bytes%s", (unsigned)size, writable ? " writable" : "");
    unsigned char data[256];
    memset(data, 0, sizeof(data));
    size = sizeof(data);
    printf(", get %d\n", (int)AudioUnitGetProperty(unit, id, kAudioUnitScope_Global, 0, data, &size));
}

static OSStatus start(AudioUnit unit)
{
    AudioTimeStamp now;
    memset(&now, 0, sizeof(now));
    now.mFlags = kAudioTimeStampSampleTimeValid;
    now.mSampleTime = -1;
    return AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduleStartTimeStamp, kAudioUnitScope_Global, 0, &now,
                                sizeof(now));
}

static double play_time(AudioUnit unit)
{
    AudioTimeStamp now;
    UInt32 size = sizeof(now);
    memset(&now, 0, sizeof(now));
    AudioUnitGetProperty(unit, kAudioUnitProperty_CurrentPlayTime, kAudioUnitScope_Global, 0, &now, &size);
    return now.mSampleTime;
}

static OSStatus render(AudioUnit unit, UInt32 frames, Float64 *at, Float32 *out)
{
    OSStatus s = noErr;
    for (UInt32 done = 0; !s && done < frames; done += BLOCK) {
        struct {
            UInt32 count;
            AudioBuffer buffers[2];
        } l = {2, {{1, sizeof(left), left}, {1, sizeof(right), right}}};
        AudioUnitRenderActionFlags flags = 0;
        AudioTimeStamp time;
        memset(&time, 0, sizeof(time));
        time.mFlags = kAudioTimeStampSampleTimeValid;
        time.mSampleTime = *at;
        s = AudioUnitRender(unit, &flags, &time, 0, BLOCK, (AudioBufferList *)&l);
        memcpy(out + done, l.buffers[0].mData, sizeof(left));
        *at += BLOCK;
    }
    return s;
}

static int first_sound(const Float32 *data, int count)
{
    for (int k = 0; k < count; ++k)
        if (fabsf(data[k]) > 0.0001f) return k;
    return -1;
}

static void region_done(void *user, ScheduledAudioFileRegion *r, OSStatus result)
{
    ++file_calls;
    file_right = user == (void *)0x1234 && r && r->mStartFrame == 1000 && r->mFramesToPlay == 2000;
    file_result = result;
}

static void slice_done(void *user, ScheduledAudioSlice *slice)
{
    int which = (int)(long)user;
    ++slice_calls;
    if (which >= 0 && which < 2 && slice == &slices[which]) ++slice_right;
    slice_flags = slice->mFlags;
}

static CFURLRef sound_file(void)
{
    snprintf(path, sizeof(path), "/tmp/audio_players_%d.aif", (int)getpid());
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    AudioStreamBasicDescription d = {44100, kAudioFormatLinearPCM,
                                     kAudioFormatFlagIsBigEndian | kAudioFormatFlagIsSignedInteger |
                                         kAudioFormatFlagIsPacked,
                                     4, 1, 4, 2, 16, 0};
    for (int k = 0; k < FRAMES; ++k) {
        written[2 * k] = (SInt16)CFSwapInt16HostToBig((UInt16)(SInt16)(k * 4));
        written[2 * k + 1] = (SInt16)CFSwapInt16HostToBig((UInt16)(SInt16)(k * -4));
    }
    AudioFileID file = NULL;
    UInt32 packets = FRAMES;
    AudioFileCreateWithURL(url, kAudioFileAIFFType, &d, kAudioFileFlags_EraseFile, &file);
    AudioFileWritePackets(file, false, sizeof(written), NULL, 0, &packets, written);
    AudioFileClose(file);
    return url;
}

static void file_player(void)
{
    CFURLRef url = sound_file();
    AudioFileID file = NULL;
    AudioUnit unit = make(kAudioUnitSubType_AudioFilePlayer);
    Float64 at = 0;
    printf("file player: %d, open %d, initialize %d\n", unit != NULL,
           (int)AudioFileOpenURL(url, kAudioFileReadPermission, 0, &file), (int)AudioUnitInitialize(unit));
    info(unit, "file IDs", kAudioUnitProperty_ScheduledFileIDs);
    info(unit, "region", kAudioUnitProperty_ScheduledFileRegion);
    info(unit, "prime", kAudioUnitProperty_ScheduledFilePrime);
    info(unit, "start time", kAudioUnitProperty_ScheduleStartTimeStamp);
    info(unit, "play time", kAudioUnitProperty_CurrentPlayTime);
    region.mTimeStamp.mFlags = kAudioTimeStampSampleTimeValid;
    region.mTimeStamp.mSampleTime = 100;
    region.mCompletionProc = region_done;
    region.mCompletionProcUserData = (void *)0x1234;
    region.mAudioFile = file;
    region.mStartFrame = 1000;
    region.mFramesToPlay = 2000;
    region.mLoopCount = 0;
    printf("a region before its file: %s\n",
           AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFileRegion, kAudioUnitScope_Global, 0, &region,
                                sizeof(region))
               ? "refused"
               : "taken");
    AudioUnitReset(unit, kAudioUnitScope_Global, 0);
    printf("schedule: file %d", (int)AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFileIDs,
                                                          kAudioUnitScope_Global, 0, &file, sizeof(file)));
    printf(", region %d", (int)AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFileRegion,
                                                    kAudioUnitScope_Global, 0, &region, sizeof(region)));
    UInt32 prime = 0;
    printf(", prime %d", (int)AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFilePrime,
                                                   kAudioUnitScope_Global, 0, &prime, sizeof(prime)));
    printf(", time before the start %.0f", play_time(unit));
    printf(", start %d\n", (int)start(unit));
    printf("render %d", (int)render(unit, FRAMES, &at, all));
    printf(", time %.0f, sound from %d", play_time(unit), first_sound(all, FRAMES));
    printf(", first samples %.0f %.0f", all[100] * 32768, all[101] * 32768);
    printf(", last %.0f, then %.0f\n", all[2099] * 32768, all[2100] * 32768);
    for (int k = 0; k < 200 && !file_calls; ++k) usleep(10000);
    printf("completion: called %d, with the region %d, result %d\n", file_calls, file_right, (int)file_result);
    AudioUnitReset(unit, kAudioUnitScope_Global, 0);
    region.mTimeStamp.mSampleTime = 0;
    region.mFramesToPlay = 600;
    region.mLoopCount = 1;
    region.mCompletionProc = NULL;
    AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFileRegion, kAudioUnitScope_Global, 0, &region,
                         sizeof(region));
    AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduledFilePrime, kAudioUnitScope_Global, 0, &prime, sizeof(prime));
    start(unit);
    printf("played twice: %d", (int)render(unit, FRAMES, &at, all));
    printf(", %.0f %.0f, again %.0f %.0f, then %.0f\n", all[0] * 32768, all[599] * 32768, all[600] * 32768,
           all[1199] * 32768, all[1200] * 32768);
    AudioUnitUninitialize(unit);
    AudioComponentInstanceDispose(unit);
    AudioFileClose(file);
    CFRelease(url);
    unlink(path);
}

static void slice_player(void)
{
    static Float32 data[2][2][1000];
    static struct {
        UInt32 count;
        AudioBuffer buffers[2];
    } lists[2];
    AudioUnit unit = make(kAudioUnitSubType_ScheduledSoundPlayer);
    Float64 at = 0;
    printf("slice player: %d, initialize %d\n", unit != NULL, (int)AudioUnitInitialize(unit));
    info(unit, "slice", kAudioUnitProperty_ScheduleAudioSlice);
    info(unit, "start time", kAudioUnitProperty_ScheduleStartTimeStamp);
    info(unit, "file IDs", kAudioUnitProperty_ScheduledFileIDs);
    for (int n = 0; n < 2; ++n) {
        for (int k = 0; k < 1000; ++k) {
            data[n][0][k] = 0.25f * (n + 1);
            data[n][1][k] = -0.25f * (n + 1);
        }
        lists[n].count = 2;
        for (int k = 0; k < 2; ++k) {
            lists[n].buffers[k].mNumberChannels = 1;
            lists[n].buffers[k].mDataByteSize = sizeof(data[n][k]);
            lists[n].buffers[k].mData = data[n][k];
        }
        slices[n].mTimeStamp.mFlags = kAudioTimeStampSampleTimeValid;
        slices[n].mTimeStamp.mSampleTime = 200 + n * 1500;
        slices[n].mCompletionProc = slice_done;
        slices[n].mCompletionProcUserData = (void *)(long)n;
        slices[n].mNumberFrames = 1000;
        slices[n].mBufferList = (AudioBufferList *)&lists[n];
        printf("schedule slice %d: %d\n", n,
               (int)AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduleAudioSlice, kAudioUnitScope_Global, 0,
                                         &slices[n], sizeof(slices[n])));
    }
    printf("start %d", (int)start(unit));
    printf(", render %d", (int)render(unit, FRAMES, &at, all));
    printf(": %.2f %.2f %.2f %.2f %.2f %.2f\n", all[199], all[200], all[1199], all[1200], all[1700], all[2700]);
    for (int k = 0; k < 200 && slice_calls < 2; ++k) usleep(10000);
    printf("completion: called %d, with its slice %d, flags %x %x\n", slice_calls, slice_right,
           (unsigned)slices[0].mFlags, (unsigned)slice_flags);
    slices[0].mFlags = 0;
    slices[0].mTimeStamp.mSampleTime = 100000;
    AudioUnitSetProperty(unit, kAudioUnitProperty_ScheduleAudioSlice, kAudioUnitScope_Global, 0, &slices[0],
                         sizeof(slices[0]));
    printf("reset with a slice waiting: %d", (int)AudioUnitReset(unit, kAudioUnitScope_Global, 0));
    for (int k = 0; k < 20 && slice_calls < 3; ++k) usleep(10000);
    printf(", called %d, flags %x\n", slice_calls, (unsigned)slices[0].mFlags);
    AudioUnitUninitialize(unit);
    AudioComponentInstanceDispose(unit);
}

int main(void)
{
    file_player();
    slice_player();
    return 0;
}
