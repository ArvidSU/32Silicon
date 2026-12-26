// sdk: 10.6
// What Apple's output, mixer, converter and filter units answer for their properties: the size, whether
// it can be set, and the result of reading it in every scope. Formats an output unit takes and refuses,
// calls in the wrong state, and AudioUnitReset, which forgets what a filter has heard. Nothing is
// played. The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreServices/CoreServices.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static const struct {
    const char *name;
    AudioUnitPropertyID id;
} properties[] = {
    {"class info", kAudioUnitProperty_ClassInfo},
    {"connection", kAudioUnitProperty_MakeConnection},
    {"sample rate", kAudioUnitProperty_SampleRate},
    {"parameter info", kAudioUnitProperty_ParameterInfo},
    {"cpu load", kAudioUnitProperty_CPULoad},
    {"stream format", kAudioUnitProperty_StreamFormat},
    {"rate converter", 9},
    {"element count", kAudioUnitProperty_ElementCount},
    {"latency", kAudioUnitProperty_Latency},
    {"channels", kAudioUnitProperty_SupportedNumChannels},
    {"most frames", kAudioUnitProperty_MaximumFramesPerSlice},
    {"tail time", kAudioUnitProperty_TailTime},
    {"bypass", kAudioUnitProperty_BypassEffect},
    {"last error", kAudioUnitProperty_LastRenderError},
    {"callback", kAudioUnitProperty_SetRenderCallback},
    {"context name", kAudioUnitProperty_ContextName},
    {"quality", kAudioUnitProperty_RenderQuality},
    {"host callbacks", kAudioUnitProperty_HostCallbacks},
    {"current preset", 28},
    {"in place", kAudioUnitProperty_InPlaceProcessing},
    {"element name", kAudioUnitProperty_ElementName},
    {"present preset", kAudioUnitProperty_PresentPreset},
    {"is running", kAudioOutputUnitProperty_IsRunning},
    {"channel map", kAudioOutputUnitProperty_ChannelMap},
    {"start time", kAudioOutputUnitProperty_StartTime},
    {"has io", kAudioOutputUnitProperty_HasIO},
    {"device", kAudioOutputUnitProperty_CurrentDevice},
    {"unknown", 9999},
};

static AudioUnit open_unit(OSType type, OSType subtype)
{
    ComponentDescription d = {type, subtype, kAudioUnitManufacturer_Apple, 0, 0};
    Component found = FindNextComponent(NULL, &d);
    AudioUnit unit = NULL;
    if (found) OpenAComponent(found, &unit);
    return unit;
}

static void describe(const char *name, OSType type, OSType subtype)
{
    AudioUnit unit = open_unit(type, subtype);
    printf("%s: %s\n", name, unit ? "opened" : "missing");
    if (!unit) return;
    for (unsigned k = 0; k < sizeof(properties) / sizeof(properties[0]); ++k) {
        printf("  %s:", properties[k].name);
        for (AudioUnitScope scope = 0; scope < 3; ++scope) {
            UInt32 size = 0;
            Boolean writable = 9;
            int s = (int)AudioUnitGetPropertyInfo(unit, properties[k].id, scope, 0, &size, &writable);
            if (s) {
                printf(" [%d]", s);
                continue;
            }
            char value[2048];
            UInt32 got = size;
            s = (int)AudioUnitGetProperty(unit, properties[k].id, scope, 0, value, &got);
            printf(" [%u %s", (unsigned)size, writable ? "rw" : "r");
            if (s) printf(" %d", s);
            if (got != size) printf(" gives %u", (unsigned)got);
            printf("]");
        }
        printf("\n");
    }
    CloseComponent(unit);
}

static int set_format(AudioUnit unit, AudioUnitScope scope, AudioUnitElement element, const AudioStreamBasicDescription *f)
{
    return (int)AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, scope, element, f, sizeof(*f));
}

