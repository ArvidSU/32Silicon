// sdk: 10.6
// Sound headers and compression information: SetupSndHeader, GetSoundHeaderOffset,
// ParseSndHeader, GetCompressionInfo, GetCompressionName. Expected results come from
// Inside Macintosh: Sound (1994) pp. 2-74 to 2-76 (sound header layouts), p. 2-110
// (GetSoundHeaderOffset), p. 3-170 (SetupSndHeader: the header kind by format, size and
// channels, "In no case will this length exceed 100 bytes", siInvalidCompression), the
// Sound Manager 3.x notes "New Sound Manager Features" (ParseSndHeader's outputs, "The
// SetupSndHeader function will create a header in native endian format", GetCompressionInfo
// and its documented 'MAC3' record), the AIFF-C specification's compression names, and
// MacOSX10.6.sdk Sound.h. Choices these leave open are docs/specs/sound-manager.md's
// decisions (Phase 1). Nothing is played.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void fourcc(char out[5], unsigned long v)
{
    out[0] = (char)(v >> 24), out[1] = (char)(v >> 16), out[2] = (char)(v >> 8), out[3] = (char)v, out[4] = 0;
}

static void show_info(const char *label, OSErr e, const CompressionInfo *ci)
{
    char f[5];
    fourcc(f, ci->format);
    printf("%s: %d format '%s' id %d spp %u bpp %u bpf %u bps %u\n", label, e, f, ci->compressionID,
           ci->samplesPerPacket, ci->bytesPerPacket, ci->bytesPerFrame, ci->bytesPerSample);
}

static void show_parse(const char *label, SndListHandle h)
{
    SoundComponentData d;
    unsigned long frames = 99, offset = 99;
    memset(&d, 0, sizeof(d));
    OSErr e = ParseSndHeader(h, &d, &frames, &offset);
    char f[5];
    fourcc(f, (unsigned long)d.format);
    printf("%s: %d flags %ld format '%s' channels %d size %d rate %08lx count %ld buffer %s reserved %ld frames %lu "
           "offset %lu\n",
           label, e, (long)d.flags, f, d.numChannels, d.sampleSize, (unsigned long)d.sampleRate, (long)d.sampleCount,
           d.buffer ? "set" : "NULL", (long)d.reserved, frames, offset);
}

static void show_offset(const char *label, SndListHandle h)
{
    long offset = 99;
    OSErr e = GetSoundHeaderOffset(h, &offset);
    printf("%s: %d offset %ld\n", label, e, offset);
}

