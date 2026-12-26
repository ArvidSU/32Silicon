// sdk: 10.6
// Audio files kept in memory, in four formats: made, written, described, reopened and read, with user data chunks, then
// parsed as a stream that is asked to seek; audio file components without a component; a converter made for one maker's
// codec; and the audio format calls.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <AudioToolbox/AudioToolbox.h>
#include <AudioToolbox/AudioFileComponent.h>
#include <stdio.h>
#include <string.h>

static unsigned char memory[200000];
static SInt64 memory_size;
static OSStatus mem_read(void *client, SInt64 position, UInt32 count, void *buffer, UInt32 *actual)
{
    *actual = 0;
    if ((int)(long)client != 77) return -1;
    if (position >= memory_size) return noErr;
    if (position + count > memory_size) count = (UInt32)(memory_size - position);
    memcpy(buffer, memory + position, count);
    *actual = count;
    return noErr;
}
static OSStatus mem_write(void *client, SInt64 position, UInt32 count, const void *buffer, UInt32 *actual)
{
    if ((int)(long)client != 77 || position + count > (SInt64)sizeof(memory)) return -1;
    memcpy(memory + position, buffer, count);
    if (position + count > memory_size) memory_size = position + count;
    *actual = count;
    return noErr;
}
static SInt64 mem_size(void *client) { return memory_size; }
static OSStatus mem_resize(void *client, SInt64 size) { memory_size = size; return noErr; }

static const char *tag(UInt32 v)
{
    static char text[4][5];
    static int turn;
    char *t = text[turn++ & 3];
    for (int k = 0; k < 4; ++k) t[k] = (char)(v >> (24 - 8 * k));
    return t;
}
static void property(AudioFileID f, AudioFilePropertyID id)
{
    UInt32 size = 99, writable = 9;
    OSStatus err = AudioFileGetPropertyInfo(f, id, &size, &writable);
    union { UInt32 u[16]; UInt64 q; Float64 d; } v;
    memset(&v, 0, sizeof(v));
    printf("  %s info %d", tag(id), (int)err);
    if (!err) printf(" %d %d", (int)size, (int)writable);
    if (err || size > sizeof(v)) size = sizeof(v);
    err = AudioFileGetProperty(f, id, &size, &v);
    printf(" get %d", (int)err);
    if (!err && size == 4) printf(" %d", (int)v.u[0]);
    else if (!err && size == 8 && id == kAudioFilePropertyEstimatedDuration) printf(" %.4f", v.d);
    else if (!err && size == 8) printf(" %d", (int)v.q);
    printf("\n");
}

static int packets_seen;
static void on_property(void *user, AudioFileStreamID s, AudioFileStreamPropertyID id, UInt32 *flags) { }
static void on_packets(void *user, UInt32 bytes, UInt32 n, const void *data, AudioStreamPacketDescription *d) { packets_seen += n; }