static void output(void)
{
    AudioUnit unit = open_unit(kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput);
    AudioStreamBasicDescription f, got;
    UInt32 size = sizeof(f);
    printf("fresh output: format %d", (int)AudioUnitGetProperty(unit, kAudioUnitProperty_StreamFormat,
                                                                kAudioUnitScope_Input, 0, &f, &size));
    printf(" %.0f Hz %u channels %u bits flags %x\n", f.mSampleRate, (unsigned)f.mChannelsPerFrame,
           (unsigned)f.mBitsPerChannel, (unsigned)f.mFormatFlags);
    printf("before initialize: start %d stop %d uninitialize %d reset %d\n", (int)AudioOutputUnitStart(unit),
           (int)AudioOutputUnitStop(unit), (int)AudioUnitUninitialize(unit),
           (int)AudioUnitReset(unit, kAudioUnitScope_Global, 0));
    AudioStreamBasicDescription floats = {44100, kAudioFormatLinearPCM,
                                          kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, 8, 1, 8, 2, 32, 0};
    AudioStreamBasicDescription shorts = {22050, kAudioFormatLinearPCM,
                                          kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 4, 1, 4, 2, 16, 0};
    AudioStreamBasicDescription bytes = {11025, kAudioFormatLinearPCM, kAudioFormatFlagIsPacked, 1, 1, 1, 1, 8, 0};
    printf("formats: floats %d shorts %d bytes %d, output scope %d global %d element 1 %d element 5 %d\n",
           set_format(unit, kAudioUnitScope_Input, 0, &floats), set_format(unit, kAudioUnitScope_Input, 0, &shorts),
           set_format(unit, kAudioUnitScope_Input, 0, &bytes), set_format(unit, kAudioUnitScope_Output, 0, &floats),
           set_format(unit, kAudioUnitScope_Global, 0, &floats), set_format(unit, kAudioUnitScope_Input, 1, &floats),
           set_format(unit, kAudioUnitScope_Input, 5, &floats));
    size = 99;
    printf("room for more: %d", (int)AudioUnitGetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input,
                                                          0, &got, &size));
    printf(" gives %u, the last format %d\n", (unsigned)size, !memcmp(&got, &bytes, sizeof(got)));
    size = 0;
    printf("no buffer: %d", (int)AudioUnitGetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0,
                                                      NULL, &size));
    printf(" gives %u\n", (unsigned)size);
    AURenderCallbackStruct none = {NULL, NULL};
    printf("callback: input %d output %d element 3 %d short %d\n",
           (int)AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &none, 8),
           (int)AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Output, 0, &none, 8),
           (int)AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 3, &none, 8),
           (int)AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &none, 4));
    printf("initialize: %d again %d\n", (int)AudioUnitInitialize(unit), (int)AudioUnitInitialize(unit));
    Float32 volume = -1;
    printf("volume: %d", (int)AudioUnitGetParameter(unit, kHALOutputParam_Volume, kAudioUnitScope_Global, 0, &volume));
    printf(" %.2f set %d", volume, (int)AudioUnitSetParameter(unit, kHALOutputParam_Volume, kAudioUnitScope_Global, 0, 0, 0));
    AudioUnitGetParameter(unit, kHALOutputParam_Volume, kAudioUnitScope_Global, 0, &volume);
    printf(" to %.2f, unknown parameter %d\n", volume,
           (int)AudioUnitGetParameter(unit, 99, kAudioUnitScope_Global, 0, &volume));
    printf("uninitialize: %d again %d close %d\n", (int)AudioUnitUninitialize(unit), (int)AudioUnitUninitialize(unit),
           (int)CloseComponent(unit));
}

static float level;

static OSStatus constant(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                         UInt32 frames, AudioBufferList *io)
{
    for (UInt32 b = 0; b < io->mNumberBuffers; ++b)
        for (UInt32 k = 0; k < frames; ++k) ((float *)io->mBuffers[b].mData)[k] = level;
    return noErr;
}

static float left[512], right[512];

static int render(AudioUnit unit, UInt32 bus, UInt32 frames, double at)
{
    struct {
        UInt32 count;
        AudioBuffer buffers[2];
    } list = {2, {{1, sizeof(left), left}, {1, sizeof(right), right}}};
    AudioUnitRenderActionFlags flags = 0;
    AudioTimeStamp time;
    memset(&time, 0, sizeof(time));
    time.mSampleTime = at;
    time.mFlags = kAudioTimeStampSampleTimeValid;
    return (int)AudioUnitRender(unit, &flags, &time, bus, frames, (AudioBufferList *)&list);
}

