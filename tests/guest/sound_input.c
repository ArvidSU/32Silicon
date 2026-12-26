// sdk: 10.6
// The Sound Input Manager. Expected results come from Inside Macintosh: Sound (1994) chapter 3:
// SPBGetIndexedDevice ("call this function with a count starting at 1 ... until the function
// returns siBadSoundInDevice", the icon handle the caller disposes), SPBOpenDevice (a NIL or
// zero-length name opens the default device; read/write permission only when not in use,
// permErr, siBadDeviceName), SPBRecord (count and milliseconds, "On exit both fields hold the
// actual amounts", siNoBufferSpecified for a synchronous NIL buffer, the completion routine
// and abortErr after SPBStopRecording), SPBGetRecordingStatus, SPBGetDeviceInfo and its
// selectors, SPBMillisecondsToBytes and SPBBytesToMilliseconds, SPBCloseDevice (siBadRefNum),
// SndRecord (userCanceledErr). The file input device named by S32_SOUND_INPUT, read when each
// call is made, is docs/specs/sound-manager.md's (Phase 4); no run records from a microphone.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { FRAMES = 22050 };

static short sample_at(int k)
{
    return (short)((k * 7) % 20000 - 10000);
}

static void write_input(const char *path)
{
    unsigned char head[54] = {'F', 'O', 'R', 'M', 0, 0, 0, 0, 'A', 'I', 'F', 'F', 'C', 'O', 'M', 'M', 0, 0, 0, 18,
                              0, 1, 0, 0, 0, 0, 0, 16, 0x40, 0x0d, 0xac, 0x44, 0, 0, 0, 0, 0, 0, 'S', 'S',
                              'N', 'D', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    unsigned long data = FRAMES * 2, form = 4 + 26 + 16 + data;
    head[4] = (unsigned char)(form >> 24), head[5] = (unsigned char)(form >> 16), head[6] = (unsigned char)(form >> 8);
    head[7] = (unsigned char)form;
    head[24] = (unsigned char)(FRAMES >> 8), head[25] = (unsigned char)FRAMES;
    head[42] = (unsigned char)((data + 8) >> 24), head[43] = (unsigned char)((data + 8) >> 16);
    head[44] = (unsigned char)((data + 8) >> 8), head[45] = (unsigned char)(data + 8);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(head, 1, sizeof(head), f);
    for (int k = 0; k < FRAMES; ++k) {
        short v = sample_at(k);
        fputc((v >> 8) & 0xff, f);
        fputc(v & 0xff, f);
    }
    fclose(f);
}

static volatile int completions;
static volatile short completion_error;

static void recorded(SPBPtr pb)
{
    ++completions;
    completion_error = pb->error;
}

int main(void)
{
    unsetenv("S32_SOUND_INPUT");
    Str255 name;
    Handle icon = NULL;
    OSErr e = SPBGetIndexedDevice(1, name, &icon);
    printf("no input configured: indexed device %d\n", e);
    long ref = 0;
    e = SPBOpenDevice(NULL, siWritePermission, &ref);
    printf("no input configured: open %d\n", e);

    const char *tmp = getenv("TMPDIR");
    char path[1024];
    snprintf(path, sizeof(path), "%s%sscp-input.aiff", tmp ? tmp : "/tmp/", tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/");
    write_input(path);
    setenv("S32_SOUND_INPUT", path, 1);

    memset(name, 0, sizeof(name));
    e = SPBGetIndexedDevice(1, name, &icon);
    printf("device 1: %d has a name %d\n", e, name[0] > 0);
    Str255 none;
    short next = 2;
    while (next < 20 && !(e = SPBGetIndexedDevice(next, none, &icon))) ++next;
    printf("device 0: %d, after the last device: %d\n", SPBGetIndexedDevice(0, none, &icon), e);
    e = SPBOpenDevice((const unsigned char *)"\005other", siWritePermission, &ref);
    printf("open by a wrong name: %d\n", e);
    ref = 0;
    e = SPBOpenDevice(name, siWritePermission, &ref);
    printf("open: %d %s\n", e, ref ? "has a refnum" : "no refnum");
    long second = 0;
    e = SPBOpenDevice(NULL, siWritePermission, &second);
    printf("second open for writing: %d\n", e);
    if (!e) SPBCloseDevice(second);
    e = SPBOpenDevice(NULL, siReadPermission, &second);
    printf("second open for reading: %d\n", e);
    if (!e) SPBCloseDevice(second);

    UnsignedFixed rate = 0;
    short size = 0, channels = 0, async = 0, connected = 0, twos = 0;
    Str255 dname;
    memset(dname, 0, sizeof(dname));
    SPBGetDeviceInfo(ref, siSampleRate, &rate);
    SPBGetDeviceInfo(ref, siSampleSize, &size);
    SPBGetDeviceInfo(ref, siNumberChannels, &channels);
    SPBGetDeviceInfo(ref, siAsync, &async);
    SPBGetDeviceInfo(ref, siDeviceConnected, &connected);
    SPBGetDeviceInfo(ref, siTwosComplementOnOff, &twos);
    SPBGetDeviceInfo(ref, siDeviceName, dname);
    printf("device info: rate %d size %d channels %d async %d connected %d twos %d same name %d\n", rate > 0, size,
           channels > 0, async, connected, twos, !memcmp(name, dname, name[0] + 1));
    long unused = 0;
    e = SPBGetDeviceInfo(ref, 'zzzz', &unused);
    printf("unknown selector: %d\n", e);
    long amount = 100;
    e = SPBMillisecondsToBytes(ref, &amount);
    long back = amount;
    OSErr e2 = SPBBytesToMilliseconds(ref, &back);
    long tenth = (long)(rate / 65536.0 / 10 * channels * size / 8);
    printf("100 ms: %d a tenth of a second %d, back %d %ld ms\n", e, amount == tenth, e2, back);

    static short buffer[40000];
    memset(buffer, 0x55, sizeof(buffer));
    SPB pb;
    memset(&pb, 0, sizeof(pb));
    pb.inRefNum = ref;
    pb.milliseconds = 100;
    pb.bufferLength = sizeof(buffer);
    pb.bufferPtr = (Ptr)buffer;
    e = SPBRecord(&pb, false);
    int same = 1;
    for (int k = 0; k < 2205; ++k)
        if (buffer[k] != sample_at(k)) same = 0;
    printf("record 100 ms: %d count %d milliseconds %lu error %d, after it %04x\n", e, (long)pb.count == tenth,
           (unsigned long)pb.milliseconds, pb.error, (unsigned short)buffer[tenth / 2]);
    printf("samples from the file: %s\n", same ? "yes" : "no");
    memset(&pb, 0, sizeof(pb));
    pb.inRefNum = ref;
    pb.count = 100000;
    pb.bufferLength = 2000;
    pb.bufferPtr = (Ptr)buffer;
    e = SPBRecord(&pb, false);
    printf("more than the buffer holds: %d count %lu\n", e, (unsigned long)pb.count);

    memset(&pb, 0, sizeof(pb));
    pb.inRefNum = ref;
    pb.milliseconds = 300;
    pb.bufferLength = sizeof(buffer);
    pb.bufferPtr = (Ptr)buffer;
    pb.completionRoutine = NewSICompletionUPP(recorded);
    e = SPBRecord(&pb, true);
    short status = 0, meter = -1;
    unsigned long total = 0, done = 0, total_ms = 0, done_ms = 0;
    usleep(50000);
    e2 = SPBGetRecordingStatus(ref, &status, &meter, &total, &done, &total_ms, &done_ms);
    printf("asynchronous record: %d, status %d recording %s, meter in range %s, total bytes %d, %lu ms\n", e, e2,
           status > 0 ? "yes" : "no", meter >= 0 && meter <= 255 ? "yes" : "no", (long)total == 3 * tenth, total_ms);
    e = SPBStopRecording(ref);
    for (int k = 0; k < 100 && !completions; ++k) usleep(10000);
    usleep(50000);
    SPBGetRecordingStatus(ref, &status, &meter, &total, &done, &total_ms, &done_ms);
    printf("stop: %d, completions %d with error %d, status %d, total %lu\n", e, completions, completion_error, status,
           total);
    printf("stop again: %d\n", SPBStopRecording(ref));

    memset(&pb, 0, sizeof(pb));
    pb.inRefNum = ref;
    pb.milliseconds = 100;
    e = SPBRecord(&pb, false);
    printf("synchronous record without a buffer: %d\n", e);

    e = SPBCloseDevice(ref);
    e2 = SPBCloseDevice(ref);
    printf("close: %d, again %d\n", e, e2);

    SndListHandle recordedSound = NULL;
    Point corner = {50, 50};
    e = SndRecord(NULL, corner, siBestQuality, &recordedSound);
    printf("record dialog: %d\n", e);
    e = SPBSignInDevice(1, (const unsigned char *)"\004test");
    printf("sign in a driver: %d\n", e);
    SndInputCmpParam param;
    memset(&param, 0, sizeof(param));
    printf("input component call on nothing: %08lx\n", (unsigned long)SndInputReadSync(NULL, &param));
    return 0;
}
