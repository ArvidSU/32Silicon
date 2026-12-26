// sdk: 10.6
// The standard audio compression component without its dialog: its settings one by one, what they become when the format
// changes, listeners, saved settings, lists of formats and rates, and converting sound with them.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static ComponentInstance ci;
static int heard;
static ComponentPropertyID last;

static const char *code(OSType t)
{
    static char text[4][5];
    static int n;
    char *out = text[n++ & 3];
    for (int k = 0; k < 4; ++k) {
        char c = (char)(t >> (24 - 8 * k));
        out[k] = c >= 32 && c < 127 ? c : '.';
    }
    return out;
}

static OSStatus get(ComponentPropertyID id, void *out, ByteCount size)
{
    ByteCount used = 0;
    return QTGetComponentProperty(ci, kQTPropertyClass_SCAudio, id, size, out, &used);
}

static OSStatus set(ComponentPropertyID id, const void *in, ByteCount size) { return QTSetComponentProperty(ci, kQTPropertyClass_SCAudio, id, size, in); }

static void show(const char *what, ComponentPropertyID id)
{
    AudioStreamBasicDescription d;
    memset(&d, 0, sizeof d);
    long err = get(id, &d, sizeof d);
    printf("%s: %ld %.0f %s flags %lx bytes %lu frames %lu %lu channels %lu bits %lu\n", what, err, d.mSampleRate, code(d.mFormatID), d.mFormatFlags, d.mBytesPerPacket,
           d.mFramesPerPacket, d.mBytesPerFrame, d.mChannelsPerFrame, d.mBitsPerChannel);
}

static void changed(ComponentInstance inst, ComponentPropertyClass c, ComponentPropertyID id, void *user)
{
    ++heard;
    last = id;
}

static AudioStreamBasicDescription pcm(double rate, int channels, int bits)
{
    AudioStreamBasicDescription d = {rate, kAudioFormatLinearPCM, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, channels * bits / 8, 1, channels * bits / 8, channels, bits, 0};
    return d;
}

static short source[44100];
static int given;

