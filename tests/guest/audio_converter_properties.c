// sdk: 10.6
// What AudioConverterGetPropertyInfo, GetProperty and SetProperty answer for a rate converter, a format converter and
// an encoder, and what a changed quality, priming method and channel map do. The answers are Mac OS X 10.7.5's.
#include <AudioToolbox/AudioToolbox.h>
#include <stdio.h>
#include <string.h>

static const char *code(UInt32 v)
{
    static char text[4][16];
    static int at;
    char *s = text[at = (at + 1) & 3];
    UInt32 big = CFSwapInt32HostToBig(v);
    if (v == 0) return "0";
    if ((SInt32)v < 0) snprintf(s, 16, "%d", (int)v);
    else snprintf(s, 16, "%.4s", (const char *)&big);
    return s;
}

static AudioStreamBasicDescription pcm(double rate, UInt32 channels, UInt32 bits, UInt32 flags)
{
    AudioStreamBasicDescription d = {rate, kAudioFormatLinearPCM, flags | kAudioFormatFlagIsPacked,
                                     channels * bits / 8, 1, channels * bits / 8, channels, bits, 0};
    return d;
}

static void list(const char *label, AudioConverterRef c)
{
    static const UInt32 ids[] = {
        kAudioConverterPropertyMinimumInputBufferSize, kAudioConverterPropertyMinimumOutputBufferSize,
        kAudioConverterPropertyMaximumInputPacketSize, kAudioConverterPropertyMaximumOutputPacketSize,
        kAudioConverterSampleRateConverterInitialPhase, kAudioConverterSampleRateConverterComplexity,
        kAudioConverterSampleRateConverterQuality, kAudioConverterCodecQuality, kAudioConverterEncodeBitRate,
        kAudioConverterCompressionMagicCookie, kAudioConverterDecompressionMagicCookie, kAudioConverterChannelMap,
        kAudioConverterInputChannelLayout, kAudioConverterOutputChannelLayout, kAudioConverterPrimeMethod,
        kAudioConverterPrimeInfo, 'zzzz'};
    printf("%s\n", label);
    for (unsigned k = 0; k < sizeof(ids) / sizeof(ids[0]); ++k) {
        union {
            UInt32 word;
            unsigned char bytes[256];
        } data;
        UInt32 size = 77;
        Boolean writable = 9;
        OSStatus s = AudioConverterGetPropertyInfo(c, ids[k], &size, &writable);
        printf("  %s: %s", code(ids[k]), code((UInt32)s));
        if (!s) printf(" %u bytes%s", (unsigned)size, writable ? " writable" : "");
        memset(&data, 0x5a, sizeof(data));
        UInt32 room = s ? sizeof(data) : size;
        s = AudioConverterGetProperty(c, ids[k], &room, &data);
        printf(", get %s", code((UInt32)s));
        if (!s) printf(" %u bytes", (unsigned)room);
        if (!s && room >= 4) printf(" %x", (unsigned)data.word);
        printf("\n");
    }
}

static void set(AudioConverterRef c, UInt32 id, UInt32 value, UInt32 size)
{
    UInt32 now = 0, room = sizeof(now);
    printf(" %x: %s", (unsigned)value, code((UInt32)AudioConverterSetProperty(c, id, size, &value)));
    AudioConverterGetProperty(c, id, &room, &now);
    printf(" reads %x,", (unsigned)now);
}

static UInt32 convert(AudioConverterRef c, const SInt16 *in, UInt32 bytes, Float32 *out)
{
    UInt32 size = bytes / sizeof(SInt16) * sizeof(Float32);
    OSStatus s = AudioConverterConvertBuffer(c, bytes, in, &size, out);
    printf(" %s", code((UInt32)s));
    return size / sizeof(Float32);
}

