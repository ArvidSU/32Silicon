// sdk: 10.6
// ExtAudioFile from creation to reading back: its properties, client formats that change rate, channels and sample
// type, seeking, writing, and the errors of files that cannot be opened. The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreServices/CoreServices.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char folder[256];
static SInt16 pcm[8000];
static Float32 floats[20000];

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

static AudioStreamBasicDescription format(double rate, UInt32 channels, UInt32 bits, UInt32 flags)
{
    AudioStreamBasicDescription d = {rate, kAudioFormatLinearPCM, flags | kAudioFormatFlagIsPacked,
                                     channels * bits / 8, 1, channels * bits / 8, channels, bits, 0};
    return d;
}

static void list(const char *label, ExtAudioFileRef file)
{
    static const UInt32 ids[] = {
        kExtAudioFileProperty_FileDataFormat, kExtAudioFileProperty_FileChannelLayout,
        kExtAudioFileProperty_ClientDataFormat, kExtAudioFileProperty_ClientChannelLayout,
        kExtAudioFileProperty_AudioConverter, kExtAudioFileProperty_AudioFile,
        kExtAudioFileProperty_FileMaxPacketSize, kExtAudioFileProperty_ClientMaxPacketSize,
        kExtAudioFileProperty_FileLengthFrames, kExtAudioFileProperty_IOBufferSizeBytes, 'zzzz'};
    printf("%s\n", label);
    for (unsigned k = 0; k < sizeof(ids) / sizeof(ids[0]); ++k) {
        UInt32 words[64] = {0}, size = 77;
        Boolean writable = 9;
        OSStatus s = ExtAudioFileGetPropertyInfo(file, ids[k], &size, &writable);
        printf("  %s: %s", code(ids[k]), code((UInt32)s));
        if (!s) printf(" %u bytes%s", (unsigned)size, writable ? " writable" : "");
        if (s || size > sizeof(words)) size = sizeof(words);
        s = ExtAudioFileGetProperty(file, ids[k], &size, words);
        printf(", get %s", code((UInt32)s));
        if (ids[k] == kExtAudioFileProperty_AudioConverter || ids[k] == kExtAudioFileProperty_AudioFile)
            printf(" %s", words[0] ? "given" : "none");
        else if (!s)
            for (unsigned w = 0; w < size / 4 && w < 10; ++w) printf(" %x", (unsigned)words[w]);
        printf("\n");
    }
}

static OSStatus write_frames(ExtAudioFileRef file, UInt32 frames)
{
    AudioBufferList l = {1, {{1, frames * 2, pcm}}};
    return ExtAudioFileWrite(file, frames, &l);
}

static OSStatus read_frames(ExtAudioFileRef file, UInt32 *frames, UInt32 channels, UInt32 bytes, void *data)
{
    AudioBufferList l = {1, {{channels, bytes, data}}};
    return ExtAudioFileRead(file, frames, &l);
}

static long long place(ExtAudioFileRef file)
{
    SInt64 at = -1;
    ExtAudioFileTell(file, &at);
    return at;
}

static void writing(CFURLRef url)
{
    ExtAudioFileRef file = NULL;
    AudioStreamBasicDescription d = format(22050, 1, 16, kAudioFormatFlagIsSignedInteger);
    printf("create %d\n", (int)ExtAudioFileCreateWithURL(url, kAudioFileWAVEType, &d, NULL, 1, &file));
    list("a new file", file);
    printf("client format %d",
           (int)ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(d), &d));
    printf(", write 1000 %d", (int)write_frames(file, 1000));
    printf(", 500 %d at %lld", (int)write_frames(file, 500), place(file));
    printf(", none %d", (int)write_frames(file, 0));
    printf(", seek %d at %lld", (int)ExtAudioFileSeek(file, 0), place(file));
    printf(", dispose %d\n", (int)ExtAudioFileDispose(file));
}

static void reading(CFURLRef url)
{
    ExtAudioFileRef file = NULL;
    SInt16 back[4] = {0};
    UInt32 n = 4, total = 0;
    printf("open %d\n", (int)ExtAudioFileOpenURL(url, &file));
    list("to read", file);
    printf("without a client format: %d", (int)read_frames(file, &n, 1, sizeof(back), back));
    printf(" %u frames %d %d, write %d\n", (unsigned)n, back[1], back[3], (int)write_frames(file, 4));
    AudioStreamBasicDescription d = format(44100, 2, 32, kAudioFormatFlagIsFloat);
    printf("client format %d",
           (int)ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(d), &d));
    printf(", back to the start %d\n", (int)ExtAudioFileSeek(file, 0));
    list("converting", file);
    for (int k = 0; k < 100; ++k) {
        n = 512;
        if (read_frames(file, &n, 2, 512 * 8, floats) || !n) break;
        total += n;
    }
    printf("twice the frames %d", abs((int)total - 3000) < 20);
    n = 512;
    printf(", at the end %d", (int)read_frames(file, &n, 2, 512 * 8, floats));
    printf(" %u frames\n", (unsigned)n);
    printf("seek past the end %d at %lld", (int)ExtAudioFileSeek(file, 999999), place(file));
    printf(", before the start %d at %lld\n", (int)ExtAudioFileSeek(file, -5), place(file));
    memset(&d, 0, sizeof(d));
    printf("set: no format %s",
           code((UInt32)ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(d), &d)));
    printf(", the file's format %s",
           code((UInt32)ExtAudioFileSetProperty(file, kExtAudioFileProperty_FileDataFormat, sizeof(d), &d)));
    printf(", unknown %s\n", code((UInt32)ExtAudioFileSetProperty(file, 'zzzz', 4, &d)));
    ExtAudioFileDispose(file);
}

