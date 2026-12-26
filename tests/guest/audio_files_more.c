// sdk: 10.6
// AudioFile creation (URL and FSRef), writing, user data and callbacks; ExtAudioFile creation and
// asynchronous writes; AudioFileStream with its listener and packet callbacks; GetNameFromSoundBank;
// the host's QuickTime movie AudioFileComponent; CAShow; CAClock listeners and bar/beat
// conversions; AudioServices properties; and OpenAL's proc-address lookups. Expected values come
// from the same program built natively for the host, except that a CFStringRef property is 4 bytes
// and an AudioFramePacketTranslation 20 for the guest (8 and 24 on the host), and that the deprecated
// component calls taking an FSRef, a refnum or read callbacks are converted to their replacements
// (the host's movie component answers badComponentSelector to them): the replacement
// AudioFileComponentFileDataIsThisFormat gives 1 for the same bytes, a create over an existing file
// gives dupFNErr (-48) as AudioFileCreate does on the host, and an unknown refnum gives rfNumErr (-51).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioToolbox/AudioFileComponent.h>
#include <CoreServices/CoreServices.h>
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char home[1024];

static CFURLRef url_in_home(const char *name)
{
    char path[1100];
    snprintf(path, sizeof(path), "%s/%s", home, name);
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
}

static const AudioStreamBasicDescription pcm = {
    22050, kAudioFormatLinearPCM,
    kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked | kAudioFormatFlagIsBigEndian, 2, 1, 2, 1, 16, 0};

static SInt16 samples[1000];

static void fill(void)
{
    for (int k = 0; k < 1000; ++k) samples[k] = (SInt16)(k * 13);
}

static void audio_files(void)
{
    CFURLRef url = url_in_home("a.aif");
    AudioFileID file = NULL;
    OSStatus s = AudioFileCreateWithURL(url, kAudioFileAIFFType, &pcm, kAudioFileFlags_EraseFile, &file);
    printf("create with url: %d\n", (int)s);
    UInt32 packets = 1000;
    s = AudioFileWritePackets(file, false, sizeof(samples), NULL, 0, &packets, samples);
    printf("write packets: %d %u\n", (int)s, (unsigned)packets);
    UInt32 bytes = 4;
    const char tail[4] = {1, 2, 3, 4};
    s = AudioFileWriteBytes(file, false, 2000, &bytes, tail);
    printf("write bytes: %d %u\n", (int)s, (unsigned)bytes);
    const char note[] = "made by audio_files_more";
    printf("set user data: %d\n", (int)AudioFileSetUserData(file, 'ANNO', 0, sizeof(note), note));
    UInt32 count = 99;
    printf("count user data: %d %u\n", (int)AudioFileCountUserData(file, 'ANNO', &count), (unsigned)count);
    UInt32 size = 0;
    printf("user data size: %d %u\n", (int)AudioFileGetUserDataSize(file, 'ANNO', 0, &size), (unsigned)size);
    char back[64] = "";
    size = sizeof(back);
    s = AudioFileGetUserData(file, 'ANNO', 0, &size, back);
    printf("get user data: %d %u \"%s\"\n", (int)s, (unsigned)size, back);
    printf("remove user data: %d\n", (int)AudioFileRemoveUserData(file, 'ANNO', 0));
    count = 99;
    printf("count after remove: %d %u\n", (int)AudioFileCountUserData(file, 'ANNO', &count), (unsigned)count);
    printf("optimize: %d\n", (int)AudioFileOptimize(file));
    printf("close: %d\n", (int)AudioFileClose(file));
    s = AudioFileOpenURL(url, kAudioFileReadPermission, 0, &file);
    UInt64 total = 0;
    size = sizeof(total);
    AudioFileGetProperty(file, kAudioFilePropertyAudioDataPacketCount, &size, &total);
    SInt16 first[4] = {0, 0, 0, 0};
    bytes = sizeof(first);
    packets = 4;
    AudioFileReadPackets(file, false, &bytes, NULL, 10, &packets, first);
    printf("reopen: %d packets %llu read %u: %d %d\n", (int)s, (unsigned long long)total, (unsigned)packets,
           (SInt16)CFSwapInt16BigToHost(first[0]), (SInt16)CFSwapInt16BigToHost(first[1]));
    AudioFileClose(file);
    CFRelease(url);

    FSRef dir, made;
    printf("home ref: %d\n", (int)FSPathMakeRef((const UInt8 *)home, &dir, NULL));
    s = AudioFileCreate(&dir, CFSTR("b.aif"), kAudioFileAIFFType, &pcm, 0, &made, &file);
    printf("create with fsref: %d\n", (int)s);
    if (!s) AudioFileClose(file);
    UInt8 path[1100] = "";
    FSRefMakePath(&made, path, sizeof(path));
    const char *leaf = strrchr((const char *)path, '/');
    printf("new file ref names: %s\n", leaf ? leaf + 1 : "?");
    printf("create existing: %d\n", (int)AudioFileCreate(&dir, CFSTR("b.aif"), kAudioFileAIFFType, &pcm, 0, &made, &file));
    printf("create existing, erase flag: %d\n",
           (int)AudioFileCreate(&dir, CFSTR("b.aif"), kAudioFileAIFFType, &pcm, kAudioFileFlags_EraseFile, &made, &file));
    s = AudioFileInitialize(&made, kAudioFileAIFFType, &pcm, 0, &file);
    printf("initialize existing: %d\n", (int)s);
    if (!s) AudioFileClose(file);
}

