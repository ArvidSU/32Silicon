// sdk: 10.6
// The Sound Converter. Expected results come from the Sound Manager 3.x notes "New Sound
// Manager Features" (SoundConverterOpen: "Output fields that are different from input fields
// will cause a conversion"; GetBufferSizes; BeginConversion resets the state; ConvertBuffer
// "will consume all the data in the input buffer"; EndConversion flushes what is left), the
// QuickTime 4.1 notes (SoundConverterFillBuffer, its fill procedure returning whether it
// provided data, kSoundConverterDidntFillBuffer and kSoundConverterHasLeftOverData),
// Inside Macintosh: Sound (1994) pp. 2-74 to 2-76 (8-bit samples are offset binary, 16-bit
// samples two's complement) and MacOSX10.6.sdk Sound.h ('twos' big-endian, 'sowt' little-endian).
// Conversion rules the sources leave open are docs/specs/sound-manager.md's decisions (Phase 3).
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static SoundComponentData desc(OSType format, short channels, short bits, unsigned long rate)
{
    SoundComponentData d;
    memset(&d, 0, sizeof(d));
    d.format = format;
    d.numChannels = channels;
    d.sampleSize = bits;
    d.sampleRate = (UnsignedFixed)(rate << 16);
    return d;
}

static void hex(const char *label, const unsigned char *p, unsigned long n)
{
    printf("%s:", label);
    for (unsigned long k = 0; k < n; ++k) printf(" %02x", p[k]);
    printf("\n");
}

static void convert(const char *label, SoundComponentData in, SoundComponentData out, const void *src,
                    unsigned long frames)
{
    SoundConverter sc = NULL;
    unsigned char dst[64];
    unsigned long of = 99, ob = 99, ef = 99, eb = 99;
    memset(dst, 0xee, sizeof(dst));
    OSErr e = SoundConverterOpen(&in, &out, &sc);
    if (e || !sc) {
        printf("%s: open %d\n", label, e);
        return;
    }
    SoundConverterBeginConversion(sc);
    e = SoundConverterConvertBuffer(sc, src, frames, dst, &of, &ob);
    OSErr e2 = SoundConverterEndConversion(sc, dst + (ob < 32 ? ob : 32), &ef, &eb);
    printf("%s: %d %lu frames %lu bytes, end %d %lu %lu\n", label, e, of, ob, e2, ef, eb);
    hex(label, dst, ob < 32 ? ob : 32);
    SoundConverterClose(sc);
}

static int fills;
static unsigned char fill_samples[2][8] = {{0x00, 0x01, 0x00, 0x02, 0x00, 0x03, 0x00, 0x04},
                                           {0x00, 0x05, 0x00, 0x06, 0x00, 0x07, 0x00, 0x08}};
static SoundComponentData fill_desc;

static Boolean fill(SoundComponentDataPtr *data, void *refCon)
{
    (void)refCon;
    if (fills >= 2) {
        ++fills;
        return false;
    }
    fill_desc = desc(k16BitBigEndianFormat, 1, 16, 22050);
    fill_desc.sampleCount = 4;
    fill_desc.buffer = fill_samples[fills++];
    *data = &fill_desc;
    return true;
}