int main(void)
{
    short len = -1;
    SndListHandle h = (SndListHandle)NewHandleClear(100);
    OSErr e = SetupSndHeader(h, 1, rate22050hz, 8, kSoundNotCompressed, kMiddleC, 1000, &len);
    printf("8-bit mono header: %d length %d\n", e, len);
    unsigned char *p = (unsigned char *)*h;
    SndListResource *r = (SndListResource *)p;
    printf("resource: format %d modifiers %d synth %u init %08lx commands %d\n", r->format, r->numModifiers,
           r->modifierPart[0].modNumber, (unsigned long)r->modifierPart[0].modInit, *(short *)(p + 10));
    SndCommand *cmd = (SndCommand *)(p + 12);
    printf("command: %04x %d %ld\n", cmd->cmd, cmd->param1, (long)cmd->param2);
    SoundHeader *sh = (SoundHeader *)(p + 20);
    printf("standard header: samples %s length %lu rate %08lx loop %lu %lu encode %u base %u\n",
           sh->samplePtr ? "set" : "NULL", (unsigned long)sh->length, (unsigned long)sh->sampleRate,
           (unsigned long)sh->loopStart, (unsigned long)sh->loopEnd, sh->encode, sh->baseFrequency);
    show_offset("offset of the 8-bit header", h);
    show_parse("parse 8-bit", h);

    e = SetupSndHeader(h, 1, rate22050hz, 16, kSoundNotCompressed, kMiddleC, 1000, &len);
    printf("16-bit mono header: %d length %d\n", e, len);
    p = (unsigned char *)*h;
    ExtSoundHeader *xh = (ExtSoundHeader *)(p + 20);
    printf("extended header: channels %lu rate %08lx encode %02x base %u frames %lu size %u aiff rate "
           "%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x init %08lx\n",
           (unsigned long)xh->numChannels, (unsigned long)xh->sampleRate, xh->encode, xh->baseFrequency,
           (unsigned long)xh->numFrames, xh->sampleSize, p[46], p[47], p[48], p[49], p[50], p[51], p[52], p[53], p[54],
           p[55], (unsigned long)((SndListResource *)p)->modifierPart[0].modInit);
    show_parse("parse 16-bit", h);

    e = SetupSndHeader(h, 2, rate44khz, 8, kSoundNotCompressed, kMiddleC, 1000, &len);
    p = (unsigned char *)*h;
    xh = (ExtSoundHeader *)(p + 20);
    printf("8-bit stereo header: %d length %d encode %02x channels %lu frames %lu init %08lx\n", e, len, xh->encode,
           (unsigned long)xh->numChannels, (unsigned long)xh->numFrames,
           (unsigned long)((SndListResource *)p)->modifierPart[0].modInit);
    show_parse("parse 8-bit stereo", h);

    e = SetupSndHeader(h, 1, rate22khz, 8, kMACE3Compression, kMiddleC, 1200, &len);
    p = (unsigned char *)*h;
    CmpSoundHeader *ch = (CmpSoundHeader *)(p + 20);
    char f[5];
    fourcc(f, ch->format);
    printf("MACE header: %d length %d encode %02x channels %lu frames %lu format '%s' id %d packet %u size %u\n", e, len,
           ch->encode, (unsigned long)ch->numChannels, (unsigned long)ch->numFrames, f, ch->compressionID,
           ch->packetSize, ch->sampleSize);
    printf("MACE header: synth %u init %08lx\n", ch->snthID, (unsigned long)((SndListResource *)p)->modifierPart[0].modInit);
    show_parse("parse MACE", h);
    show_offset("offset of the MACE header", h);

    memset(*h, 0x5a, 100);
    len = -1;
    e = SetupSndHeader(h, 1, rate22050hz, 8, 'zzzz', kMiddleC, 1000, &len);
    printf("unknown compression: %d length %d\n", e, len);

    static const struct {
        const char *label;
        OSType format;
        short id, bits;
    } kinds[] = {
        {"'raw ' 16-bit, not compressed", 'raw ', notCompressed, 16},
        {"'raw ' 16-bit", 'raw ', fixedCompression, 16},
        {"'NONE' 16-bit", 'NONE', fixedCompression, 16},
        {"'sowt' 8-bit", 'sowt', fixedCompression, 8},
        {"'ima4'", 'ima4', fixedCompression, 16},
        {"'ima4', not compressed", 'ima4', notCompressed, 16},
        {"MACE 6:1 by ID", 0, sixToOne, 8},
        {"'zzzz'", 'zzzz', fixedCompression, 16},
        {"compression 7", 'ima4', 7, 16},
    };
    for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k) {
        SetupSndHeader(h, 2, rate22050hz, kinds[k].bits, 'ulaw', kMiddleC, 1000, &len);
        ch = (CmpSoundHeader *)(*(Handle)h + 20);
        ch->format = kinds[k].format;
        ch->compressionID = kinds[k].id;
        ch->numFrames = 10;
        show_parse(kinds[k].label, h);
    }
    DisposeHandle((Handle)h);

    static const unsigned char no_sound[] = {0, 1, 0, 0, 0, 1, 0, 13, 0, 0, 0, 0, 0, 0};
    static const unsigned char bad_format[] = {0, 3, 0, 0, 0, 0};
    Handle n = NewHandle(sizeof(no_sound));
    memcpy(*n, no_sound, sizeof(no_sound));
    ((short *)*n)[0] = 1, ((short *)*n)[1] = 0, ((short *)*n)[2] = 1, ((unsigned short *)*n)[3] = callBackCmd;
    show_offset("no sound command", (SndListHandle)n);
    memcpy(*n, bad_format, sizeof(bad_format));
    ((short *)*n)[0] = 3;
    show_offset("format 3", (SndListHandle)n);
    show_parse("parse format 3", (SndListHandle)n);
    DisposeHandle(n);

    CompressionInfo ci;
    memset(&ci, 0xee, sizeof(ci));
    e = GetCompressionInfo(fixedCompression, kMACE3Compression, 1, 8, &ci);
    show_info("MACE 3:1", e, &ci);
    memset(&ci, 0xee, sizeof(ci));
    e = GetCompressionInfo(threeToOne, 0, 1, 8, &ci);
    show_info("MACE 3:1 by ID", e, &ci);
    memset(&ci, 0xee, sizeof(ci));
    e = GetCompressionInfo(fixedCompression, kMACE6Compression, 2, 8, &ci);
    show_info("MACE 6:1 stereo", e, &ci);
    memset(&ci, 0xee, sizeof(ci));
    e = GetCompressionInfo(fixedCompression, kIMACompression, 2, 16, &ci);
    show_info("IMA 4:1 stereo", e, &ci);
    memset(&ci, 0xee, sizeof(ci));
    e = GetCompressionInfo(fixedCompression, kULawCompression, 1, 16, &ci);
    show_info("uLaw", e, &ci);
    memset(&ci, 0xee, sizeof(ci));
    e = GetCompressionInfo(notCompressed, 0, 2, 16, &ci);
    show_info("uncompressed 16-bit stereo", e, &ci);
    memset(&ci, 0xee, sizeof(ci));
    e = GetCompressionInfo(fixedCompression, kSoundNotCompressed, 1, 8, &ci);
    show_info("uncompressed 8-bit", e, &ci);
    static const OSType linear[] = {k16BitBigEndianFormat, k16BitLittleEndianFormat, k8BitOffsetBinaryFormat,
                                    kFloat32Format, kFloat64Format, k24BitFormat, k32BitFormat};
    for (int k = 0; k < 14; ++k) {
        char label[16];
        memset(&ci, 0xee, sizeof(ci));
        e = GetCompressionInfo(fixedCompression, linear[k / 2], 1, k % 2 ? 16 : 8, &ci);
        fourcc(f, linear[k / 2]);
        snprintf(label, sizeof(label), "'%s' %d-bit", f, k % 2 ? 16 : 8);
        show_info(label, e, &ci);
    }
    e = GetCompressionInfo(notCompressed, 'ima4', 1, 16, &ci);
    show_info("'ima4', not compressed", e, &ci);
    e = GetCompressionInfo(fixedCompression, 'zzzz', 1, 16, &ci);
    printf("unknown format: %d, compression 7: %d\n", e, GetCompressionInfo(7, 'ima4', 1, 16, &ci));

    static const OSType names[] = {kSoundNotCompressed, kMACE3Compression, kMACE6Compression, kIMACompression,
                                   kULawCompression, kALawCompression, k16BitBigEndianFormat,
                                   k16BitLittleEndianFormat, k8BitOffsetBinaryFormat, kFloat32Format,
                                   k24BitFormat, 'zzzz'};
    for (int k = 0; k < (int)(sizeof(names) / sizeof(names[0])); ++k) {
        Str255 name;
        memset(name, 0, sizeof(name));
        e = GetCompressionName(names[k], name);
        fourcc(f, names[k]);
        printf("name of '%s': %d \"", f, e);
        for (int i = 1; i <= name[0]; ++i) printf(name[i] < 0x80 ? "%c" : "\\x%02x", name[i]);
        printf("\"\n");
    }
    return 0;
}