static unsigned char memory[65536];
static SInt64 memory_size;
static unsigned reads, writes;

static OSStatus mem_read(void *client, SInt64 position, UInt32 count, void *buffer, UInt32 *actual)
{
    if ((intptr_t)client != 0x5150) return -1;
    ++reads;
    if (position >= memory_size) {
        *actual = 0;
        return -39;
    }
    if (position + count > memory_size) count = (UInt32)(memory_size - position);
    memcpy(buffer, memory + position, count);
    *actual = count;
    return noErr;
}

static OSStatus mem_write(void *client, SInt64 position, UInt32 count, const void *buffer, UInt32 *actual)
{
    if ((intptr_t)client != 0x5150 || position + count > (SInt64)sizeof(memory)) return -1;
    ++writes;
    memcpy(memory + position, buffer, count);
    if (position + count > memory_size) memory_size = position + count;
    *actual = count;
    return noErr;
}

static SInt64 mem_get_size(void *client)
{
    return memory_size;
}

static OSStatus mem_set_size(void *client, SInt64 size)
{
    memory_size = size;
    return noErr;
}

static void callbacks(void)
{
    AudioFileID file = NULL;
    OSStatus s = AudioFileInitializeWithCallbacks((void *)0x5150, mem_read, mem_write, mem_get_size, mem_set_size,
                                                  kAudioFileWAVEType, &(AudioStreamBasicDescription){
                                                      22050, kAudioFormatLinearPCM,
                                                      kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1,
                                                      2, 1, 16, 0},
                                                  0, &file);
    printf("initialize with callbacks: %d\n", (int)s);
    UInt32 packets = 1000;
    s = AudioFileWritePackets(file, false, sizeof(samples), NULL, 0, &packets, samples);
    printf("callback write: %d %u\n", (int)s, (unsigned)packets);
    AudioFileClose(file);
    printf("memory file: %lld bytes, writes %s, RIFF %s\n", (long long)memory_size, writes ? "yes" : "no",
           memcmp(memory, "RIFF", 4) ? "no" : "yes");
    s = AudioFileOpenWithCallbacks((void *)0x5150, mem_read, NULL, mem_get_size, NULL, 0, &file);
    AudioStreamBasicDescription format;
    UInt32 size = sizeof(format);
    AudioFileGetProperty(file, kAudioFilePropertyDataFormat, &size, &format);
    printf("reopen with callbacks: %d rate %.0f bits %u reads %s\n", (int)s, format.mSampleRate,
           (unsigned)format.mBitsPerChannel, reads ? "yes" : "no");
    AudioFileClose(file);
}

