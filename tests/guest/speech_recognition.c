// sdk: 10.6
// The Speech Recognition Manager as SpeechRecognition.h describes it, on a Mac where nothing
// is ever heard: the recognition system, language models, paths, phrases and words, their
// properties, containers and references, saving and loading through handles and data
// files, recognizers and listening, and the feedback calls with no feedback window. The
// answers are Mac OS X 10.7.5's. No sound input is opened. See
// docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void spelling(const char *label, SRSpeechObject o)
{
    char buf[128] = {0};
    Size n = sizeof(buf) - 1;
    OSErr err = SRGetProperty(o, kSRSpelling, buf, &n);
    printf("%s %d %d \"%.*s\"\n", label, (int)err, (int)n, (int)n, buf);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    SRRecognitionSystem sys = NULL;
    printf("bad system %d\n", (int)SROpenRecognitionSystem(&sys, 'nope'));
    printf("open %d\n", (int)SROpenRecognitionSystem(&sys, kSRDefaultRecognitionSystemID));
    short modes = -1;
    Size n = sizeof(modes);
    printf("modes %d %d\n", (int)SRGetProperty(sys, kSRFeedbackAndListeningModes, &modes, &n), modes);
    SRWord rejected = NULL;
    n = sizeof(rejected);
    printf("rejected word %d", (int)SRGetProperty(sys, kSRRejectedWord, &rejected, &n));
    spelling("", rejected);
    SRReleaseObject(rejected);

    SRLanguageModel lm = NULL;
    SRNewLanguageModel(sys, &lm, "<commands>", 10);
    spelling("model", lm);
    SRWord hello = NULL;
    SRNewWord(sys, &hello, "hello", 5);
    SRPhrase phrase = NULL;
    SRNewPhrase(sys, &phrase, "good  morning there", 19);
    long count = -1;
    printf("phrase words %d", (int)SRCountItems(phrase, &count));
    printf(" %ld\n", count);
    printf("word items %d\n", (int)SRCountItems(hello, &count));
    printf("add word %d phrase %d", (int)SRAddLanguageObject(lm, hello), (int)SRAddLanguageObject(lm, phrase));
    printf(" text %d", (int)SRAddText(lm, "open file", 9, 42));
    SRCountItems(lm, &count);
    printf(" count %ld\n", count);
    printf("phrase into word %d model into phrase %d text into word %d\n", (int)SRAddLanguageObject(hello, phrase),
           (int)SRAddLanguageObject(phrase, lm), (int)SRAddText(hello, "x", 1, 0));
    SRSpeechObject third = NULL;
    printf("indexed %d", (int)SRGetIndexedItem(lm, &third, 2));
    long refcon = 0;
    n = sizeof(refcon);
    SRGetProperty(third, kSRRefCon, &refcon, &n);
    OSType type = 0;
    n = sizeof(type);
    SRGetProperty(third, kSRLMObjType, &type, &n);
    printf(" refcon %ld type %.4s\n", refcon, (const char *)&(OSType){CFSwapInt32HostToBig(type)});
    spelling("third", third);
    SRReleaseObject(third);
    printf("out of range %d\n", (int)SRGetIndexedItem(lm, &third, 9));
    SRPath path = NULL;
    SRNewPath(sys, &path);
    SRAddLanguageObject(path, hello);
    SRAddLanguageObject(path, phrase);
    spelling("path", path);
    Boolean flag = 0;
    n = 1;
    printf("enabled %d", (int)SRGetProperty(hello, kSREnabled, &flag, &n));
    printf(" %d", flag);
    flag = 1;
    printf(" optional set %d", (int)SRSetProperty(hello, kSROptional, &flag, 1));
    flag = 0;
    n = 1;
    SRGetProperty(hello, kSROptional, &flag, &n);
    printf(" %d", flag);
    SRRejectionLevel level = 0;
    n = 2;
    SRGetProperty(hello, kSRRejectionLevel, &level, &n);
    printf(" level %d", level);
    level = 101;
    printf(" bad level %d", (int)SRSetProperty(hello, kSRRejectionLevel, &level, 2));
    printf(" bad selector %d short refcon %d spelling %d\n", (int)SRSetProperty(hello, 'zzzz', &type, 4),
           (int)SRSetProperty(hello, kSRRefCon, &refcon, 2), (int)SRSetProperty(phrase, kSRSpelling, "x", 1));
    n = 4;
    printf("unknown property %d", (int)SRGetProperty(hello, 'zzzz', &type, &n));
    printf(" size %d", (int)n);
    n = 4;
    printf(", of the system %d", (int)SRGetProperty(sys, 'zzzz', &type, &n));
    printf(" size %d\n", (int)n);
    spelling("phrase", phrase);
    char small[3];
    n = sizeof(small);
    printf("too small %d needed %d\n", (int)SRGetProperty(phrase, kSRSpelling, small, &n), (int)n);
    printf("change %d", (int)SRChangeLanguageObject(phrase, "good night", 10));
    SRCountItems(phrase, &count);
    printf(" words %ld", count);
    spelling("", phrase);
    printf("text into phrase %d", (int)SRAddText(phrase, "sweet  dreams", 13, 0));
    SRCountItems(phrase, &count);
    printf(" words %ld", count);
    spelling("", phrase);
    SRChangeLanguageObject(phrase, "good night", 10);
    SRLanguageModel other = NULL;
    SRNewLanguageModel(sys, &other, "<other>", 7);
    SRAddLanguageObject(other, phrase);
    SRAddLanguageObject(other, hello);
    printf("change a model %d", (int)SRChangeLanguageObject(other, "new text", 8));
    SRCountItems(other, &count);
    printf(" count %ld", count);
    spelling("", other);
    printf("remove %d again %d", (int)SRRemoveLanguageObject(lm, hello), (int)SRRemoveLanguageObject(lm, hello));
    printf(" remove indexed %d", (int)SRRemoveIndexedItem(lm, 0));
    SRCountItems(lm, &count);
    printf(" count %ld\n", count);
    printf("set indexed %d", (int)SRSetIndexedItem(lm, hello, 0));
    SRSpeechObject first = NULL;
    SRGetIndexedItem(lm, &first, 0);
    printf(" first is hello %d\n", first == hello);

    Handle h = NewHandle(0);
    printf("put %d size %d", (int)SRPutLanguageObjectIntoHandle(lm, h), GetHandleSize(h) > 0);
    SRLanguageObject copy = NULL;
    printf(" load %d", (int)SRNewLanguageObjectFromHandle(sys, &copy, h));
    SRCountItems(copy, &count);
    printf(" count %ld", count);
    spelling("", copy);
    Handle junk = NewHandle(8);
    memset(*junk, 1, 8);
    printf("junk %d\n", (int)SRNewLanguageObjectFromHandle(sys, &copy, junk));

    char path_buf[1024];
    snprintf(path_buf, sizeof(path_buf), "%s/sr_model.dat", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    unlink(path_buf);
    FILE *f = fopen(path_buf, "w");
    fclose(f);
    FSRef ref;
    FSPathMakeRef((const UInt8 *)path_buf, &ref, NULL);
    HFSUniStr255 data_name;
    FSGetDataForkName(&data_name);
    FSIORefNum fork = 0;
    FSOpenFork(&ref, data_name.length, data_name.unicode, fsRdWrPerm, &fork);
    printf("file put %d", (int)SRPutLanguageObjectIntoDataFile(phrase, fork));
    SetFPos(fork, fsFromStart, 0);
    SRLanguageObject from_file = NULL;
    printf(" load %d", (int)SRNewLanguageObjectFromDataFile(sys, &from_file, fork));
    spelling("", from_file);
    FSCloseFork(fork);
    unlink(path_buf);

    SRRecognizer rec = NULL;
    printf("recognizer %d", (int)SRNewRecognizer(sys, &rec, kSRDefaultSpeechSource));
    printf(" listen without model %d", (int)SRStartListening(rec));
    printf(" stop %d", (int)SRStopListening(rec));
    printf(" set model %d", (int)SRSetLanguageModel(rec, lm));
    printf(" listen %d", (int)SRStartListening(rec));
    printf(" again %d", (int)SRStartListening(rec));
    long status = 0;
    n = sizeof(status);
    SRGetProperty(rec, kSRSearchStatusParam, &status, &n);
    printf(" status %ld", status);
    printf(" stop %d", (int)SRStopListening(rec));
    printf(" again %d\n", (int)SRStopListening(rec));
    SRLanguageModel got = NULL;
    printf("get model %d same %d", (int)SRGetLanguageModel(rec, &got), got == lm);
    SRReleaseObject(got);
    printf(" continue %d cancel %d idle %d\n", (int)SRContinueRecognition(rec), (int)SRCancelRecognition(rec), (int)SRIdle());
    short volume = -1;
    n = sizeof(volume);
    printf("volume %d", (int)SRGetProperty(rec, kSRSoundInVolume, &volume, &n));
    printf(" %d", volume);
    Boolean fg = 0;
    n = 1;
    SRGetProperty(rec, kSRForegroundOnly, &fg, &n);
    printf(" foreground %d\n", fg);
    printf("draw %d speak %d busy %d stop %d begin %d end %d\n", (int)SRDrawText(rec, "hi", 2), (int)SRSpeakText(rec, "hi", 2),
           SRSpeechBusy(rec), (int)SRStopSpeech(rec), (int)SRProcessBegin(rec, false), (int)SRProcessEnd(rec, false));
    SRSpeechObject ref2 = NULL;
    printf("reference %d same %d", (int)SRGetReference(hello, &ref2), ref2 == hello);
    printf(" release %d %d", (int)SRReleaseObject(ref2), (int)SRReleaseObject(hello));
    printf(" empty %d", (int)SREmptyLanguageObject(lm));
    SRCountItems(lm, &count);
    printf(" count %ld\n", count);
    SRSetProperty(first, kSRSpelling, "goodbye", 7);
    spelling("word respelled", first);
    printf("close something else %d\n", (int)SRCloseRecognitionSystem(lm));
    printf("close %d\n", (int)SRCloseRecognitionSystem(sys));
    printf("its objects %d\n", (int)SRCountItems(lm, &count));
    return 0;
}
