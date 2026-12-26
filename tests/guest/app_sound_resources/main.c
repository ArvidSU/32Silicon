// sdk: 10.6
// 'snd ' resources from a resource file: their byte order in memory, GetSoundHeaderOffset,
// ParseSndHeader and SndPlay of format 1 and format 2 resources. resources.txt holds them
// big-endian, as on disk. Expected results come from Inside Macintosh: Sound (1994) pp. 2-60
// (format 1 and 2 layouts, dataOffsetFlag, the "hello daddy" example's offset 20), 2-91
// (SndPlay: resProblem for an unloaded resource, "If chan is NIL, an internally allocated sound
// channel is used", async ignored for NIL), 2-110 (GetSoundHeaderOffset); the Sound Manager
// 3.x notes ("'snd ' resources defined to be native endian format. Calling GetResource
// (soundListRsrc, 1) ... will perform endian swapping of all values in the resource"; "The
// uncompressed formats are assumed to be in native format of the platform"); the Universal
// Binary Programming Guidelines (standard resources are swapped for the application). Runs
// muted; the capture shows what was rendered.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "../audio_check.h"

static void show_offset(const char *label, Handle h)
{
    long offset = 99;
    OSErr e = GetSoundHeaderOffset((SndListHandle)h, &offset);
    printf("%s: %d offset %ld\n", label, e, offset);
}

static void show_parse(const char *label, Handle h)
{
    SoundComponentData d;
    unsigned long frames = 99, offset = 99;
    memset(&d, 0, sizeof(d));
    OSErr e = ParseSndHeader((SndListHandle)h, &d, &frames, &offset);
    unsigned long f = (unsigned long)d.format;
    printf("%s: %d format '%c%c%c%c' channels %d size %d rate %08lx count %ld frames %lu offset %lu\n", label, e,
           (int)(f >> 24 & 0xff), (int)(f >> 16 & 0xff), (int)(f >> 8 & 0xff), (int)(f & 0xff), d.numChannels,
           d.sampleSize, (unsigned long)d.sampleRate, (long)d.sampleCount, frames, offset);
}

int main(void)
{
    if (!audio_check_muted()) return 1;
    Handle h128 = GetResource(soundListRsrc, 128), h129 = GetResource(soundListRsrc, 129);
    Handle h130 = GetResource(soundListRsrc, 130), h131 = GetResource(soundListRsrc, 131);
    printf("resources: %s %s %s %s\n", h128 ? "128" : "-", h129 ? "129" : "-", h130 ? "130" : "-", h131 ? "131" : "-");
    if (!h128 || !h129 || !h130 || !h131) return 0;

    unsigned char *p = (unsigned char *)*h128;
    SndListResource *r = (SndListResource *)p;
    SndCommand *cmd = (SndCommand *)(p + 12);
    SoundHeader *sh = (SoundHeader *)(p + 20);
    printf("128 in memory: format %d modifiers %d synth %u init %08lx commands %d cmd %04x param2 %ld\n", r->format,
           r->numModifiers, r->modifierPart[0].modNumber, (unsigned long)r->modifierPart[0].modInit, *(short *)(p + 10),
           cmd->cmd, (long)cmd->param2);
    printf("128 header in memory: length %lu rate %08lx encode %u base %u first sample %02x\n", (unsigned long)sh->length,
           (unsigned long)sh->sampleRate, sh->encode, sh->baseFrequency, sh->sampleArea[0]);
    p = (unsigned char *)*h129;
    Snd2ListResource *r2 = (Snd2ListResource *)p;
    ExtSoundHeader *xh = (ExtSoundHeader *)(p + 14);
    short *s16 = (short *)(p + 14 + 64);
    printf("129 in memory: format %d commands %d cmd %04x param2 %ld channels %lu rate %08lx frames %lu size %u "
           "samples %04x %04x\n",
           r2->format, r2->numCommands, r2->commandPart[0].cmd, (long)r2->commandPart[0].param2,
           (unsigned long)xh->numChannels, (unsigned long)xh->sampleRate, (unsigned long)xh->numFrames, xh->sampleSize,
           (unsigned short)s16[0], (unsigned short)s16[1]);
    p = (unsigned char *)*h131;
    CmpSoundHeader *ch = (CmpSoundHeader *)(p + 14);
    unsigned long f = (unsigned long)ch->format;
    printf("131 in memory: format '%c%c%c%c' id %d frames %lu first bytes %02x %02x\n", (int)(f >> 24 & 0xff),
           (int)(f >> 16 & 0xff), (int)(f >> 8 & 0xff), (int)(f & 0xff), ch->compressionID, (unsigned long)ch->numFrames,
           p[78], p[79]);

    show_offset("offset 128", h128);
    show_offset("offset 129", h129);
    show_offset("offset 130", h130);
    show_offset("offset 131", h131);
    show_parse("parse 128", h128);
    show_parse("parse 129", h129);
    show_parse("parse 131", h131);

    SndChannelPtr chan = NULL;
    OSErr e = SndNewChannel(&chan, sampledSynth, initMono, NULL);
    printf("channel: %d\n", e);
    HLock(h128);
    e = SndPlay(chan, (SndListHandle)h128, false);
    printf("play 128 on the channel: %d\n", e);
    HUnlock(h128);
    e = SndPlay(chan, (SndListHandle)h130, false);
    printf("play 130 (a voice only): %d\n", e);
    e = SndPlay(chan, (SndListHandle)h131, false);
    printf("play 131: %d\n", e);
    SCStatus status;
    memset(&status, 0, sizeof(status));
    SndChannelStatus(chan, sizeof(status), &status);
    printf("channel idle after synchronous plays: %s\n", status.scChannelBusy ? "no" : "yes");
    e = SndPlay(NULL, (SndListHandle)h129, true);
    printf("play 129 without a channel: %d\n", e);

    Handle empty = NewHandle(0);
    EmptyHandle(empty);
    e = SndPlay(chan, (SndListHandle)empty, false);
    printf("play an unloaded handle: %d\n", e);
    Handle bad = NewHandleClear(16);
    *(short *)*bad = 3;
    e = SndPlay(chan, (SndListHandle)bad, false);
    printf("play format 3: %d\n", e);
    e = SndDisposeChannel(chan, false);
    printf("dispose: %d\n", e);

    audio_check_capture_tap(1, 441, 0.5, 0);
    return 0;
}