static void ext_files(void)
{
    CFURLRef url = url_in_home("c.caf");
    ExtAudioFileRef ext = NULL;
    OSStatus s = ExtAudioFileCreateWithURL(url, kAudioFileCAFType, &pcm, NULL, kAudioFileFlags_EraseFile, &ext);
    printf("ext create with url: %d\n", (int)s);
    printf("write async init: %d\n", (int)ExtAudioFileWriteAsync(ext, 0, NULL));
    AudioStreamBasicDescription client = {22050, kAudioFormatLinearPCM,
                                          kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
    ExtAudioFileSetProperty(ext, kExtAudioFileProperty_ClientDataFormat, sizeof(client), &client);
    struct {
        UInt32 n;
        AudioBuffer b;
    } list = {1, {1, sizeof(samples), samples}};
    printf("write async: %d\n", (int)ExtAudioFileWriteAsync(ext, 1000, (AudioBufferList *)&list));
    printf("ext dispose: %d\n", (int)ExtAudioFileDispose(ext));
    s = ExtAudioFileOpenURL(url, &ext);
    SInt64 frames = 0;
    UInt32 size = sizeof(frames);
    ExtAudioFileGetProperty(ext, kExtAudioFileProperty_FileLengthFrames, &size, &frames);
    printf("ext reopen: %d frames %lld\n", (int)s, (long long)frames);
    ExtAudioFileDispose(ext);
    CFRelease(url);
    FSRef dir;
    FSPathMakeRef((const UInt8 *)home, &dir, NULL);
    s = ExtAudioFileCreateNew(&dir, CFSTR("d.caf"), kAudioFileCAFType, &pcm, NULL, &ext);
    printf("ext create new: %d\n", (int)s);
    if (!s) ExtAudioFileDispose(ext);
    printf("ext create new existing: %d\n", (int)ExtAudioFileCreateNew(&dir, CFSTR("d.caf"), kAudioFileCAFType, &pcm,
                                                                        NULL, &ext));
}

static unsigned listened, ready, stream_packets_seen, stream_bytes;
static AudioFileStreamID the_stream;
static int stream_matches = 1;

static void stream_property(void *client, AudioFileStreamID stream, AudioFileStreamPropertyID id, UInt32 *flags)
{
    if ((intptr_t)client != 0x77 || stream != the_stream) stream_matches = 0;
    ++listened;
    if (id == kAudioFileStreamProperty_ReadyToProducePackets) ++ready;
}

static void stream_packets(void *client, UInt32 bytes, UInt32 count, const void *data,
                           AudioStreamPacketDescription *descriptions)
{
    if ((intptr_t)client != 0x77) stream_matches = 0;
    stream_packets_seen += count;
    stream_bytes += bytes;
    const SInt16 *p = data;
    if (stream_packets_seen == count && (p[0] != samples[0] || p[1] != samples[1])) stream_matches = 0;
}

static void streams(void)
{
    OSStatus s = AudioFileStreamOpen((void *)0x77, stream_property, stream_packets, kAudioFileWAVEType, &the_stream);
    printf("stream open: %d\n", (int)s);
    s = AudioFileStreamParseBytes(the_stream, 60, memory, 0);
    s |= AudioFileStreamParseBytes(the_stream, (UInt32)memory_size - 60, memory + 60, 0);
    printf("stream parse: %d listened %s ready %u packets %u bytes %u callbacks matched %s\n", (int)s,
           listened ? "yes" : "no", ready, stream_packets_seen, stream_bytes, stream_matches ? "yes" : "no");
    AudioStreamBasicDescription format;
    UInt32 size = sizeof(format);
    s = AudioFileStreamGetProperty(the_stream, kAudioFileStreamProperty_DataFormat, &size, &format);
    printf("stream format: %d rate %.0f\n", (int)s, format.mSampleRate);
    Boolean writable;
    size = 0;
    s = AudioFileStreamGetPropertyInfo(the_stream, kAudioFileStreamProperty_FormatList, &size, &writable);
    printf("stream format list info: %s\n", s ? "error" : "ok");
    size = 0;
    s = AudioFileStreamGetPropertyInfo(the_stream, kAudioFileStreamProperty_FrameToPacket, &size, &writable);
    printf("stream frame to packet info: %d %u\n", (int)s, (unsigned)size);
    AudioFramePacketTranslation t = {700, 0, 0};
    size = sizeof(t);
    s = AudioFileStreamGetProperty(the_stream, kAudioFileStreamProperty_FrameToPacket, &size, &t);
    printf("stream frame 700: %d %u packet %lld offset %u\n", (int)s, (unsigned)size, (long long)t.mPacket,
           (unsigned)t.mFrameOffsetInPacket);
    AudioFramePacketTranslation u = {0, 321, 0};
    size = sizeof(u);
    s = AudioFileStreamGetProperty(the_stream, kAudioFileStreamProperty_PacketToFrame, &size, &u);
    printf("stream packet 321: %d frame %lld\n", (int)s, (long long)u.mFrame);
    printf("stream close: %d\n", (int)AudioFileStreamClose(the_stream));
}

static void sound_bank(void)
{
    FSRef bank;
    OSStatus s = FSPathMakeRef(
        (const UInt8 *)"/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.dls", &bank,
        NULL);
    CFStringRef name = NULL;
    if (!s) s = GetNameFromSoundBank(&bank, &name);
    char text[128] = "";
    if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf("sound bank name: %d \"%s\"\n", (int)s, text);
    if (name) CFRelease(name);
    FSRef dir;
    FSPathMakeRef((const UInt8 *)home, &dir, NULL);
    printf("sound bank of a folder: %d\n", (int)GetNameFromSoundBank(&dir, &name));
}

static const unsigned char mov[28] = {0, 0, 0, 20, 'f', 't', 'y', 'p', 'q', 't', ' ', ' ', 0, 0, 2, 0,
                                      'q', 't', ' ', ' ', 0, 0, 0, 8, 'w', 'i', 'd', 'e'};

static OSStatus mov_read(void *client, SInt64 position, UInt32 count, void *buffer, UInt32 *actual)
{
    if ((intptr_t)client != 0x4d4f || position >= (SInt64)sizeof(mov)) {
        *actual = 0;
        return (intptr_t)client != 0x4d4f ? -1 : -39;
    }
    if (position + count > sizeof(mov)) count = (UInt32)(sizeof(mov) - position);
    memcpy(buffer, mov + position, count);
    *actual = count;
    return noErr;
}

static SInt64 mov_size(void *client)
{
    return sizeof(mov);
}

static void components(void)
{
    AudioComponentDescription d = {'afil', 'MooV', kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent comp = AudioComponentFindNext(NULL, &d);
    AudioFileComponent file = NULL;
    printf("movie component: %s\n", comp && !AudioComponentInstanceNew(comp, &file) ? "yes" : "no");
    if (!file) return;
    UInt32 result = 99;
    printf("extension mov: %d %u\n", (int)AudioFileComponentExtensionIsThisFormat(file, CFSTR("mov"), &result),
           (unsigned)result);
    result = 99;
    printf("extension wav: %d %u\n", (int)AudioFileComponentExtensionIsThisFormat(file, CFSTR("wav"), &result),
           (unsigned)result);
    result = 99;
    printf("movie data: %d %u\n", (int)AudioFileComponentFileDataIsThisFormat(file, sizeof(mov), mov, &result),
           (unsigned)result);
    UInt32 size = 0;
    printf("type name size: %d %u\n",
           (int)AudioFileComponentGetGlobalInfoSize(file, kAudioFileComponent_FileTypeName, 0, NULL, &size),
           (unsigned)size);
    CFStringRef name = NULL;
    size = sizeof(name);
    OSStatus s = AudioFileComponentGetGlobalInfo(file, kAudioFileComponent_FileTypeName, 0, NULL, &size, &name);
    char text[64] = "";
    if (name) CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
    printf("type name: %d %u \"%s\"\n", (int)s, (unsigned)size, text);
    CFArrayRef extensions = NULL;
    size = sizeof(extensions);
    s = AudioFileComponentGetGlobalInfo(file, kAudioFileComponent_ExtensionsForType, 0, NULL, &size, &extensions);
    printf("extensions: %d count %ld\n", (int)s, extensions ? (long)CFArrayGetCount(extensions) : -1L);
    size = 0;
    s = AudioFileComponentGetGlobalInfoSize(file, kAudioFileComponent_FastDispatchTable, 0, NULL, &size);
    printf("fast dispatch table: %s\n", s ? "refused" : "given");
    UInt32 writable = 0;
    size = 0;
    printf("format info before open: %d %u\n",
           (int)AudioFileComponentGetPropertyInfo(file, kAudioFilePropertyDataFormat, &size, &writable), (unsigned)size);
    result = 99;
    s = AudioFileComponentDataIsThisFormat(file, (void *)0x4d4f, mov_read, NULL, mov_size, NULL, &result);
    printf("callback data is movie: %d %u\n", (int)s, (unsigned)result);
    CFURLRef missing = url_in_home("none.mov");
    printf("open a missing movie: %s\n", AudioFileComponentOpenURL(file, missing, kAudioFileReadPermission, -1) ? "error" : "ok");
    CFRelease(missing);
    FSRef dir, made;
    FSPathMakeRef((const UInt8 *)home, &dir, NULL);
    printf("component create existing: %d\n",
           (int)AudioFileComponentCreate(file, &dir, CFSTR("b.aif"), &pcm, 0, &made));
    printf("file is this format, bad refnum: %d\n", (int)AudioFileComponentFileIsThisFormat(file, 31000, &result));
    char path[1100];
    snprintf(path, sizeof(path), "%s/e.mov", home);
    FILE *f = fopen(path, "wb");
    fwrite(mov, 1, sizeof(mov), f);
    fclose(f);
    FSRef movie;
    FSIORefNum fork = 0;
    HFSUniStr255 data_fork;
    FSGetDataForkName(&data_fork);
    if (!FSPathMakeRef((const UInt8 *)path, &movie, NULL) &&
        !FSOpenFork(&movie, data_fork.length, data_fork.unicode, fsRdPerm, &fork)) {
        result = 99;
        s = AudioFileComponentFileIsThisFormat(file, fork, &result);
        printf("file is this format, movie fork: %d %u\n", (int)s, (unsigned)result);
        FSCloseFork(fork);
    }
    printf("close: %d\n", (int)AudioFileComponentCloseFile(file));
    AudioComponentInstanceDispose(file);
}

static volatile unsigned started, stopped, others;

static void clock_listener(void *user, CAClockMessage message, const void *param)
{
    if ((intptr_t)user != 0x99) ++others;
    else if (message == kCAClockMessage_Started) ++started;
    else if (message == kCAClockMessage_Stopped) ++stopped;
}

static void clocks(void)
{
    CAClockRef clock = NULL;
    printf("clock new: %d\n", (int)CAClockNew(0, &clock));
    printf("add listener: %d\n", (int)CAClockAddListener(clock, clock_listener, (void *)0x99));
    CAClockStart(clock);
    for (int k = 0; k < 50 && !started; ++k) usleep(10000);
    CAClockStop(clock);
    for (int k = 0; k < 50 && !stopped; ++k) usleep(10000);
    printf("listener heard start %s stop %s, wrong user data %u\n", started ? "yes" : "no", stopped ? "yes" : "no",
           others);
    printf("remove listener: %d\n", (int)CAClockRemoveListener(clock, clock_listener, (void *)0x99));
    printf("remove again: %s\n", CAClockRemoveListener(clock, clock_listener, (void *)0x99) ? "error" : "ok");
    CABarBeatTime bbt;
    memset(&bbt, 0xff, sizeof(bbt));
    OSStatus s = CAClockBeatsToBarBeatTime(clock, 4.5, 480, &bbt);
    printf("beats 4.5: %d %d.%u.%u/%u\n", (int)s, (int)bbt.bar, bbt.beat, bbt.subbeat, bbt.subbeatDivisor);
    CABarBeatTime in = {3, 2, 120, 480, 0};
    CAClockBeats beats = -1;
    s = CAClockBarBeatTimeToBeats(clock, &in, &beats);
    printf("3.2.120: %d %.3f beats\n", (int)s, beats);
    CAClockDispose(clock);
}

static void services_and_shows(void)
{
    SystemSoundID none = 0, sound = 0;
    UInt32 size = 0;
    Boolean writable = 9;
    CFURLRef url = url_in_home("a.aif");
    OSStatus s = AudioServicesCreateSystemSoundID(url, &sound);
    printf("system sound: %d %d\n", (int)s, sound != 0);
    CFRelease(url);
    s = AudioServicesGetPropertyInfo(kAudioServicesPropertyIsUISound, sizeof(sound), &sound, &size, &writable);
    printf("ui sound info: %d %u %d\n", (int)s, (unsigned)size, writable);
    UInt32 value = 9;
    size = sizeof(value);
    s = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, sizeof(sound), &sound, &size, &value);
    printf("ui sound: %d %u\n", (int)s, (unsigned)value);
    value = 0;
    s = AudioServicesSetProperty(kAudioServicesPropertyIsUISound, sizeof(sound), &sound, sizeof(value), &value);
    AudioServicesGetProperty(kAudioServicesPropertyIsUISound, sizeof(sound), &sound, &size, &value);
    printf("no longer a ui sound: %d %u\n", (int)s, (unsigned)value);
    printf("dispose: %d\n", (int)AudioServicesDisposeSystemSoundID(sound));
    value = 9;
    size = sizeof(value);
    s = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, sizeof(none), &none, &size, &value);
    printf("ui sound of no sound: %d\n", (int)s);
    printf("set a bogus property: %d\n", (int)AudioServicesSetProperty('bogs', 0, NULL, sizeof(value), &value));
    AUGraph graph = NULL;
    NewAUGraph(&graph);
    char path[1100];
    snprintf(path, sizeof(path), "%s/show.txt", home);
    FILE *f = fopen(path, "w+");
    CAShowFile(graph, f);
    long shown = ftell(f);
    fflush(stdout);
    int out = dup(1);
    dup2(fileno(f), 1);
    CAShow(graph);
    fflush(stdout);
    dup2(out, 1);
    close(out);
    fseek(f, 0, SEEK_END);
    printf("show to a file: %d, show: %d\n", shown > 0, ftell(f) > shown);
    fclose(f);
    DisposeAUGraph(graph);
}

