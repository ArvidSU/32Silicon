// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreAudio/AudioHardwarePlugIn.h>
#include <stdio.h>

static const char *code(OSStatus v)
{
    static char text[16];
    if (v > 0x20202020) snprintf(text, sizeof(text), "'%c%c%c%c'", (char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v);
    else snprintf(text, sizeof(text), "%d", (int)v);
    return text;
}

static HRESULT query(void *self, REFIID iid, LPVOID *out) { return E_NOINTERFACE; }
static ULONG add(void *self) { return 1; }
static ULONG drop(void *self) { return 1; }
static AudioHardwarePlugInInterface interface = {NULL, query, add, drop};
static AudioHardwarePlugInInterface *plugin = &interface;

static void ask(const char *name, AudioHardwarePlugInRef owner)
{
    printf("%s\n", name);
    AudioDeviceID device = 0x7777;
    printf("  claim device %s", code(AudioHardwareClaimAudioDeviceID(owner, &device)));
    printf(" id %s\n", device == 0x7777 ? "untouched" : device ? "new" : "zero");
    AudioStreamID stream = 0x7777;
    printf("  claim stream %s", code(AudioHardwareClaimAudioStreamID(owner, device, &stream)));
    printf(" id %s\n", stream == 0x7777 ? "untouched" : stream ? "new" : "zero");
    AudioObjectID object = 0x7777;
    printf("  create %s", code(AudioObjectCreate(owner, kAudioObjectSystemObject, kAudioDeviceClassID, &object)));
    printf(" id %s\n", object == 0x7777 ? "untouched" : object ? "new" : "zero");
    AudioObjectPropertyAddress address = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, 0};
    printf("  changed %s\n", code(AudioObjectPropertiesChanged(owner, object, 1, &address)));
    printf("  device changed %s\n", code(AudioHardwareDevicePropertyChanged(owner, device, 0, 0, kAudioDevicePropertyDeviceName)));
    printf("  stream changed %s\n", code(AudioHardwareStreamPropertyChanged(owner, device, stream, 0, kAudioStreamPropertyDirection)));
    printf("  streams died %s\n", code(AudioHardwareStreamsDied(owner, device, 0, NULL)));
    printf("  devices died %s\n", code(AudioHardwareDevicesDied(owner, 0, NULL)));
    printf("  published %s\n", code(AudioObjectsPublishedAndDied(owner, kAudioObjectSystemObject, 0, NULL, 0, NULL)));
    printf("  devices created %s\n", code(AudioHardwareDevicesCreated(owner, 0, NULL)));
    printf("  streams created %s\n", code(AudioHardwareStreamsCreated(owner, device, 0, NULL)));
}

int main(void)
{
    ask("no plug-in", NULL);
    ask("a plug-in the system did not load", &plugin);
    return 0;
}