int main(void)
{
    AudioStreamBasicDescription pcm = {22050, kAudioFormatLinearPCM, kAudioFormatFlagIsBigEndian | kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 4, 1, 4, 2, 16, 0};
    AudioStreamBasicDescription little = pcm;
    little.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    static const UInt32 types[] = {kAudioFileAIFFType, kAudioFileWAVEType, kAudioFileNextType, kAudioFileCAFType};
    static SInt16 sound[8820];
    for (int k = 0; k < 8820; ++k) sound[k] = (SInt16)(k * 3);
    for (int t = 0; t < 4; ++t) {
        AudioFileID f = NULL;
        memory_size = 0;
        OSStatus err = AudioFileInitializeWithCallbacks((void *)77, mem_read, mem_write, mem_size, mem_resize, types[t], types[t] == kAudioFileWAVEType ? &little : &pcm, 0, &f);
        printf("%s file %d made %d", tag(types[t]), f != NULL, (int)err);
        UInt32 n = 2000, bytes = 8000;
        err = AudioFileWritePackets(f, false, bytes, NULL, 0, &n, sound);
        printf(" packets %d %d", (int)err, (int)n);
        bytes = 400;
        err = AudioFileWriteBytes(f, false, 8000, &bytes, sound);
        printf(" bytes %d %d", (int)err, (int)bytes);
        UInt32 text = types[t] == kAudioFileAIFFType ? 'ANNO' : types[t] == kAudioFileWAVEType ? 'note' : 'user', size = 0, count = 0;
        err = AudioFileSetUserData(f, text, 0, 12, "twelve bytes");
        printf(" user data %d", (int)err);
        err = AudioFileCountUserData(f, text, &count);
        printf(" count %d %d", (int)err, err ? 0 : (int)count);
        err = AudioFileGetUserDataSize(f, text, 0, &size);
        printf(" size %d %d", (int)err, err ? 0 : (int)size);
        char back[40] = "";
        size = sizeof(back);
        err = AudioFileGetUserData(f, text, 0, &size, back);
        printf(" get %d %s\n", (int)err, back);
        static const UInt32 ids[] = {kAudioFilePropertyFileFormat, kAudioFilePropertyDataFormat, kAudioFilePropertyIsOptimized, kAudioFilePropertyAudioDataByteCount, kAudioFilePropertyAudioDataPacketCount, kAudioFilePropertyMaximumPacketSize, kAudioFilePropertyDataOffset, kAudioFilePropertyPacketSizeUpperBound, kAudioFilePropertyEstimatedDuration, kAudioFilePropertyBitRate, 'junk'};
        for (int k = 0; k < 11; ++k) property(f, ids[k]);
        UInt32 defer = 1;
        printf(" defer %d", (int)AudioFileSetProperty(f, kAudioFilePropertyDeferSizeUpdates, 4, &defer));
        printf(" remove %d", (int)AudioFileRemoveUserData(f, text, 0));
        count = 9;
        err = AudioFileCountUserData(f, text, &count);
        printf(" left %d %d", (int)err, err ? 0 : (int)count);
        printf(" optimize %d close %d size %d\n", (int)AudioFileOptimize(f), (int)AudioFileClose(f), (int)memory_size);

        err = AudioFileOpenWithCallbacks((void *)77, mem_read, mem_write, mem_size, mem_resize, 0, &f);
        AudioStreamBasicDescription got;
        memset(&got, 0, sizeof(got));
        size = sizeof(got);
        OSStatus format = AudioFileGetProperty(f, kAudioFilePropertyDataFormat, &size, &got);
        printf(" open %d format %d %.0f %s %x %d channels %d bits", (int)err, (int)format, got.mSampleRate, tag(got.mFormatID), (int)got.mFormatFlags, (int)got.mChannelsPerFrame, (int)got.mBitsPerChannel);
        SInt16 some[8] = {0};
        n = 4, bytes = sizeof(some);
        err = AudioFileReadPackets(f, false, &bytes, NULL, 100, &n, some);
        printf(" read %d %d %d %d", (int)err, (int)n, (int)bytes, some[0]);
        n = 4, bytes = sizeof(some);
        err = AudioFileReadPacketData(f, false, &bytes, NULL, 2098, &n, some);
        printf(" end %d %d %d", (int)err, (int)n, (int)bytes);
        n = 4, bytes = sizeof(some);
        err = AudioFileReadPackets(f, false, &bytes, NULL, 5000, &n, some);
        printf(" past %d %d", (int)err, (int)n);
        bytes = 6;
        err = AudioFileReadBytes(f, false, 8000, &bytes, some);
        printf(" bytes %d %d %d %d\n", (int)err, (int)bytes, some[0], some[1]);
        AudioFileClose(f);

        AudioFileStreamID stream = NULL;
        err = AudioFileStreamOpen(NULL, on_property, on_packets, types[t], &stream);
        printf(" stream %d", (int)err);
        packets_seen = 0;
        err = AudioFileStreamParseBytes(stream, (UInt32)memory_size / 2, memory, 0);
        printf(" parse %d some %d", (int)err, packets_seen > 0);
        SInt64 at = -1;
        UInt32 flags = 9;
        err = AudioFileStreamSeek(stream, 50, &at, &flags);
        printf(" seek %d", (int)err);
        if (!err) printf(" %d %d", (int)at, (int)flags);
        printf(" set %d", (int)AudioFileStreamSetProperty(stream, 'junk', 4, &flags));
        printf(" close %d\n", (int)AudioFileStreamClose(stream));
    }

    UInt32 one = 1, room = 4;
    AudioStreamPacketDescription d;
    printf("no component %d %d", (int)AudioFileComponentOptimize(NULL), (int)AudioFileComponentCloseFile(NULL));
    printf(" %d %d", (int)AudioFileComponentReadBytes(NULL, false, 0, &room, memory), (int)AudioFileComponentWriteBytes(NULL, false, 0, &room, memory));
    printf(" %d %d", (int)AudioFileComponentReadPackets(NULL, false, &room, &d, 0, &one, memory), (int)AudioFileComponentReadPacketData(NULL, false, &room, &d, 0, &one, memory));
    printf(" %d %d", (int)AudioFileComponentWritePackets(NULL, false, 4, NULL, 0, &one, memory), (int)AudioFileComponentSetProperty(NULL, 'junk', 4, &one));
    printf(" %d %d", (int)AudioFileComponentGetProperty(NULL, 'junk', &room, &one), (int)AudioFileComponentCountUserData(NULL, 'junk', &one));
    printf(" %d %d", (int)AudioFileComponentGetUserData(NULL, 'junk', 0, &room, &one), (int)AudioFileComponentGetUserDataSize(NULL, 'junk', 0, &room));
    printf(" %d %d", (int)AudioFileComponentSetUserData(NULL, 'junk', 0, 4, &one), (int)AudioFileComponentRemoveUserData(NULL, 'junk', 0));
    printf(" %d %d\n", (int)AudioFileComponentOpenWithCallbacks(NULL, NULL, mem_read, NULL, mem_size, NULL), (int)AudioFileComponentInitializeWithCallbacks(NULL, NULL, mem_read, mem_write, mem_size, mem_resize, kAudioFileAIFFType, &pcm, 0));

    AudioStreamBasicDescription ima = {22050, kAudioFormatAppleIMA4, 0, 0, 64, 0, 2, 0, 0};
    AudioClassDescription maker[2] = {{kAudioEncoderComponentType, kAudioFormatAppleIMA4, 'appl'}, {kAudioEncoderComponentType, kAudioFormatAppleIMA4, 'none'}};
    AudioConverterRef conv = NULL;
    printf("fill in %d", (int)({ UInt32 size = sizeof(ima); AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, &size, &ima); }));
    printf(" packet %d bytes %d frames", (int)ima.mBytesPerPacket, (int)ima.mFramesPerPacket);
    OSStatus err = AudioConverterNewSpecific(&little, &ima, 1, maker, &conv);
    printf(" specific %d %d", (int)err, conv != NULL);
    if (conv) {
        UInt32 most = 0, size = 4;
        err = AudioConverterGetProperty(conv, kAudioConverterPropertyMaximumOutputPacketSize, &size, &most);
        printf(" most %d %d dispose %d", (int)err, (int)most, (int)AudioConverterDispose(conv));
    }
    conv = NULL;
    err = AudioConverterNewSpecific(&little, &ima, 1, maker + 1, &conv);
    printf(" another maker %d %d\n", (int)err, conv != NULL);
    UInt32 size = 99;
    static const UInt32 facts[] = {kAudioFormatProperty_EncodeFormatIDs, kAudioFormatProperty_FormatInfo, kAudioFormatProperty_FormatName, 'junk'};
    for (int k = 0; k < 4; ++k) {
        size = 99;
        err = AudioFormatGetPropertyInfo(facts[k], k == 2 ? sizeof(ima) : 0, k == 2 ? &ima : NULL, &size);
        printf(" %s %d %d", tag(facts[k]), (int)err, k ? (int)size : size % 4 == 0 && size > 4);
    }
    CFStringRef name = NULL;
    size = 4;
    err = AudioFormatGetProperty(kAudioFormatProperty_FormatName, sizeof(ima), &ima, &size, &name);
    char text[100] = "";
    if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf(" name %d %s\n", (int)err, text);
    return 0;
}