int main(void)
{
    static const UInt32 qualities[] = {kAudioConverterQuality_Min, kAudioConverterQuality_Low,
                                       kAudioConverterQuality_Medium, kAudioConverterQuality_High,
                                       kAudioConverterQuality_Max, 0x80, 0x10};
    static SInt16 in[1024];
    static Float32 out[4096];
    AudioStreamBasicDescription source = pcm(44100, 2, 16, kAudioFormatFlagIsSignedInteger);
    AudioStreamBasicDescription slower = pcm(22050, 1, 32, kAudioFormatFlagIsFloat);
    AudioStreamBasicDescription floats = pcm(44100, 2, 32, kAudioFormatFlagIsFloat);
    AudioConverterRef c = NULL;
    printf("rate converter %d\n", (int)AudioConverterNew(&source, &slower, &c));
    list("44100 Hz stereo to 22050 Hz mono", c);
    printf("quality");
    for (int k = 0; k < 7; ++k) set(c, kAudioConverterSampleRateConverterQuality, qualities[k], 4);
    printf(" too small");
    set(c, kAudioConverterSampleRateConverterQuality, 0x40, 2);
    printf("\nprime method");
    set(c, kAudioConverterPrimeMethod, kConverterPrimeMethod_Normal, 4);
    set(c, kAudioConverterPrimeMethod, kConverterPrimeMethod_None, 4);
    printf("\nread-only or unknown: %s", code((UInt32)AudioConverterSetProperty(
                                              c, kAudioConverterPropertyMinimumOutputBufferSize, 4, qualities)));
    printf(" %s\n", code((UInt32)AudioConverterSetProperty(c, 'zzzz', 4, qualities)));
    UInt32 bytes = 200, room = sizeof(bytes);
    printf("bytes for 200:");
    printf(" in %s", code((UInt32)AudioConverterGetProperty(c, kAudioConverterPropertyCalculateInputBufferSize, &room,
                                                            &bytes)));
    printf(" %u,", (unsigned)bytes);
    bytes = 200;
    printf(" out %s", code((UInt32)AudioConverterGetProperty(c, kAudioConverterPropertyCalculateOutputBufferSize,
                                                             &room, &bytes)));
    printf(" %u\n", (unsigned)bytes);
    printf("dispose %d\n", (int)AudioConverterDispose(c));

    c = NULL;
    printf("format converter %d\n", (int)AudioConverterNew(&source, &floats, &c));
    list("16-bit to float", c);
    for (int k = 0; k < 8; ++k) in[k] = (SInt16)(k * 1000);
    SInt32 map[2] = {1, 0};
    printf("as it is:");
    UInt32 n = convert(c, in, 16, out);
    printf(" %u samples: %.0f %.0f %.0f %.0f\n", (unsigned)n, out[0] * 32768, out[1] * 32768, out[2] * 32768,
           out[3] * 32768);
    printf("channels swapped %s:", code((UInt32)AudioConverterSetProperty(c, kAudioConverterChannelMap, 8, map)));
    convert(c, in, 16, out);
    printf(" %.0f %.0f %.0f %.0f\n", out[0] * 32768, out[1] * 32768, out[2] * 32768, out[3] * 32768);
    map[0] = -1;
    printf("no left channel %s:", code((UInt32)AudioConverterSetProperty(c, kAudioConverterChannelMap, 8, map)));
    convert(c, in, 16, out);
    printf(" %.0f %.0f %.0f %.0f\n", out[0] * 32768, out[1] * 32768, out[2] * 32768, out[3] * 32768);
    bytes = sizeof(out);
    printf("more room than the input fills: %s", code((UInt32)AudioConverterConvertBuffer(c, 16, in, &bytes, out)));
    printf(", %u bytes\n", (unsigned)bytes);
    printf("map of the wrong size %s\n",
           code((UInt32)AudioConverterSetProperty(c, kAudioConverterChannelMap, 4, map)));
    printf("quality without a rate change %s\n",
           code((UInt32)AudioConverterSetProperty(c, kAudioConverterSampleRateConverterQuality, 4, qualities)));
    printf("no converter %d\n", (int)AudioConverterSetProperty(NULL, kAudioConverterChannelMap, 8, map));
    AudioConverterDispose(c);

    AudioStreamBasicDescription ima = {44100, kAudioFormatAppleIMA4, 0, 68, 64, 0, 2, 0, 0};
    c = NULL;
    printf("encoder %d\n", (int)AudioConverterNew(&source, &ima, &c));
    if (c) {
        list("16-bit to IMA 4:1", c);
        AudioConverterDispose(c);
    }
    return 0;
}
