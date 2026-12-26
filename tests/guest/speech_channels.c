// sdk: 10.6
// Speech Synthesis Manager channels: creation, rate and pitch, GetSpeechInfo/SetSpeechInfo with the
// 32-bit structures, properties, refcons and callbacks, phonemes, dictionaries, and speech written
// to a file (at volume 0). The voice, the refcon and the callbacks can be set but not read.
// The i386-only part speaks through the runtime's
// tapped output, muted, and checks the capture statistics, the done callback after playback,
// SpeechBusy, SpeakString, pausing, stopping and kNoSpeechInterrupt, as SpeechSynthesis.h
// documents them.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#if defined(__i386__)
#include "audio_check.h"
#endif

static volatile unsigned done_calls, word_calls, wrong;
static SpeechChannel the_channel;

static void done_proc(SpeechChannel chan, SRefCon refcon)
{
    if (chan != the_channel || refcon != (SRefCon)0x5eed) ++wrong;
    ++done_calls;
}

static void word_proc(SpeechChannel chan, SRefCon refcon, SRefCon position, UInt16 length)
{
    if (chan != the_channel || refcon != (SRefCon)0x5eed) ++wrong;
    ++word_calls;
}

static void wait_done(unsigned at_least)
{
    for (int k = 0; k < 200 && done_calls < at_least; ++k) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
}

