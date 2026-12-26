// sdk: 10.6
// Channel, output device and Sound Manager information, preferences, the system beep and
// SystemSound.h. Expected results come from the Sound Manager 3.x notes "New Sound Manager
// Features" (SndGetInfo and SndSetInfo use the sound information selectors; GetSoundOutputInfo
// with a nil device uses the default output; SoundManagerGetInfo's siSupportedExtendedFlags;
// SoundManagerSetInfo has no selectors), Technical Note TN1048 (values of 4 bytes or less are
// passed by value to the SetInfo calls and stored by the GetInfo calls), Inside Macintosh:
// Sound (1994) pp. 2-90 (SysBeep plays the system alert sound), 2-108 and 2-109 (sysBeepEnable,
// sysBeepSynchronous, paramErr), 2-112 to 2-115 (volume levels, $0100 full volume in each word),
// 5-279 (siVolume: right volume in the high word), 5-294 and 5-295 (sound preferences), and the
// MacOSX10.6.sdk SystemSound.h comments (SystemSoundGetActionID, the completion routine on the
// given run loop, NULL meaning the main run loop). The rest is docs/specs/sound-manager.md's
// decisions (Phase 2). Runs muted; the capture shows what was rendered.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include "audio_check.h"
#include <unistd.h>

static void path_for(char *out, size_t size, const char *name)
{
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !tmp[0]) tmp = "/tmp/";
    snprintf(out, size, "%s%s%s", tmp, tmp[strlen(tmp) - 1] == '/' ? "" : "/", name);
}

static int taps_seen(double *peak, int *silent)
{
    const char *base = getenv("S32_AUDIO_CAPTURE");
    char path[1100], line[1024];
    int count = 0;
    if (!base) return -1;
    snprintf(path, sizeof(path), "%s.stats", base);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof(line), f)) {
        if (strncmp(line, "tap ", 4)) continue;
        ++count;
        if (count == 1) {
            *peak = stats_double(line, "rendered_peak=");
            *silent = stats_field(line, "device_nonzero_bytes=") == 0;
        }
    }
    if (f) fclose(f);
    return count;
}

static void write_aiff(const char *path)
{
    enum { FRAMES = 2205 };
    static const unsigned char head[54] = {
        'F', 'O', 'R', 'M', 0, 0, 0x11, 0x68, 'A', 'I', 'F', 'F', 'C', 'O', 'M', 'M', 0, 0, 0, 18,
        0, 1, 0, 0, 0x08, 0x9d, 0, 16, 0x40, 0x0d, 0xac, 0x44, 0, 0, 0, 0, 0, 0, 'S', 'S',
        'N', 'D', 0, 0, 0x11, 0x42, 0, 0, 0, 0, 0, 0, 0, 0};
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(head, 1, sizeof(head), f);
    for (int k = 0; k < FRAMES; ++k) {
        int v = (int)lrint(16000 * sin(2 * M_PI * 441 * k / 22050.0));
        fputc((v >> 8) & 0xff, f);
        fputc(v & 0xff, f);
    }
    fclose(f);
}

static volatile int completions;
static volatile SystemSoundActionID completed_id;
static void *volatile completed_data;

