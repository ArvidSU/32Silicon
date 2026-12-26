// sdk: 10.6
// AudioFileGetPropertyInfo and AudioFileGetProperty for every property of AIFF, WAVE, CAF and NeXT files, and
// AudioFileOpen with an FSRef: hints, permissions and files that are not sound. The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char folder[256];
static SInt16 samples[2000];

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

static const char *path_of(const char *name)
{
    static char path[512];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    return path;
}

static CFURLRef url_of(const char *name)
{
    const char *path = path_of(name);
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
}

static FSRef ref_of(const char *name)
{
    FSRef ref;
    memset(&ref, 0, sizeof(ref));
    FSPathMakeRef((const UInt8 *)path_of(name), &ref, NULL);
    return ref;
}

static void text_file(const char *name, const char *text)
{
    FILE *f = fopen(path_of(name), "w");
    fputs(text, f);
    fclose(f);
}

static void list(AudioFileID file)
{
    static const UInt32 ids[] = {
        kAudioFilePropertyFileFormat, kAudioFilePropertyDataFormat, kAudioFilePropertyIsOptimized,
        kAudioFilePropertyMagicCookieData, kAudioFilePropertyAudioDataByteCount,
        kAudioFilePropertyAudioDataPacketCount, kAudioFilePropertyMaximumPacketSize, kAudioFilePropertyDataOffset,
        kAudioFilePropertyChannelLayout, kAudioFilePropertyMarkerList, kAudioFilePropertyRegionList,
        kAudioFilePropertyPacketToFrame, kAudioFilePropertyFrameToPacket, kAudioFilePropertyPacketToByte,
        kAudioFilePropertyByteToPacket, kAudioFilePropertyChunkIDs, kAudioFilePropertyPacketSizeUpperBound,
        kAudioFilePropertyEstimatedDuration, kAudioFilePropertyBitRate, kAudioFilePropertyInfoDictionary, 'zzzz'};
    for (unsigned k = 0; k < sizeof(ids) / sizeof(ids[0]); ++k) {
        union {
            UInt32 words[64];
            Float64 number;
        } data;
        UInt32 size = 77, writable = 9;
        OSStatus s = AudioFileGetPropertyInfo(file, ids[k], &size, &writable);
        printf("  %s: %s %u bytes%s", code(ids[k]), code((UInt32)s), (unsigned)size, writable ? " writable" : "");
        memset(&data, 0, sizeof(data));
        if (s || size > sizeof(data)) size = sizeof(data);
        s = AudioFileGetProperty(file, ids[k], &size, &data);
        printf(", get %s", code((UInt32)s));
        if (ids[k] == kAudioFilePropertyEstimatedDuration) printf(" %.4f", data.number);
        else if (ids[k] == kAudioFilePropertyFileFormat) printf(" %s", code(data.words[0]));
        else if (ids[k] == kAudioFilePropertyInfoDictionary) printf(" %s", data.words[0] ? "given" : "none");
        else if (!s)
            for (unsigned w = 0; w < size / 4 && w < 10; ++w) printf(" %x", (unsigned)data.words[w]);
        printf("\n");
    }
}

static void formats(void)
{
    static const struct {
        const char *name;
        AudioFileTypeID type;
        UInt32 flags;
    } kinds[] = {{"a.aif", kAudioFileAIFFType, kAudioFormatFlagIsBigEndian},
                 {"a.wav", kAudioFileWAVEType, 0},
                 {"a.caf", kAudioFileCAFType, 0},
                 {"a.au", kAudioFileNextType, kAudioFormatFlagIsBigEndian},
                 {"big.wav", kAudioFileWAVEType, kAudioFormatFlagIsBigEndian}};
    for (int k = 0; k < 5; ++k) {
        CFURLRef url = url_of(kinds[k].name);
        AudioStreamBasicDescription d = {22050, kAudioFormatLinearPCM,
                                         kinds[k].flags | kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked,
                                         4, 1, 4, 2, 16, 0};
        AudioFileID file = NULL;
        OSStatus s = AudioFileCreateWithURL(url, kinds[k].type, &d, kAudioFileFlags_EraseFile, &file);
        printf("%s: create %s", kinds[k].name, code((UInt32)s));
        if (!s) {
            UInt32 packets = 1000;
            printf(", write %d", (int)AudioFileWritePackets(file, false, 4000, NULL, 0, &packets, samples));
            printf(" %u, close %d", (unsigned)packets, (int)AudioFileClose(file));
            printf(", open %d\n", (int)AudioFileOpenURL(url, kAudioFileReadPermission, 0, &file));
            list(file);
            AudioFileClose(file);
        } else {
            printf("\n");
        }
        CFRelease(url);
    }
}