static void openal(void)
{
    printf("alBufferDataStatic: %s\n", alGetProcAddress("alBufferDataStatic") ? "found" : "missing");
    printf("alGenBuffers: %s\n", alGetProcAddress("alGenBuffers") ? "found" : "missing");
    printf("alNoSuchFunction: %s\n", alGetProcAddress("alNoSuchFunction") ? "found" : "missing");
    typedef ALdouble (*rate_fn)(void);
    rate_fn rate = (rate_fn)alcGetProcAddress(NULL, "alcMacOSXGetMixerOutputRate");
    printf("alcMacOSXGetMixerOutputRate: %s\n", rate ? "found" : "missing");
    printf("alcNoSuchFunction: %s\n", alcGetProcAddress(NULL, "alcNoSuchFunction") ? "found" : "missing");
}

int main(void)
{
    const char *h = getenv("HOME");
    snprintf(home, sizeof(home), "%s", h ? h : "/tmp");
    const char *made[] = {"a.aif", "b.aif", "c.caf", "d.caf", "e.mov", "show.txt"};
    for (unsigned k = 0; k < sizeof(made) / sizeof(made[0]); ++k) {
        char path[1100];
        snprintf(path, sizeof(path), "%s/%s", home, made[k]);
        unlink(path);
    }
    fill();
    audio_files();
    callbacks();
    ext_files();
    streams();
    sound_bank();
    components();
    clocks();
    services_and_shows();
    openal();
    return 0;
}