static OSStatus sound_done(SystemSoundActionID id, void *data)
{
    ++completions;
    completed_id = id;
    completed_data = data;
    return noErr;
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    SndChannelPtr chan = NULL;
    OSErr e = SndNewChannel(&chan, sampledSynth, initStereo, NULL);
    printf("channel: %d\n", e);
    long v = 0;
    e = SndGetInfo(chan, siVolume, &v);
    printf("channel volume: %d %08lx\n", e, (unsigned long)v);
    e = SndSetInfo(chan, siVolume, (const void *)0x00400080);
    v = 0;
    SndGetInfo(chan, siVolume, &v);
    SndCommand cmd = {getVolumeCmd, 0, 0};
    unsigned long by_command = 0;
    cmd.param2 = (long)&by_command;
    SndDoImmediate(chan, &cmd);
    printf("set channel volume: %d now %08lx, getVolumeCmd %08lx\n", e, (unsigned long)v, by_command);
    UnsignedFixed rm = 0;
    SndGetInfo(chan, siRateMultiplier, &rm);
    e = SndSetInfo(chan, siRateMultiplier, (const void *)0x00020000);
    UnsignedFixed rm2 = 0;
    SndGetInfo(chan, siRateMultiplier, &rm2);
    printf("rate multiplier: %08lx, set %d, now %08lx\n", (unsigned long)rm, e, (unsigned long)rm2);
    short n = 0, size = 0;
    UnsignedFixed rate = 0;
    SndGetInfo(chan, siNumberChannels, &n);
    SndGetInfo(chan, siSampleSize, &size);
    SndGetInfo(chan, siSampleRate, &rate);
    printf("channel output: %d channels %d bits %08lx\n", n, size, (unsigned long)rate);
    SoundComponentData hw;
    memset(&hw, 0, sizeof(hw));
    e = SndGetInfo(chan, siHardwareFormat, &hw);
    printf("hardware format: %d '%c%c%c%c' %d channels %d bits %08lx\n", e, (char)(hw.format >> 24),
           (char)(hw.format >> 16), (char)(hw.format >> 8), (char)hw.format, hw.numChannels, hw.sampleSize,
           (unsigned long)hw.sampleRate);
    e = SndGetInfo(chan, 'zzzz', &v);
    printf("unknown channel selector: %d\n", e);
    e = SndGetInfo(NULL, siVolume, &v);
    printf("no channel: %d\n", e);
    SndDisposeChannel(chan, true);

    v = 0;
    e = GetSoundOutputInfo(NULL, siHardwareVolume, &v);
    printf("hardware volume: %d %08lx\n", e, (unsigned long)v);
    e = SetSoundOutputInfo(NULL, siHardwareVolume, (const void *)0x00800080);
    long level = 0;
    GetDefaultOutputVolume(&level);
    printf("set hardware volume: %d, default output volume about half %d\n", e,
           labs((level >> 16) - 0x80) < 4 && labs((level & 0xffff) - 0x80) < 4);
    SetDefaultOutputVolume(0x02000200);
    GetDefaultOutputVolume(&level);
    printf("too loud: %08lx\n", (unsigned long)level);
    SetDefaultOutputVolume(0x01000100);
    short mute = 7;
    e = GetSoundOutputInfo(NULL, siHardwareMute, &mute);
    printf("hardware mute: %d %d\n", e, mute);
    n = size = 0;
    rate = 0;
    GetSoundOutputInfo(NULL, siNumberChannels, &n);
    GetSoundOutputInfo(NULL, siSampleSize, &size);
    GetSoundOutputInfo(NULL, siSampleRate, &rate);
    printf("output device: %d channels %d bits %08lx\n", n, size, (unsigned long)rate);
    e = GetSoundOutputInfo(NULL, 'zzzz', &v);
    printf("unknown output selector: %d\n", e);
    unsigned long flags = 0;
    e = SoundManagerGetInfo(siSupportedExtendedFlags, &flags);
    printf("supported extended flags: %d %08lx\n", e, flags);
    SoundInfoList list = {0, NULL};
    e = GetSoundOutputInfo(NULL, siSampleSizeAvailable, &list);
    printf("sample sizes: %d count %d, first %d\n", e, list.count, list.infoHandle ? ((short *)*list.infoHandle)[0] : 0);
    list.count = 0;
    e = GetSoundOutputInfo(NULL, siSampleRateAvailable, &list);
    int has_44100 = 0;
    for (int k = 0; k < list.count; ++k) has_44100 |= ((UnsignedFixed *)*list.infoHandle)[k] == rate44khz;
    printf("sample rates: %d, 44100 Hz %d\n", e, has_44100);
    printf("8-bit output: %d, 1 channel: %d\n", SetSoundOutputInfo(NULL, siSampleSize, (const void *)8),
           SetSoundOutputInfo(NULL, siNumberChannels, (const void *)1));
    printf("not a device: %d\n", GetSoundOutputInfo((Component)0x12345, siHardwareVolume, &v));
    e = SoundManagerSetInfo(siSupportedExtendedFlags, (const void *)0);
    printf("set extended flags: %d\n", e);
    printf("multiply and divide: %08lx\n", (unsigned long)UnsignedFixedMulDiv(0x00020000, 0x00030000, 0x00040000));

    Handle prefs = NewHandle(4);
    memcpy(*prefs, "abcd", 4);
    e = SetSoundPreference('scpt', (unsigned char *)"\004Test", prefs);
    Handle back = NewHandle(0);
    OSErr e2 = GetSoundPreference('scpt', (unsigned char *)"\004Test", back);
    printf("preference: set %d get %d size %ld %.4s\n", e, e2, (long)GetHandleSize(back),
           GetHandleSize(back) >= 4 ? (char *)*back : "");
    e = GetSoundPreference('scpt', (unsigned char *)"\005Other", back);
    printf("missing preference: %d\n", e);
    char path[1024];
    snprintf(path, sizeof(path), "%s/Library/Preferences/Sound Preferences", getenv("HOME") ? getenv("HOME") : "");
    printf("preferences file: %s\n", access(path, R_OK) == 0 ? "yes" : "no");

    short state = -1;
    SndGetSysBeepState(&state);
    printf("beep state: %d\n", state);
    v = 0;
    GetSysBeepVolume(&v);
    e = SetSysBeepVolume(0x00800080);
    level = 0;
    GetSysBeepVolume(&level);
    printf("beep volume: %08lx, set %d, now %08lx\n", (unsigned long)v, e, (unsigned long)level);
    e = SndSetSysBeepState(4);
    state = -1;
    SndGetSysBeepState(&state);
    printf("beep state 4: %d state %d\n", e, state);
    SetSysBeepVolume(0x00400080);
    GetSysBeepVolume(&v);
    SetSysBeepVolume(0x02000200);
    GetSysBeepVolume(&level);
    printf("beep volume: %08lx %08lx\n", (unsigned long)v, (unsigned long)level);
    e = SndSetSysBeepState(sysBeepEnable | sysBeepSynchronous);
    state = -1;
    SndGetSysBeepState(&state);
    printf("synchronous beeps: %d state %d\n", e, state);
    SetSysBeepVolume(0x01000100);
    SysBeep(30);
    double peak = 0;
    int silent = 0, taps = taps_seen(&peak, &silent);
    for (int k = 0; k < 100 && taps >= 0 && peak <= 0.02; ++k) {
        usleep(50000);
        taps = taps_seen(&peak, &silent);
    }
    printf("after a beep: %d output, rendered audible %s, device silent %s\n", taps, peak > 0.02 ? "yes" : "no",
           silent ? "yes" : "no");
    SndSetSysBeepState(sysBeepDisable);
    SysBeep(30);
    usleep(300000);
    printf("after a disabled beep: %d output\n", taps_seen(&peak, &silent));
    SndSetSysBeepState(sysBeepEnable);

    path_for(path, sizeof(path), "scp-alert.aiff");
    write_aiff(path);
    FSRef ref;
    SystemSoundActionID id = 0;
    e = FSPathMakeRef((const UInt8 *)path, &ref, NULL);
    OSStatus s = e ? e : SystemSoundGetActionID(&ref, &id);
    printf("custom sound: %d %s\n", (int)s, id ? "has an ID" : "no ID");
    s = SystemSoundSetCompletionRoutine(id, NULL, NULL, sound_done, (void *)0x1234);
    printf("completion routine: %d\n", (int)s);
    SystemSoundPlay(id);
    for (int k = 0; k < 60 && !completions; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf("completion: %d, ID matches %s, user data %lx\n", completions, completed_id == id ? "yes" : "no",
           (unsigned long)completed_data);
    SystemSoundRemoveCompletionRoutine(id);
    s = SystemSoundRemoveActionID(id);
    OSStatus s2 = SystemSoundRemoveActionID(id);
    printf("remove: %d, again %d\n", (int)s, (int)s2);
    return 0;
}