static void try_open(const char *label, const char *name, SInt8 permission, AudioFileTypeID hint)
{
    FSRef ref = ref_of(name);
    AudioFileID file = NULL;
    OSStatus s = AudioFileOpen(&ref, permission, hint, &file);
    printf("%s: %s, %s\n", label, code((UInt32)s), file ? "a file" : "no file");
    if (file) AudioFileClose(file);
}

static void opening(void)
{
    FSRef ref = ref_of("a.aif");
    AudioFileID file = NULL;
    SInt16 two[2] = {0, 0};
    UInt32 bytes = sizeof(two), one = 1;
    printf("open to read: %d", (int)AudioFileOpen(&ref, kAudioFileReadPermission, 0, &file));
    printf(", read %d", (int)AudioFileReadBytes(file, false, 40, &bytes, two));
    printf(" %u bytes %d", (unsigned)bytes, (SInt16)CFSwapInt16BigToHost((UInt16)two[0]));
    bytes = sizeof(two);
    printf(", write %s", code((UInt32)AudioFileWriteBytes(file, false, 0, &bytes, two)));
    printf(", set %s", code((UInt32)AudioFileSetProperty(file, kAudioFilePropertyIsOptimized, 4, &one)));
    printf(", close %d\n", (int)AudioFileClose(file));
    printf("open to change: %d", (int)AudioFileOpen(&ref, kAudioFileReadWritePermission, 0, &file));
    two[0] = 0x0102;
    bytes = sizeof(two);
    printf(", write %d", (int)AudioFileWriteBytes(file, false, 0, &bytes, two));
    two[0] = 0;
    bytes = sizeof(two);
    printf(", read back %d", (int)AudioFileReadBytes(file, false, 0, &bytes, two));
    printf(" %x, close %d\n", (unsigned)two[0], (int)AudioFileClose(file));
    try_open("the wrong type as a hint", "a.aif", kAudioFileReadPermission, kAudioFileWAVEType);
    try_open("no permission", "a.aif", 0, 0);
    text_file("text.aif", "this is not a sound file at all, only text that goes on for a while");
    try_open("text", "text.aif", kAudioFileReadPermission, 0);
    try_open("text called AIFF", "text.aif", kAudioFileReadPermission, kAudioFileAIFFType);
    text_file("empty.wav", "");
    try_open("an empty file", "empty.wav", kAudioFileReadPermission, 0);
    try_open("no such file", "missing.wav", kAudioFileReadPermission, 0);
    ref = ref_of("text.aif");
    unlink(path_of("text.aif"));
    printf("a file deleted since: %d\n", (int)AudioFileOpen(&ref, kAudioFileReadPermission, 0, &file));
    CFURLRef url = url_of("missing.wav");
    printf("the URL of no file: %d\n", (int)AudioFileOpenURL(url, kAudioFileReadPermission, 0, &file));
    CFRelease(url);
    url = url_of("no folder/a.wav");
    AudioStreamBasicDescription d = {22050, kAudioFormatLinearPCM,
                                     kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 4, 1, 4, 2, 16, 0};
    printf("create in no folder: %s", code((UInt32)AudioFileCreateWithURL(url, kAudioFileWAVEType, &d, 1, &file)));
    CFRelease(url);
    url = url_of("a.wav");
    printf(", over a file: %d", (int)AudioFileCreateWithURL(url, kAudioFileWAVEType, &d, 0, &file));
    printf(", of an unknown type: %s\n", code((UInt32)AudioFileCreateWithURL(url, 'zzzz', &d, 1, &file)));
    CFRelease(url);
    printf("nothing open: info %d, close %d\n",
           (int)AudioFileGetPropertyInfo(NULL, kAudioFilePropertyDataFormat, &bytes, NULL), (int)AudioFileClose(NULL));
}

int main(void)
{
    static const char *made[] = {"a.aif", "a.wav", "a.caf", "a.au", "big.wav", "empty.wav"};
    snprintf(folder, sizeof(folder), "/tmp/audio_file_properties_%d", (int)getpid());
    mkdir(folder, 0755);
    for (int k = 0; k < 2000; ++k) samples[k] = (SInt16)CFSwapInt16HostToBig((UInt16)(k * 3));
    formats();
    opening();
    for (int k = 0; k < 6; ++k) unlink(path_of(made[k]));
    rmdir(folder);
    return 0;
}