static ComponentResult feed(ComponentInstance inst, UInt32 *packets, AudioBufferList *data, AudioStreamPacketDescription **descriptions, void *refcon)
{
    UInt32 left = 44100 - given;
    if (*packets > left) *packets = left;
    data->mBuffers[0].mData = source + given;
    data->mBuffers[0].mDataByteSize = *packets * 2;
    data->mBuffers[0].mNumberChannels = 1;
    given += *packets;
    return noErr;
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    printf("open %ld\n", (long)OpenADefaultComponent(StandardCompressionType, StandardCompressionSubTypeAudio, &ci));
    show("input at first", kQTSCAudioPropertyID_InputBasicDescription);
    show("output at first", kQTSCAudioPropertyID_BasicDescription);
    static const struct {
        const char *name;
        ComponentPropertyID id;
    } all[] = {{"client formats", kQTSCAudioPropertyID_ClientRestrictedCompressionFormatList}, {"formats", kQTSCAudioPropertyID_AvailableCompressionFormatList},
               {"format names", kQTSCAudioPropertyID_AvailableCompressionFormatNamesList}, {"options dialog", kQTSCAudioPropertyID_HasLegacyCodecOptionsDialog},
               {"constant rate only", kQTSCAudioPropertyID_ConstantBitRateFormatsOnly}, {"rates", kQTSCAudioPropertyID_AvailableSampleRateList},
               {"applicable rates", kQTSCAudioPropertyID_ApplicableSampleRateList}, {"recommended", kQTSCAudioPropertyID_SampleRateIsRecommended},
               {"cookie", kQTSCAudioPropertyID_MagicCookie}, {"bits", kQTSCAudioPropertyID_AvailableLPCMBitsPerChannelList}, {"input layout", kQTSCAudioPropertyID_InputChannelLayout},
               {"layout", kQTSCAudioPropertyID_ChannelLayout}, {"layout name", kQTSCAudioPropertyID_ChannelLayoutName}, {"layouts", kQTSCAudioPropertyID_AvailableChannelLayoutTagList},
               {"flags", kQTSCAudioPropertyID_ClientRestrictedLPCMFlags}, {"sound description", kQTSCAudioPropertyID_SoundDescription},
               {"codec settings", kQTSCAudioPropertyID_CodecSpecificSettingsArray}, {"bit rate", kQTSCAudioPropertyID_BitRate}, {"settings", kQTSCAudioPropertyID_SettingsState},
               {"packet size", kQTSCAudioPropertyID_MaximumOutputPacketSize}, {"framed", kQTSCAudioPropertyID_OutputFormatIsExternallyFramed},
               {"quality", kQTSCAudioPropertyID_RenderQuality}, {"procs", kQTSCAudioPropertyID_ExtendedProcs}, {"preferences", kQTSCAudioPropertyID_PreferenceFlags},
               {"window", kQTSCAudioPropertyID_WindowOptions}, {"preview movie", kQTSCAudioPropertyID_PreviewSourceMovie}};
    for (int k = 0; k < sizeof all / sizeof all[0]; ++k) {
        ComponentValueType type = 0;
        ByteCount size = 0;
        UInt32 flags = 0;
        long err = QTGetComponentPropertyInfo(ci, kQTPropertyClass_SCAudio, all[k].id, &type, &size, &flags);
        int list = strstr(all[k].name, "formats") || strstr(all[k].name, "rates") || strstr(all[k].name, "bits") || strstr(all[k].name, "layouts");
        printf("%s: %ld %s size %ld flags %lx\n", all[k].name, err, code(type), list ? (long)(size > 0) : (long)size, flags);
    }
    AudioStreamBasicDescription in = pcm(44100, 1, 16), out = pcm(22050, 1, 16);
    printf("listen %ld\n", (long)QTAddComponentPropertyListener(ci, kQTPropertyClass_SCAudio, kQTSCAudioPropertyID_BasicDescription, changed, NULL));
    printf("set input %ld heard %d\n", (long)set(kQTSCAudioPropertyID_InputBasicDescription, &in, sizeof in), heard);
    show("output after input", kQTSCAudioPropertyID_BasicDescription);
    heard = 0;
    printf("set output %ld heard %d %s\n", (long)set(kQTSCAudioPropertyID_BasicDescription, &out, sizeof out), heard, code(last));
    show("output", kQTSCAudioPropertyID_BasicDescription);
    printf("listen no more %ld\n", (long)QTRemoveComponentPropertyListener(ci, kQTPropertyClass_SCAudio, kQTSCAudioPropertyID_BasicDescription, changed, NULL));
    SoundDescriptionHandle desc = NULL;
    printf("sound description %ld", (long)get(kQTSCAudioPropertyID_SoundDescription, &desc, sizeof desc));
    if (desc) printf(" %s channels %d bits %d rate %ld", code((**desc).dataFormat), (**desc).numChannels, (**desc).sampleSize, (**desc).sampleRate >> 16);
    printf("\n");
    for (int k = 0; k < 44100; ++k) source[k] = 8000 * sin(k * 0.05);
    static short result[30000];
    long total = 0;
    long err = noErr;
    double sum = 0;
    for (int k = 0; k < 100 && !err; ++k) {
        UInt32 packets = 1000;
        AudioBufferList list = {1, {{1, 2000, result}}};
        err = SCAudioFillBuffer(ci, feed, NULL, &packets, &list, NULL);
        if (!packets) break;
        for (UInt32 j = 0; j < packets; ++j) sum += (double)result[j] * result[j];
        total += packets;
    }
    printf("converted %ld %s frames level %s\n", err, total > 21900 && total <= 22100 ? "all" : total ? "other" : "no", sqrt(sum / (total ? total : 1)) > 4000 ? "kept" : "lost");
    fprintf(stderr, "total %ld rms %f\n", total, sqrt(sum / (total ? total : 1)));
    printf("reset %ld\n", (long)SCAudioReset(ci));
    AudioStreamBasicDescription aac = {44100, kAudioFormatMPEG4AAC, 0, 0, 0, 0, 1, 0, 0};
    printf("set aac %ld\n", (long)set(kQTSCAudioPropertyID_BasicDescription, &aac, sizeof aac));
    show("aac", kQTSCAudioPropertyID_BasicDescription);
    UInt32 value = 0;
    printf("bit rate %ld", (long)get(kQTSCAudioPropertyID_BitRate, &value, sizeof value));
    printf(" %d\n", value > 0);
    Boolean framed = 9;
    printf("externally framed %ld", (long)get(kQTSCAudioPropertyID_OutputFormatIsExternallyFramed, &framed, sizeof framed));
    printf(" %d\n", framed);
    value = kQTAudioRenderQuality_High;
    printf("set quality %ld", (long)set(kQTSCAudioPropertyID_RenderQuality, &value, sizeof value));
    value = 0;
    printf(" %ld", (long)get(kQTSCAudioPropertyID_RenderQuality, &value, sizeof value));
    printf(" %lx\n", value);
    OSType formats[64];
    ByteCount size = 0;
    QTGetComponentPropertyInfo(ci, kQTPropertyClass_SCAudio, kQTSCAudioPropertyID_AvailableCompressionFormatList, NULL, &size, NULL);
    if (size > sizeof formats) size = sizeof formats;
    memset(formats, 0, sizeof formats);
    printf("formats %ld:", (long)get(kQTSCAudioPropertyID_AvailableCompressionFormatList, formats, size));
    static const OSType wanted[] = {kAudioFormatLinearPCM, kAudioFormatMPEG4AAC, kAudioFormatAppleIMA4, kAudioFormatULaw, kAudioFormatALaw, kAudioFormatAppleLossless};
    for (int k = 0; k < 6; ++k) {
        int found = 0;
        for (int j = 0; j < size / 4; ++j) found |= formats[j] == wanted[k];
        printf(" %s %d", code(wanted[k]), found);
    }
    printf("\n");
    Handle settings = NULL;
    printf("settings %ld", (long)get(kQTSCAudioPropertyID_SettingsState, &settings, sizeof settings));
    printf(" %d", settings && GetHandleSize(settings) > 0);
    QTAtomContainer container = NULL;
    printf(" as atoms %ld", (long)SCGetSettingsAsAtomContainer(ci, &container));
    printf(" %d\n", container != NULL);
    set(kQTSCAudioPropertyID_BasicDescription, &out, sizeof out);
    printf("back %ld\n", container ? (long)SCSetSettingsFromAtomContainer(ci, container) : -1L);
    show("settings back", kQTSCAudioPropertyID_BasicDescription);
    printf("sound info %ld", (long)SCGetInfo(ci, scSoundCompressionType, &value));
    printf(" %s\n", code(value));
    printf("not there %ld\n", (long)get('none', &value, 4));
    CloseComponent(ci);
    return 0;
}