int main(void)
{
    SoundComponentData twos = desc(k16BitBigEndianFormat, 1, 16, 22050);
    SoundComponentData sowt = desc(k16BitLittleEndianFormat, 1, 16, 22050);
    SoundConverter sc = NULL;
    OSErr e = SoundConverterOpen(&twos, &sowt, &sc);
    printf("open: %d %s\n", e, sc ? "made" : "none");
    unsigned long frames = 0, ib = 0, ob = 0;
    e = sc ? SoundConverterGetBufferSizes(sc, 1000, &frames, &ib, &ob) : -1;
    printf("buffer sizes for 1000 bytes: %d %lu frames %lu in %lu out\n", e, frames, ib, ob);
    CompressionInfo ci;
    memset(&ci, 0, sizeof(ci));
    e = sc ? SoundConverterGetInfo(sc, siCompressionFactor, &ci) : -1;
    printf("compression factor: %d spp %u bpp %u bps %u\n", e, ci.samplesPerPacket, ci.bytesPerPacket, ci.bytesPerSample);
    e = sc ? SoundConverterClose(sc) : -1;
    printf("close: %d\n", e);

    static const unsigned char be[8] = {0x12, 0x34, 0x7f, 0xff, 0x80, 0x00, 0xff, 0xff};
    convert("big to little endian", twos, sowt, be, 4);
    convert("16-bit to 8-bit", twos, desc(k8BitOffsetBinaryFormat, 1, 8, 22050), be, 4);
    static const unsigned char u8[3] = {0x80, 0xff, 0x00};
    convert("8-bit mono to 16-bit stereo", desc(k8BitOffsetBinaryFormat, 1, 8, 22050),
            desc(k16BitBigEndianFormat, 2, 16, 22050), u8, 3);
    static const short st[4] = {1000, 3000, -100, 100};
    convert("stereo to mono", desc(k16BitLittleEndianFormat, 2, 16, 22050), sowt, st, 2);
    static const short round[12] = {0x127f, 0x1280, 0x7f7f, 0x7f80, -1, -0x80, -0x81, -0x180, -0x181, -0x7fff, 1, -3};
    convert("rounding to 8-bit", sowt, desc(k8BitOffsetBinaryFormat, 1, 8, 22050), round, 12);
    convert("rounding to signed 8-bit", sowt, desc(k16BitLittleEndianFormat, 1, 8, 22050), round, 12);
    convert("rounding to mono", desc(k16BitLittleEndianFormat, 2, 16, 22050), sowt, round, 6);
    static const unsigned char odd[12] = {0x12, 0x34, 0x7f, 0xff, 0xff, 0xff, 0x7f, 0xff, 0x40, 0x80, 0, 0};
    convert("8-bit stereo to mono", desc(k8BitOffsetBinaryFormat, 2, 8, 22050), desc(k8BitOffsetBinaryFormat, 1, 8, 22050),
            odd, 6);
    convert("24-bit to 16-bit", desc(k24BitFormat, 1, 16, 22050), sowt, odd, 4);
    convert("24-bit to 8-bit", desc(k24BitFormat, 1, 16, 22050), desc(k8BitOffsetBinaryFormat, 1, 8, 22050), odd, 4);
    convert("32-bit to 16-bit", desc(k32BitFormat, 1, 16, 22050), sowt, odd, 3);
    convert("16-bit to 24-bit", sowt, desc(k24BitFormat, 1, 16, 22050), round, 4);
    convert("16-bit to 32-bit", sowt, desc(k32BitFormat, 1, 16, 22050), round, 4);
    convert("16-bit to float", sowt, desc(kFloat32Format, 1, 16, 22050), round, 4);
    static const unsigned char floats[20] = {0, 0, 0, 0, 0x3f, 0, 0, 0, 0xbf, 0, 0, 0, 0x3f, 0x80, 0, 0, 0xbf, 0x80, 0, 0};
    convert("float to 16-bit", desc(kFloat32Format, 1, 16, 22050), sowt, floats, 5);
    convert("float to 8-bit", desc(kFloat32Format, 1, 16, 22050), desc(k8BitOffsetBinaryFormat, 1, 8, 22050), floats, 5);
    convert("uLaw to 16-bit", desc(kULawCompression, 1, 16, 22050), sowt, odd, 12);
    convert("16-bit to uLaw", sowt, desc(kULawCompression, 1, 16, 22050), round, 12);
    convert("16-bit to aLaw", sowt, desc(kALawCompression, 1, 16, 22050), round, 12);
    convert("to signed 8-bit 'twos'", sowt, desc(k16BitBigEndianFormat, 1, 8, 22050), round, 4);
    convert("three channels", desc(k16BitLittleEndianFormat, 3, 16, 22050), sowt, round, 4);
    static const short ramp[4] = {0, 1000, 2000, 3000};
    convert("11025 Hz to 22050 Hz", desc(k16BitLittleEndianFormat, 1, 16, 11025), sowt, ramp, 4);

    static const struct {
        SoundComponentData in, out;
        const char *label;
        unsigned long target;
    } wanted[] = {
        {{0, 'sowt', 1, 16, 0x56220000, 0, 0, 0}, {0, 'sowt', 2, 16, 0x56220000, 0, 0, 0}, "to stereo", 1000},
        {{0, 'sowt', 2, 16, 0x56220000, 0, 0, 0}, {0, 'raw ', 1, 8, 0x56220000, 0, 0, 0}, "stereo to 8-bit mono", 1000},
        {{0, 'sowt', 1, 16, 0x56220000, 0, 0, 0}, {0, 'sowt', 1, 16, 0x2b110000, 0, 0, 0}, "to half the rate", 10},
        {{0, 'sowt', 1, 16, 0x56ee8ba3, 0, 0, 0}, {0, 'sowt', 1, 16, 0x56220000, 0, 0, 0}, "22254.5 Hz to 22050 Hz", 4096},
        {{0, 'ima4', 1, 16, 0x56220000, 0, 0, 0}, {0, 'sowt', 1, 16, 0x56220000, 0, 0, 0}, "from IMA 4:1", 1000},
        {{0, 'sowt', 1, 16, 0x56220000, 0, 0, 0}, {0, 'ima4', 1, 16, 0x56220000, 0, 0, 0}, "to IMA 4:1", 1000},
        {{0, 'sowt', 1, 16, 0x56220000, 0, 0, 0}, {0, 'ima4', 1, 16, 0x56220000, 0, 0, 0}, "too small", 100},
    };
    for (unsigned k = 0; k < sizeof(wanted) / sizeof(wanted[0]); ++k) {
        frames = ib = ob = 99;
        sc = NULL;
        SoundConverterOpen(&wanted[k].in, &wanted[k].out, &sc);
        e = sc ? SoundConverterGetBufferSizes(sc, wanted[k].target, &frames, &ib, &ob) : -1;
        printf("buffer sizes %s: %d %lu frames %lu in %lu out\n", wanted[k].label, e, frames, ib, ob);
        if (sc) SoundConverterClose(sc);
    }

    SoundComponentData slow = desc(k16BitLittleEndianFormat, 1, 16, 11025);
    sc = NULL;
    SoundConverterOpen(&slow, &sowt, &sc);
    frames = ib = ob = 0;
    e = sc ? SoundConverterGetBufferSizes(sc, 1000, &frames, &ib, &ob) : -1;
    printf("buffer sizes when doubling the rate: %d %lu frames %lu in %lu out\n", e, frames, ib, ob);
    if (sc) SoundConverterClose(sc);

    sc = NULL;
    SoundConverterOpen(&twos, &sowt, &sc);
    if (sc) SoundConverterBeginConversion(sc);
    unsigned char out[16];
    for (int k = 0; k < 3; ++k) {
        unsigned long bytes = 99, written = 99, flags = 99;
        memset(out, 0xee, sizeof(out));
        e = sc ? SoundConverterFillBuffer(sc, fill, NULL, out, 12, &bytes, &written, &flags) : -1;
        printf("fill %d: %d %lu bytes %lu frames flags %lu\n", k + 1, e, bytes, written, flags);
        hex("filled", out, bytes <= 12 ? bytes : 0);
    }
    if (sc) SoundConverterClose(sc);

    SoundComponentData bad = desc('zzzz', 1, 16, 22050);
    sc = NULL;
    e = SoundConverterOpen(&twos, &bad, &sc);
    printf("unknown output format: %d %s\n", e, sc ? "made" : "none");
    e = SoundConverterOpen(&bad, &twos, &sc);
    printf("unknown input format: %d\n", e);
    e = SoundConverterBeginConversion(NULL);
    printf("no converter: %d\n", e);
    return 0;
}
