#include <AudioToolbox/AudioToolbox.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

static AudioStreamBasicDescription pcm(double rate, UInt32 channels, int is_float)
{
    AudioStreamBasicDescription f = {0};
    f.mSampleRate = rate;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = (is_float ? kAudioFormatFlagIsFloat : kAudioFormatFlagIsSignedInteger) | kAudioFormatFlagIsPacked;
    f.mBitsPerChannel = is_float ? 32 : 16;
    f.mChannelsPerFrame = channels;
    f.mFramesPerPacket = 1;
    f.mBytesPerFrame = f.mBytesPerPacket = channels * f.mBitsPerChannel / 8;
    return f;
}

static short source[22050 * 2];
static unsigned source_pos;
static unsigned input_calls;
static AudioConverterRef seen_converter;

static OSStatus complex_input(AudioConverterRef converter, UInt32 *packets, AudioBufferList *io,
                              AudioStreamPacketDescription **descriptions, void *user)
{
    if (user != (void *)0x5150 || io->mNumberBuffers != 1) return -50;
    seen_converter = converter;
    ++input_calls;
    unsigned left = 22050 - source_pos;
    if (!left) {
        *packets = 0;
        return 'done';
    }
    if (*packets > left) *packets = left;
    if (*packets > 256) *packets = 256;
    io->mBuffers[0].mData = source + source_pos * 2;
    io->mBuffers[0].mDataByteSize = *packets * 4;
    io->mBuffers[0].mNumberChannels = 2;
    source_pos += *packets;
    return noErr;
}

static short mono[1000];
static unsigned mono_pos;

static OSStatus simple_input(AudioConverterRef converter, UInt32 *size, void **data, void *user)
{
    unsigned left = (1000 - mono_pos) * 2;
    if (!left) {
        *size = 0;
        *data = NULL;
        return noErr;
    }
    if (*size > left) *size = left;
    if (*size > 300) *size = 300;
    *data = mono + mono_pos;
    mono_pos += *size / 2;
    return noErr;
}

struct memory_file {
    unsigned char *bytes;
    unsigned size;
    unsigned reads;
};

static OSStatus file_read(void *client, SInt64 position, UInt32 count, void *buffer, UInt32 *actual)
{
    struct memory_file *f = client;
    ++f->reads;
    if (position >= f->size) {
        *actual = 0;
        return kAudioFileEndOfFileError;
    }
    if (position + count > f->size) count = f->size - (UInt32)position;
    memcpy(buffer, f->bytes + position, count);
    *actual = count;
    return noErr;
}

static SInt64 file_size(void *client)
{
    return ((struct memory_file *)client)->size;
}