static void reset(void)
{
    AudioUnit unit = open_unit(kAudioUnitType_Effect, kAudioUnitSubType_LowPassFilter);
    AURenderCallbackStruct callback = {constant, NULL};
    AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &callback, sizeof(callback));
    AudioUnitSetParameter(unit, kLowPassParam_CutoffFrequency, kAudioUnitScope_Global, 0, 500, 0);
    printf("render before initialize: %d\n", render(unit, 0, 512, 0));
    AudioUnitInitialize(unit);
    level = 0.5f;
    printf("render: %d", render(unit, 0, 512, 0));
    printf(" settles on the input %d\n", fabsf(left[511] - 0.5f) < 0.02f);
    level = 0;
    render(unit, 0, 512, 512);
    printf("the filter remembers %d", left[0] != 0);
    level = 0.5f;
    render(unit, 0, 512, 1024);
    printf(", reset %d", (int)AudioUnitReset(unit, kAudioUnitScope_Global, 0));
    level = 0;
    render(unit, 0, 512, 1536);
    printf(" forgets %d\n", left[0] == 0 && left[100] == 0);
    printf("render another bus %d, too many frames %d\n", render(unit, 1, 512, 2048), render(unit, 0, 90000, 2048));
    CloseComponent(unit);
}

static void presets(void)
{
    AudioUnit unit = open_unit(kAudioUnitType_Effect, kAudioUnitSubType_MatrixReverb);
    CFArrayRef list = NULL, again = NULL;
    UInt32 size = sizeof(list);
    printf("factory presets: %d", (int)AudioUnitGetProperty(unit, kAudioUnitProperty_FactoryPresets,
                                                            kAudioUnitScope_Global, 0, &list, &size));
    CFIndex count = list ? CFArrayGetCount(list) : 0;
    printf(", size %u, count %d", (unsigned)size, (int)count);
    size = sizeof(again);
    AudioUnitGetProperty(unit, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &again, &size);
    if (again) CFRelease(again);
    printf(", asked again %d\n", again ? (int)CFArrayGetCount(list) : -1);
    for (CFIndex k = 0; k < count; k += 4) {
        const AUPreset *preset = CFArrayGetValueAtIndex(list, k);
        AUPreset now = {-7, NULL};
        char name[64] = "";
        int s = (int)AudioUnitSetProperty(unit, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, preset,
                                          sizeof(*preset));
        size = sizeof(now);
        AudioUnitGetProperty(unit, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &now, &size);
        if (now.presetName) CFStringGetCString(now.presetName, name, sizeof(name), kCFStringEncodingUTF8);
        printf("  preset %d: set %d, now %d %s\n", (int)preset->presetNumber, s, (int)now.presetNumber, name);
    }
    if (list) CFRelease(list);
    CloseComponent(unit);
}

int main(void)
{
    describe("default output", kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput);
    describe("device output", kAudioUnitType_Output, kAudioUnitSubType_HALOutput);
    describe("generic output", kAudioUnitType_Output, kAudioUnitSubType_GenericOutput);
    describe("stereo mixer", kAudioUnitType_Mixer, kAudioUnitSubType_StereoMixer);
    describe("3d mixer", kAudioUnitType_Mixer, kAudioUnitSubType_3DMixer);
    describe("multichannel mixer", kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer);
    describe("converter", kAudioUnitType_FormatConverter, kAudioUnitSubType_AUConverter);
    describe("variable speed", kAudioUnitType_FormatConverter, kAudioUnitSubType_Varispeed);
    describe("low pass", kAudioUnitType_Effect, kAudioUnitSubType_LowPassFilter);
    describe("reverb", kAudioUnitType_Effect, kAudioUnitSubType_MatrixReverb);
    describe("synthesizer", kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth);
    output();
    reset();
    presets();
    return 0;
}