static double seconds(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

static void channel_basics(SpeechChannel chan)
{
    Fixed rate = 0, pitch = 0;
    printf("get rate: %d %s\n", (int)GetSpeechRate(chan, &rate), rate > 0 ? "positive" : "zero");
    printf("set rate: %d\n", (int)SetSpeechRate(chan, 200 << 16));
    GetSpeechRate(chan, &rate);
    printf("rate now: %d\n", (int)(rate >> 16));
    printf("get pitch: %d %s\n", (int)GetSpeechPitch(chan, &pitch), pitch > 0 ? "positive" : "zero");
    SpeechStatusInfo status;
    memset(&status, 0x77, sizeof(status));
    OSStatus s = GetSpeechInfo(chan, soStatus, &status);
    printf("status: %d busy %d paused %d size %u\n", (int)s, status.outputBusy, status.outputPaused,
           (unsigned)sizeof(status));
    SpeechErrorInfo errors;
    memset(&errors, 0x77, sizeof(errors));
    s = GetSpeechInfo(chan, soErrors, &errors);
    printf("errors: %d count %d size %u\n", (int)s, errors.count, (unsigned)sizeof(errors));
    SpeechVersionInfo version;
    memset(&version, 0, sizeof(version));
    s = GetSpeechInfo(chan, soSynthType, &version);
    printf("synth type: %d %s\n", (int)s, version.synthType ? "set" : "zero");
    VoiceSpec voice = {0, 0};
    s = GetSpeechInfo(chan, soCurrentVoice, &voice);
    printf("current voice: %d %s\n", (int)s, voice.id || voice.creator ? "set" : "zero");
    OSType mode = 0;
    s = GetSpeechInfo(chan, soInputMode, &mode);
    printf("input mode: %d %c%c%c%c\n", (int)s, (char)(mode >> 24), (char)(mode >> 16), (char)(mode >> 8), (char)mode);
    printf("set refcon: %d\n", (int)SetSpeechInfo(chan, soRefCon, (void *)0x5eed));
    SRefCon refcon = 0;
    s = GetSpeechInfo(chan, soRefCon, &refcon);
    printf("refcon: %d %s\n", (int)s, refcon == (SRefCon)0x5eed ? "same" : "different");
    printf("set done callback: %d\n", (int)SetSpeechInfo(chan, soSpeechDoneCallBack, (void *)done_proc));
    printf("set word callback: %d\n", (int)SetSpeechInfo(chan, soWordCallBack, (void *)word_proc));
    void *proc = NULL;
    GetSpeechInfo(chan, soSpeechDoneCallBack, &proc);
    printf("done callback reads back: %s\n", proc == (void *)done_proc ? "yes" : "no");
    CFTypeRef value = NULL;
    s = CopySpeechProperty(chan, kSpeechRateProperty, &value);
    double r = 0;
    if (value) CFNumberGetValue(value, kCFNumberDoubleType, &r);
    printf("rate property: %d %.0f\n", (int)s, r);
    if (value) CFRelease(value);
    value = NULL;
    s = CopySpeechProperty(chan, kSpeechStatusProperty, &value);
    CFNumberRef busy = value ? CFDictionaryGetValue(value, kSpeechStatusOutputBusy) : NULL;
    long b = -1;
    if (busy) CFNumberGetValue(busy, kCFNumberLongType, &b);
    printf("status property: %d busy %ld\n", (int)s, b);
    if (value) CFRelease(value);
    value = NULL;
    s = CopySpeechProperty(chan, kSpeechRefConProperty, &value);
    long long rc = 0;
    if (value) CFNumberGetValue(value, kCFNumberLongLongType, &rc);
    printf("refcon property: %d %s\n", (int)s, rc == 0x5eed ? "same" : "different");
    if (value) CFRelease(value);
    CFStringRef phonemes = NULL;
    s = CopyPhonemesFromText(chan, CFSTR("hello"), &phonemes);
    printf("phonemes from text: %d %s\n", (int)s, phonemes && CFStringGetLength(phonemes) > 0 ? "non-empty" : "empty");
    if (phonemes) CFRelease(phonemes);
    Handle buffer = NewHandle(0);
    long bytes = 0;
    s = TextToPhonemes(chan, "hello", 5, buffer, &bytes);
    printf("text to phonemes: %d bytes %s handle %s\n", (int)s, bytes > 0 ? "some" : "none",
           GetHandleSize(buffer) >= bytes ? "holds them" : "short");
    DisposeHandle(buffer);
    CFDictionaryRef entry = CFDictionaryCreate(NULL,
                                               (const void *[]){kSpeechDictionaryEntrySpelling, kSpeechDictionaryEntryPhonemes},
                                               (const void *[]){CFSTR("silicon"), CFSTR("_sIHlIHkAAn")}, 2,
                                               &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFArrayRef entries = CFArrayCreate(NULL, (const void **)&entry, 1, &kCFTypeArrayCallBacks);
    CFArrayRef none = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    CFDictionaryRef dictionary = CFDictionaryCreate(
        NULL,
        (const void *[]){kSpeechDictionaryLocaleIdentifier, kSpeechDictionaryModificationDate,
                         kSpeechDictionaryPronunciations, kSpeechDictionaryAbbreviations},
        (const void *[]){CFSTR("en_US"), CFSTR("2010-01-01 00:00:00 +0000"), entries, none}, 4,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    printf("use speech dictionary: %d\n", (int)UseSpeechDictionary(chan, dictionary));
}

static int quiet(SpeechChannel chan)
{
    double zero = 0;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &zero);
    OSStatus s = SetSpeechProperty(chan, kSpeechVolumeProperty, n);
    CFTypeRef back = NULL;
    CopySpeechProperty(chan, kSpeechVolumeProperty, &back);
    double got = -1;
    if (back) CFNumberGetValue(back, kCFNumberDoubleType, &got);
    printf("volume 0: %d reads %.2f\n", (int)s, got);
    return !s && got == 0;
}

static void to_file(SpeechChannel chan)
{
    if (!quiet(chan)) return;
    char path[1100];
    snprintf(path, sizeof(path), "%s/spoken.aiff", getenv("HOME"));
    unlink(path);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    OSStatus s = SetSpeechProperty(chan, kSpeechOutputToFileURLProperty, url);
    printf("output to a file: %d\n", (int)s);
    if (s) return;
    done_calls = word_calls = 0;
    s = SpeakCFString(chan, CFSTR("one two three"), NULL);
    printf("speak to the file: %d\n", (int)s);
    wait_done(1);
    struct stat st;
    printf("file done %u words %s wrong %u, file has audio %s\n", done_calls, word_calls >= 3 ? "yes" : "no", wrong,
           !stat(path, &st) && st.st_size > 8192 ? "yes" : "no");
    printf("busy after the file: %d\n", SpeechBusy());
    printf("back to sound: %d\n", (int)SetSpeechProperty(chan, kSpeechOutputToFileURLProperty, NULL));
    CFRelease(url);
}

#if defined(__i386__)
static void played(SpeechChannel chan)
{
    if (!audio_check_muted()) return;
    double one = 1;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &one);
    SetSpeechProperty(chan, kSpeechVolumeProperty, n);
    SetSpeechRate(chan, 260 << 16);
    done_calls = word_calls = 0;
    double start = seconds();
    OSStatus s = SpeakCFString(chan, CFSTR("one two three four five"), NULL);
    printf("speak through the tap: %d busy %d\n", (int)s, SpeechBusy());
    SpeechStatusInfo status;
    memset(&status, 0, sizeof(status));
    GetSpeechInfo(chan, soStatus, &status);
    printf("status while speaking: busy %d, text left %d\n", status.outputBusy, status.inputBytesLeft > 0);
    wait_done(1);
    double took = seconds() - start;
    printf("done %u words %s wrong %u after playback %s busy %d\n", done_calls, word_calls >= 5 ? "yes" : "no", wrong,
           took > 0.5 ? "yes" : "no", SpeechBusy());
    printf("system-wide busy counts it once at most: %s\n", SpeechBusySystemWide() <= 1 ? "yes" : "no");

    done_calls = 0;
    SpeakCFString(chan, CFSTR("this sentence is long enough to be paused and stopped"), NULL);
    usleep(200000);
    printf("pause: %d\n", (int)PauseSpeechAt(chan, kImmediate));
    for (int k = 0; k < 40 && SpeechBusy(); ++k) usleep(50000);
    memset(&status, 0, sizeof(status));
    GetSpeechInfo(chan, soStatus, &status);
    printf("paused: busy %d paused %d phoneme %d, speech busy %d\n", status.outputBusy, status.outputPaused,
           status.phonemeCode, SpeechBusy());
    printf("no interrupt while busy: %d\n",
           (int)SpeakBuffer(chan, "other words", 11, kNoSpeechInterrupt));
    printf("continue: %d\n", (int)ContinueSpeech(chan));
    printf("stop at the end of a word: %d\n", (int)StopSpeechAt(chan, kEndOfWord));
    wait_done(1);
    printf("stopped: done %u busy %d\n", done_calls, SpeechBusy());

    done_calls = 0;
    const char text[] = "speak text";
    printf("speak text: %d\n", (int)SpeakText(chan, text, sizeof(text) - 1));
    usleep(100000);
    printf("stop: %d\n", (int)StopSpeech(chan));
    wait_done(1);
    printf("after stop: done %u busy %d\n", done_calls, SpeechBusy());

    done_calls = 0;
    printf("speak no text: %d", (int)SpeakText(chan, "", 0));
    printf(" busy %d\n", SpeechBusy());
    usleep(100000);
    printf("nothing to finish: done %u\n", done_calls);

    printf("speak string: %d\n", (int)SpeakString((ConstStr255Param) "\014speak string"));
    printf("busy while speaking a string: %d\n", SpeechBusy());
    for (int k = 0; k < 100 && SpeechBusy(); ++k) usleep(50000);
    printf("busy after the string, polling: %d\n", SpeechBusy());
    printf("speak string empty: %d\n", (int)SpeakString((ConstStr255Param) ""));
    audio_check_taps("speech");
}
#endif

int main(void)
{
    NumVersion v = SpeechManagerVersion();
    printf("speech manager version: %02x.%02x.%02x.%02x\n", v.majorRev, v.minorAndBugRev, v.stage, v.nonRelRev);
    SpeechChannel chan = NULL;
    OSStatus s = NewSpeechChannel(NULL, &chan);
    the_channel = chan;
    printf("new channel: %d %s\n", (int)s, chan ? "non-null" : "null");
    if (!chan) return 0;
    channel_basics(chan);
    to_file(chan);
#if defined(__i386__)
    played(chan);
#endif
    printf("dispose: %d\n", (int)DisposeSpeechChannel(chan));
    return 0;
}