static void put32(unsigned char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static unsigned char wav[44 + 8000 * 2];

int main(void)
{
    for (int i = 0; i < 22050; ++i) {
        short v = (short)lrint(16384 * sin(2 * M_PI * 1000.0 * i / 22050.0));
        source[2 * i] = v;
        source[2 * i + 1] = (short)-v;
    }
    AudioStreamBasicDescription in = pcm(22050, 2, 0), out = pcm(44100, 2, 1);
    AudioConverterRef converter = NULL;
    OSStatus s = AudioConverterNew(&in, &out, &converter);
    printf("new: %d\n", (int)s);
    AudioStreamBasicDescription current;
    UInt32 size = sizeof(current);
    s = AudioConverterGetProperty(converter, kAudioConverterCurrentOutputStreamDescription, &size, &current);
    printf("output description: %d %.0f %u\n", (int)s, current.mSampleRate, (unsigned)size);

    static float output[44100 * 2 + 64];
    unsigned produced = 0;
    for (;;) {
        UInt32 packets = 1024;
        AudioBufferList list = {1, {{2, packets * 8, output + produced * 2}}};
        s = AudioConverterFillComplexBuffer(converter, complex_input, (void *)0x5150, &packets, &list, NULL);
        produced += packets;
        if (s || !packets || produced + 1024 > 44100) break;
    }
    printf("fill complex: %s, %s\n", s == noErr || s == 'done' ? "ended" : "failed",
           produced >= 44000 ? "full second" : "short");
    printf("input proc saw the converter: %s, called often: %s\n", seen_converter == converter ? "yes" : "no",
           input_calls > 50 ? "yes" : "no");
    double peak = 0, dot = 0;
    unsigned crossings = 0;
    for (unsigned i = 2000; i < produced; ++i) {
        float a = output[2 * i];
        if (fabs(a) > peak) peak = fabs(a);
        dot += a * output[2 * i + 1];
        if ((output[2 * (i - 1)] < 0) != (a < 0)) ++crossings;
    }
    double hz = crossings / 2.0 / ((produced - 2000) / 44100.0);
    printf("resampled peak near 0.5: %s\n", fabs(peak - 0.5) < 0.02 ? "yes" : "no");
    printf("resampled frequency near 1000 Hz: %s\n", fabs(hz - 1000) < 10 ? "yes" : "no");
    printf("channels kept apart: %s\n", dot < 0 ? "yes" : "no");
    s = AudioConverterReset(converter);
    printf("reset: %d\n", (int)s);
    s = AudioConverterDispose(converter);
    printf("dispose: %d\n", (int)s);

    AudioStreamBasicDescription in2 = pcm(44100, 1, 0), out2 = pcm(44100, 1, 1);
    s = AudioConverterNew(&in2, &out2, &converter);
    short samples[4] = {16384, -32768, 0, 8192};
    float floats[4] = {0};
    size = sizeof(floats);
    s = AudioConverterConvertBuffer(converter, sizeof(samples), samples, &size, floats);
    printf("convert buffer: %d size %u values %.4f %.4f %.4f %.4f\n", (int)s, (unsigned)size, floats[0], floats[1],
           floats[2], floats[3]);
    for (int i = 0; i < 1000; ++i) mono[i] = (short)(i * 32);
    static float mono_out[1000];
    size = sizeof(mono_out);
    s = AudioConverterFillBuffer(converter, simple_input, NULL, &size, mono_out);
    int exact = 1;
    for (int i = 0; i < 1000; ++i) exact &= fabsf(mono_out[i] - i * 32 / 32768.0f) < 1e-6f;
    printf("fill buffer: %d size %u exact %s\n", (int)s, (unsigned)size, exact ? "yes" : "no");
    AudioConverterDispose(converter);

    memcpy(wav, "RIFF", 4);
    put32(wav + 4, sizeof(wav) - 8);
    memcpy(wav + 8, "WAVEfmt ", 8);
    put32(wav + 16, 16);
    wav[20] = 1;
    wav[22] = 1;
    put32(wav + 24, 22050);
    put32(wav + 28, 44100);
    wav[32] = 2;
    wav[34] = 16;
    memcpy(wav + 36, "data", 4);
    put32(wav + 40, 8000 * 2);
    for (int i = 0; i < 8000; ++i) {
        short v = (short)(i % 200 * 100 - 10000);
        wav[44 + 2 * i] = v & 0xff;
        wav[45 + 2 * i] = (v >> 8) & 0xff;
    }
    struct memory_file mf = {wav, sizeof(wav), 0};
    AudioFileID file = NULL;
    s = AudioFileOpenWithCallbacks(&mf, file_read, NULL, file_size, NULL, kAudioFileWAVEType, &file);
    printf("open with callbacks: %d, reads happened: %s\n", (int)s, mf.reads ? "yes" : "no");
    AudioStreamBasicDescription file_format;
    size = sizeof(file_format);
    s = AudioFileGetProperty(file, kAudioFilePropertyDataFormat, &size, &file_format);
    printf("file format: %d %.0f Hz %u ch %u bits\n", (int)s, file_format.mSampleRate,
           (unsigned)file_format.mChannelsPerFrame, (unsigned)file_format.mBitsPerChannel);
    UInt64 packets64 = 0;
    size = sizeof(packets64);
    s = AudioFileGetProperty(file, kAudioFilePropertyAudioDataPacketCount, &size, &packets64);
    printf("packet count: %d %llu\n", (int)s, (unsigned long long)packets64);
    short first[4];
    UInt32 bytes = sizeof(first);
    s = AudioFileReadBytes(file, false, 2, &bytes, first);
    printf("read bytes: %d %u %d %d\n", (int)s, (unsigned)bytes, first[0], first[3]);
    short packet_data[10];
    UInt32 packet_bytes = sizeof(packet_data), packet_count = 10;
    s = AudioFileReadPacketData(file, false, &packet_bytes, NULL, 195, &packet_count, packet_data);
    printf("read packets: %d %u packets %u bytes %d %d\n", (int)s, (unsigned)packet_count, (unsigned)packet_bytes,
           packet_data[0], packet_data[9]);

    ExtAudioFileRef ext = NULL;
    s = ExtAudioFileWrapAudioFileID(file, false, &ext);
    printf("wrap: %d\n", (int)s);
    AudioStreamBasicDescription client = pcm(22050, 1, 1);
    s = ExtAudioFileSetProperty(ext, kExtAudioFileProperty_ClientDataFormat, sizeof(client), &client);
    printf("client format: %d\n", (int)s);
    SInt64 length = 0;
    size = sizeof(length);
    s = ExtAudioFileGetProperty(ext, kExtAudioFileProperty_FileLengthFrames, &size, &length);
    printf("length: %d %lld\n", (int)s, (long long)length);
    s = ExtAudioFileSeek(ext, 100);
    static float frames[300];
    AudioBufferList list = {1, {{1, sizeof(frames), frames}}};
    UInt32 count = 300;
    s = ExtAudioFileRead(ext, &count, &list);
    printf("ext read: %d %u frames %.4f %.4f\n", (int)s, (unsigned)count, frames[0], frames[299]);
    SInt64 where = 0;
    ExtAudioFileTell(ext, &where);
    printf("tell: %lld\n", (long long)where);
    s = ExtAudioFileDispose(ext);
    printf("ext dispose: %d\n", (int)s);
    s = AudioFileClose(file);
    printf("close: %d\n", (int)s);

    UInt32 types_size = 0;
    s = AudioFileGetGlobalInfoSize(kAudioFileGlobalInfo_ReadableTypes, 0, NULL, &types_size);
    UInt32 types[256];
    UInt32 types_bytes = sizeof(types);
    OSStatus s3 = AudioFileGetGlobalInfo(kAudioFileGlobalInfo_ReadableTypes, 0, NULL, &types_bytes, types);
    int has_wave = 0;
    for (UInt32 k = 0; k < types_bytes / 4; ++k) has_wave |= types[k] == kAudioFileWAVEType;
    printf("readable types include wave: %s\n", !s && !s3 && types_size == types_bytes && has_wave ? "yes" : "no");
    CFStringRef format_name = NULL;
    size = sizeof(format_name);
    s = AudioFormatGetProperty(kAudioFormatProperty_FormatName, sizeof(client), &client, &size, &format_name);
    printf("format name is a cf string: %s\n", !s && size == sizeof(format_name) && format_name ? "yes" : "no");
    UInt32 is_vbr = 1;
    size = sizeof(is_vbr);
    s = AudioFormatGetProperty(kAudioFormatProperty_FormatIsVBR, sizeof(client), &client, &size, &is_vbr);
    printf("pcm is vbr: %d %u\n", (int)s, (unsigned)is_vbr);
    return 0;
}
