// sdk: 10.6
// The software synthesizer as a music component: what it says it is, its parts, instruments and controllers, finding
// tones, and the note allocator's list of devices, all at zero volume.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

int main(void)
{
    setbuf(stdout, NULL);
    MusicComponent mc = OpenDefaultComponent(kMusicComponentType, kSoftSynthComponentSubType);
    printf("synthesizer %d\n", mc != NULL);
    if (!mc) return 0;
    SynthesizerDescription sd;
    memset(&sd, 0, sizeof sd);
    printf("description %ld", (long)MusicGetDescription(mc, &sd));
    printf(" \"%.*s\" flags %lx voices %lu parts %lu instruments %lu\n", sd.name[0], sd.name + 1, sd.flags, sd.voiceCount, sd.partCount, sd.instrumentCount);
    printf("modifiable %lu channels %lu drum parts %lu drums %lu %lu mask %lx controllers %lx %lx %lx %lx\n", sd.modifiableInstrumentCount, sd.channelMask,
           sd.drumPartCount, sd.drumCount, sd.modifiableDrumCount, sd.drumChannelMask, sd.controllers[0], sd.controllers[1], sd.controllers[2], sd.controllers[3]);
    printf("gm %lx %lx\n", sd.gmInstruments[0], sd.gmDrums[1]);
    long channel = -1, polyphony = -1;
    printf("part 1 %ld", (long)MusicGetPart(mc, 1, &channel, &polyphony));
    printf(" %ld %ld\n", channel, polyphony);
    printf("set part %ld", (long)MusicSetPart(mc, 1, 2, 4));
    channel = polyphony = -1;
    printf(" %ld", (long)MusicGetPart(mc, 1, &channel, &polyphony));
    printf(" %ld %ld\n", channel, polyphony);
    printf("instrument at first %ld\n", (long)MusicGetPartInstrumentNumber(mc, 1));
    printf("set instrument %ld", (long)MusicSetPartInstrumentNumber(mc, 1, 41));
    printf(" %ld\n", (long)MusicGetPartInstrumentNumber(mc, 1));
    printf("set instrument safely %ld", (long)MusicSetPartInstrumentNumberInterruptSafe(mc, 2, 10));
    printf(" %ld\n", (long)MusicGetPartInstrumentNumber(mc, 2));
    Str255 name = "";
    printf("part name %ld", (long)MusicGetPartName(mc, 1, name));
    printf(" \"%.*s\"\n", name[0], name + 1);
    printf("volume at first %ld\n", (long)MusicGetPartController(mc, 1, kControllerVolume));
    printf("set volume %ld", (long)MusicSetPartController(mc, 1, kControllerVolume, 0));
    printf(" %ld\n", (long)MusicGetPartController(mc, 1, kControllerVolume));
    printf("set pan %ld", (long)MusicSetPartController(mc, 1, kControllerPan, 0x180));
    printf(" %ld\n", (long)MusicGetPartController(mc, 1, kControllerPan));
    printf("play %ld %ld\n", (long)MusicPlayNote(mc, 1, 60, 64), (long)MusicPlayNote(mc, 1, 60, 0));
    printf("reset %ld", (long)MusicResetPart(mc, 1));
    printf(" volume %ld instrument %ld\n", (long)MusicGetPartController(mc, 1, kControllerVolume), (long)MusicGetPartInstrumentNumber(mc, 1));
    printf("no such part %ld\n", (long)MusicSetPartInstrumentNumber(mc, 1000, 1));
    printf("master tune %ld", (long)MusicGetMasterTune(mc));
    printf(" set %ld", (long)MusicSetMasterTune(mc, 256));
    printf(" %ld\n", (long)MusicGetMasterTune(mc));
    MusicSetMasterTune(mc, 0);
    printf("task %ld\n", (long)MusicTask(mc));
    NoteAllocator na = OpenDefaultComponent(kNoteAllocatorComponentType, 0);
    static const long tones[] = {1, 41, 128, kFirstDrumkit + 1};
    for (int k = 0; k < 4; ++k) {
        ToneDescription td;
        NAStuffToneDescription(na, tones[k], &td);
        long number = -1;
        unsigned long fit = 0;
        printf("find tone %ld: %ld", tones[k], (long)MusicFindTone(mc, &td, &number, &fit));
        printf(" %ld fit %lx\n", number, fit);
    }
    Handle names = NULL, lasts = NULL, categories = NULL;
    printf("instrument names %ld", (long)MusicGetInstrumentNames(mc, 0, &names, &lasts, &categories));
    printf(" %d %d %d\n", names != NULL, lasts != NULL, categories != NULL);
    if (names && GetHandleSize(names) > 2) printf("  %d first \"%.*s\"\n", *(short *)*names, (*names)[2], *names + 3);
    if (categories && GetHandleSize(categories) > 2) printf("  %d categories first \"%.*s\"\n", *(short *)*categories, (*categories)[2], *categories + 3);
    Handle numbers = NULL, drums = NULL;
    printf("drum names %ld", (long)MusicGetDrumNames(mc, 0, &numbers, &drums));
    printf(" %d %d\n", numbers != NULL, drums != NULL);
    InstrumentInfoListHandle list = NULL;
    printf("instrument info %ld", (long)MusicGetInstrumentInfo(mc, 0, &list));
    printf(" %d\n", list != NULL);
    if (list) {
        long records = (**list).recordCount;
        Handle tones = (**list).toneNames;
        printf("  %ld records, names %d, atoms %d\n", records, tones ? *(short *)*tones : -1, (**list).itxtNames != NULL);
        for (int k = 0; k < records; ++k) {
            InstrumentInfoRecord *r = &(**list).info[k];
            const UInt8 *at = tones ? (UInt8 *)*tones + 2 : NULL;
            for (long j = 1; at && j < r->toneNameIndex; ++j) at += *at + 1;
            if (k < 2 || k > records - 2 || !r->instrumentNumber)
                printf("  %d: %ld flags %lx name %ld \"%.*s\" atom %ld\n", k, r->instrumentNumber, r->flags, r->toneNameIndex, at && r->toneNameIndex ? *at : 0,
                       at ? at + 1 : (UInt8 *)"", r->itxtNameAtomID);
        }
    }
    long in = -1, out = -1;
    printf("midi ports %ld", (long)MusicGetMIDIPorts(mc, &in, &out));
    printf(" %ld %ld\n", in, out);
    MusicMIDISendUPP proc = (void *)1;
    long refcon = -1;
    printf("midi proc %ld", (long)MusicGetMIDIProc(mc, &proc, &refcon));
    printf(" %d %ld\n", proc != NULL, refcon);
    long id1 = -1, id2 = -1;
    printf("device connection %ld\n", (long)MusicGetDeviceConnection(mc, 1, &id1, &id2));
    CloseComponent(mc);

    OSType type = 0;
    Str31 device = "";
    SynthesizerConnections connections;
    MusicComponent of = NULL;
    memset(&connections, 0, sizeof connections);
    long count = NAGetRegisteredMusicDevice(na, 0, &type, device, &connections, &of);
    printf("devices %ld\n", count);
    printf("device 1 %ld", (long)NAGetRegisteredMusicDevice(na, 1, &type, device, &connections, &of));
    printf(" %08lx \"%.*s\" %d\n", type, device[0], device + 1, of != NULL);
    QTMIDIPortListHandle ins = NULL, outs = NULL;
    printf("ports %ld", (long)NAGetMIDIPorts(na, &ins, &outs));
    printf(" %d %d\n", ins != NULL, outs != NULL);
    if (ins && outs) printf("  %d in\n", (**ins).portCount);
    CloseComponent(na);
    return 0;
}
