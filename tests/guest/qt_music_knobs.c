// sdk: 10.6
// The synthesizer's knobs, atomic instruments and MIDI packets, through the music component and the note allocator,
// at zero volume.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static void knob(const char *what, ComponentResult err, const KnobDescription *d)
{
    printf("%s %ld", what, (long)err);
    if (!err) printf(" \"%.*s\" %ld..%ld default %ld flags %lx id %lx", d->name[0], d->name + 1, d->lowValue, d->highValue, d->defaultValue, d->flags, d->knobID);
    printf("\n");
}

int main(void)
{
    setbuf(stdout, NULL);
    MusicComponent mc = OpenDefaultComponent(kMusicComponentType, kSoftSynthComponentSubType);
    MusicSetPart(mc, 1, 1, 4);
    MusicSetPartController(mc, 1, kControllerVolume, 0);
    KnobDescription d;
    memset(&d, 0, sizeof d);
    knob("drum knob 1", MusicGetDrumKnobDescription(mc, 1, &d), &d);
    printf("global knob %ld set %ld\n", (long)MusicGetKnob(mc, 1), (long)MusicSetKnob(mc, 1, 5));
    printf("part knob at first %ld\n", (long)MusicGetPartKnob(mc, 1, kQTMSKnobVolumeAttackTimeID));
    printf("part knob set %ld", (long)MusicSetPartKnob(mc, 1, kQTMSKnobVolumeAttackTimeID, 500));
    printf(" %ld\n", (long)MusicGetPartKnob(mc, 1, kQTMSKnobVolumeAttackTimeID));
    printf("unknown part knob %ld\n", (long)MusicSetPartKnob(mc, 1, 0x02009999, 500));
    printf("set name %ld", (long)MusicSetPartName(mc, 1, (StringPtr)"\pmine"));
    Str255 name = "";
    MusicGetPartName(mc, 1, name);
    printf(" \"%.*s\"\n", name[0], name + 1);
    AtomicInstrument ai = NULL;
    printf("atomic instrument %ld", (long)MusicGetPartAtomicInstrument(mc, 1, &ai, 0));
    printf(" %d\n", ai != NULL);
    if (ai) {
        printf("  tone atoms %d knob lists %d\n", QTCountChildrenOfType(ai, kParentAtomIsContainer, kaiToneDescType), QTCountChildrenOfType(ai, kParentAtomIsContainer, kaiKnobListType));
        HLock(ai);
        printf("set atomic instrument %ld\n", (long)MusicSetPartAtomicInstrument(mc, 1, (AtomicInstrumentPtr)*ai, 0));
        HUnlock(ai);
    }
    printf("store %ld\n", (long)MusicStorePartInstrument(mc, 1, 1));
    Handle text = NULL, style = NULL;
    printf("info text %ld", (long)MusicGetInfoText(mc, 0, &text, &style));
    printf(" %d %d\n", text != NULL, style != NULL);
    MusicMIDIPacket packet = {.length = 3, .data = {0xb0, 7, 0}};
    printf("send midi %ld\n", (long)MusicSendMIDI(mc, 0, &packet));
    printf("device connection %ld\n", (long)MusicUseDeviceConnection(mc, 1, 0));
    printf("offline time %ld\n", (long)MusicSetOfflineTimeTo(mc, 0));
    CloseComponent(mc);

    NoteAllocator na = OpenDefaultComponent(kNoteAllocatorComponentType, 0);
    NoteRequest request;
    memset(&request, 0, sizeof request);
    request.info.polyphony.bigEndianValue = EndianS16_NtoB(2);
    request.info.typicalPolyphony.bigEndianValue = EndianU32_NtoB(0x10000);
    NAStuffToneDescription(na, 1, &request.tone);
    NoteChannel channel = 0;
    printf("channel %ld\n", (long)NANewNoteChannel(na, &request, &channel));
    NASetNoteChannelVolume(na, channel, 0);
    long value = -1;
    printf("set knob %ld", (long)NASetKnob(na, channel, kQTMSKnobVolumeAttackTimeID, 700));
    printf(" get %ld", (long)NAGetKnob(na, channel, kQTMSKnobVolumeAttackTimeID, &value));
    printf(" %ld\n", value);
    packet.length = 3;
    packet.data[0] = 0xb0, packet.data[1] = 7, packet.data[2] = 0;
    printf("control packet %ld\n", (long)NASendMIDI(na, channel, &packet));
    long volume = -1;
    printf("volume %ld", (long)NAGetController(na, channel, kControllerVolume, &volume));
    printf(" %ld\n", volume);
    packet.data[0] = 0xc0, packet.data[1] = 40, packet.length = 2;
    printf("program packet %ld", (long)NASendMIDI(na, channel, &packet));
    long number = -1;
    NAGetNoteChannelInfo(na, channel, &number, &value);
    printf(" part %d\n", value > 0);
    packet.data[0] = 0x90, packet.data[1] = 60, packet.data[2] = 20, packet.length = 3;
    printf("note packet %ld", (long)NASendMIDI(na, channel, &packet));
    packet.data[0] = 0x80;
    printf(" %ld\n", (long)NASendMIDI(na, channel, &packet));
    if (ai) {
        HLock(ai);
        printf("allocator atomic instrument %ld\n", (long)NASetAtomicInstrument(na, channel, (AtomicInstrumentPtr)*ai, 0));
        NoteChannel other = 0;
        printf("channel from it %ld", (long)NANewNoteChannelFromAtomicInstrument(na, (AtomicInstrumentPtr)*ai, 0, &other));
        printf(" %d\n", other != 0);
        if (other) NADisposeNoteChannel(na, other);
    }
    NADisposeNoteChannel(na, channel);
    CloseComponent(na);
    return 0;
}