static void converting(void)
{
    ExtAudioFileRef file = NULL;
    CFURLRef url = url_of("b.aif");
    AudioStreamBasicDescription d =
        format(44100, 2, 16, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsBigEndian);
    AudioStreamBasicDescription client = format(22050, 1, 32, kAudioFormatFlagIsFloat);
    printf("create AIFF %d", (int)ExtAudioFileCreateWithURL(url, kAudioFileAIFFType, &d, NULL, 1, &file));
    printf(", client format %d",
           (int)ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(client), &client));
    for (int k = 0; k < 4000; ++k) floats[k] = 0.25f;
    AudioBufferList l = {1, {{1, 4000 * 4, floats}}};
    printf(", write %d", (int)ExtAudioFileWrite(file, 4000, &l));
    printf(", dispose %d\n", (int)ExtAudioFileDispose(file));
    printf("open %d", (int)ExtAudioFileOpenURL(url, &file));
    SInt64 frames = 0;
    UInt32 size = sizeof(frames), n = 1;
    SInt16 back[2] = {0, 0};
    ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileLengthFrames, &size, &frames);
    printf(", %lld frames, seek %d", (long long)frames, (int)ExtAudioFileSeek(file, 4000));
    read_frames(file, &n, 2, sizeof(back), back);
    int left = (SInt16)CFSwapInt16BigToHost((UInt16)back[0]), right = (SInt16)CFSwapInt16BigToHost((UInt16)back[1]);
    printf(", both channels alike %d, near 8192 %d\n", left == right, abs(left - 8192) < 50);
    ExtAudioFileDispose(file);
    CFRelease(url);
}

static void errors(CFURLRef url)
{
    ExtAudioFileRef file = NULL;
    FSRef ref;
    FSPathMakeRef((const UInt8 *)path_of("a.wav"), &ref, NULL);
    printf("open an FSRef %d", (int)ExtAudioFileOpen(&ref, &file));
    AudioFileID inside = NULL;
    AudioFileTypeID type = 0;
    UInt32 four = sizeof(inside);
    ExtAudioFileGetProperty(file, kExtAudioFileProperty_AudioFile, &four, &inside);
    printf(", the file inside it %d", (int)AudioFileGetProperty(inside, kAudioFilePropertyFileFormat, &four, &type));
    printf(" %s", code(type));
    SInt64 frames = 0;
    UInt32 size = sizeof(frames);
    ExtAudioFileGetProperty(file, kExtAudioFileProperty_FileLengthFrames, &size, &frames);
    printf(", %lld frames\n", (long long)frames);
    ExtAudioFileDispose(file);
    FILE *f = fopen(path_of("text.aif"), "w");
    fputs("this is not a sound file at all, only text that goes on for a while", f);
    fclose(f);
    FSPathMakeRef((const UInt8 *)path_of("text.aif"), &ref, NULL);
    printf("text %s", code((UInt32)ExtAudioFileOpen(&ref, &file)));
    unlink(path_of("text.aif"));
    printf(", deleted since %d", (int)ExtAudioFileOpen(&ref, &file));
    memset(&ref, 0, sizeof(ref));
    printf(", no FSRef %d", (int)ExtAudioFileOpen(&ref, &file));
    CFURLRef other = url_of("missing.wav");
    printf(", the URL of no file %d\n", (int)ExtAudioFileOpenURL(other, &file));
    CFRelease(other);
    other = url_of("no folder/a.wav");
    AudioStreamBasicDescription d = format(22050, 1, 16, kAudioFormatFlagIsSignedInteger);
    printf("create in no folder %s", code((UInt32)ExtAudioFileCreateWithURL(other, kAudioFileWAVEType, &d, NULL, 1, &file)));
    printf(", over a file %d\n", (int)ExtAudioFileCreateWithURL(url, kAudioFileWAVEType, &d, NULL, 0, &file));
    CFRelease(other);
    printf("nothing open: info %d, dispose %d\n",
           (int)ExtAudioFileGetPropertyInfo(NULL, kExtAudioFileProperty_FileDataFormat, &size, NULL),
           (int)ExtAudioFileDispose(NULL));
}

int main(void)
{
    snprintf(folder, sizeof(folder), "/tmp/ext_audio_file_%d", (int)getpid());
    mkdir(folder, 0755);
    for (int k = 0; k < 8000; ++k) pcm[k] = (SInt16)(k * 4);
    CFURLRef url = url_of("a.wav");
    writing(url);
    reading(url);
    converting();
    errors(url);
    CFRelease(url);
    unlink(path_of("a.wav"));
    unlink(path_of("b.aif"));
    rmdir(folder);
    return 0;
}
