// sdk: 10.6
// The note allocator: note channels, what they were asked for, instruments by number and name, notes, controllers and
// volumes, all at zero volume.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static long big(const void *p)
{
    const UInt8 *b = p;
    return (long)((UInt32)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
}

static void tone(NoteAllocator na, long number)
{
    ToneDescription td;
    memset(&td, 0, sizeof td);
    long err = NAStuffToneDescription(na, number, &td);
    printf("tone %ld: %ld \"%.*s\" number %ld gm %ld\n", number, err, td.instrumentName[0], td.instrumentName + 1,
           big(&td.instrumentNumber), big(&td.gmNumber));
}

int main(void)
{
    setbuf(stdout, NULL);
    NoteAllocator na = OpenDefaultComponent(kNoteAllocatorComponentType, 0);
    printf("allocator %d\n", na != NULL);
    if (!na) return 0;
    tone(na, 1);
    tone(na, 128);
    tone(na, 200);
    tone(na, 0);
    for (int k = 1; k <= 57; k += 8) tone(na, kFirstDrumkit + k);
    tone(na, kFirstDrumkit + 26);
    for (int k = 0; k < 128; ++k) {
        ToneDescription td;
        NAStuffToneDescription(na, k + 1, &td);
        printf("%s%.*s%s", k % 8 ? ", " : "", td.instrumentName[0], td.instrumentName + 1, k % 8 == 7 ? "\n" : "");
    }
    NoteRequest nr, back;
    memset(&nr, 0, sizeof nr);
    *(short *)&nr.info.polyphony = EndianS16_NtoB(4);
    *(Fixed *)&nr.info.typicalPolyphony = EndianS32_NtoB(0x10000);
    NAStuffToneDescription(na, 41, &nr.tone);
    NoteChannel a = 0, b = 0;
    long e1 = NANewNoteChannel(na, &nr, &a), e2 = NANewNoteChannel(na, &nr, &b);
    printf("channels %ld %ld %d\n", e1, e2, a && b && a != b);
    printf("volume %ld preroll %ld\n", (long)NASetNoteChannelVolume(na, a, 0), (long)NAPrerollNoteChannel(na, a));
    memset(&back, 0, sizeof back);
    e1 = NAGetNoteRequest(na, a, &back);
    printf("request %ld polyphony %d \"%.*s\"\n", e1, EndianS16_BtoN(*(short *)&back.info.polyphony), back.tone.instrumentName[0],
           back.tone.instrumentName + 1);
    long index = -1, part = -1, number = -1, value = -1;
    e1 = NAGetNoteChannelInfo(na, a, &index, &part);
    printf("info %ld %d %d\n", e1, index > 0, part > 0);
    e1 = NAFindNoteChannelTone(na, a, &nr.tone, &number);
    printf("find %ld number %ld\n", e1, number);
    printf("instrument %ld %ld\n", (long)NASetInstrumentNumber(na, a, 10), (long)NASetInstrumentNumberInterruptSafe(na, a, 11));
    e1 = NASetController(na, a, kControllerPan, 0x180);
    e2 = NAGetController(na, a, kControllerPan, &value);
    printf("pan %ld %ld %ld\n", e1, e2, value);
    e1 = NASetController(na, a, kControllerPitchBend, 0x80);
    e2 = NAGetController(na, a, kControllerPitchBend, &value);
    printf("bend %ld %ld %ld\n", e1, e2, value);
    printf("volume controller %ld\n", (long)NASetController(na, a, kControllerVolume, 0));
    printf("play %ld %ld\n", (long)NAPlayNote(na, a, 60, 80), (long)NAPlayNote(na, a, 60, 0));
    printf("balance %ld task %ld reset %ld\n", (long)NASetNoteChannelBalance(na, a, 0), (long)NATask(na), (long)NAResetNoteChannel(na, a));
    printf("unroll %ld\n", (long)NAUnrollNoteChannel(na, a));
    printf("dispose %ld %ld\n", (long)NADisposeNoteChannel(na, a), (long)NADisposeNoteChannel(na, b));
    NoteChannel first = 0;
    long seed = 0;
    printf("count %ld", (long)NAGetIndNoteChannel(na, 0, &first, &seed));
    NANewNoteChannel(na, &nr, &a);
    printf(" one %ld", (long)NAGetIndNoteChannel(na, 1, &first, &seed));
    printf(" same %d\n", first == a);
    printf("no such channel %ld\n", (long)NASetNoteChannelVolume(na, a + 77, 0));
    printf("play on none %d\n", NAPlayNote(na, 0, 60, 80) != noErr);
    CloseComponent(na);
    return 0;
}
