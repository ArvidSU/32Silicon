// sdk: 10.6
// The Sound Converter with the compressed formats of WAVE files: ADPCM blocks of the usual size and of one the program names, and MP3 frames

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char blocks[8192];
static short samples[20000];

static void fill(int block, int channels, int adpcm)
{
    unsigned seed = 12345;
    for (int i = 0; i < (int)sizeof(blocks); ++i) {
        seed = seed * 1103515245 + 12345;
        blocks[i] = (unsigned char)(seed >> 16 & 0x79);
    }
    for (int at = 0; at + block <= (int)sizeof(blocks); at += block) {
        unsigned char *p = blocks + at;
        if (adpcm) {
            memset(p, 0, (size_t)(7 * channels));
            for (int c = 0; c < channels; ++c) p[c] = (unsigned char)(c + 1), p[channels + 2 * c] = 16;
        } else {
            memset(p, 0, (size_t)(4 * channels));
        }
    }
}

static void put32(unsigned char *p, unsigned v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }
static void le16(unsigned char *p, int v) { p[0] = v, p[1] = v >> 8; }

static OSErr name_block(SoundConverter sc, int tag, int channels, int block, int frames)
{
    static unsigned char atoms[200];
    static const short pairs[] = {256, 0, 512, -256, 0, 0, 192, 64, 240, 0, 460, -208, 392, -232};
    int extra = tag == 2 ? 32 : 2, format = 18 + extra;
    memset(atoms, 0, sizeof(atoms));
    put32(atoms, 12), put32(atoms + 4, 'frma'), put32(atoms + 8, 0x6d730000 + tag);
    unsigned char *a = atoms + 12;
    put32(a, 8 + format), put32(a + 4, 0x6d730000 + tag);
    a += 8;
    le16(a, tag), le16(a + 2, channels), le16(a + 4, 22050), le16(a + 8, 11025), le16(a + 12, block), le16(a + 14, 4);
    le16(a + 16, extra), le16(a + 18, frames);
    if (tag == 2) {
        le16(a + 20, 7);
        for (int i = 0; i < 14; ++i) le16(a + 22 + 2 * i, pairs[i]);
    }
    a += format;
    put32(a, 8);
    return SoundConverterSetInfo(sc, siDecompressionParams, atoms);
}

static void convert(int tag, int channels, int block, int packets)
{
    int usual = (tag == 2 ? 256 : 1024) * channels;
    SoundComponentData in = {0, 0x6d730000 + tag, channels, 16, rate22050hz, 0, NULL, 0};
    SoundComponentData out = {0, k16BitNativeEndianFormat, channels, 16, rate22050hz, 0, NULL, 0};
    SoundConverter sc = NULL;
    unsigned long frames = 9, bytes = 9, room = 9;
    printf("%d %s block %d:", tag, channels == 2 ? "stereo" : "mono", block);
    printf(" open %d", SoundConverterOpen(&in, &out, &sc));
    if (!sc) {
        printf("\n");
        return;
    }
    if (block != usual) printf(" named %d", name_block(sc, tag, channels, block, tag == 2 ? (block / channels - 7) * 2 + 2 : (block / channels - 4) * 2 + 1));
    printf(" sizes %d", SoundConverterGetBufferSizes(sc, 16384, &frames, &bytes, &room));
    printf(" %lu %lu %lu", frames, bytes, room);
    fill(block, channels, tag == 2);
    memset(samples, 0, sizeof(samples));
    SoundConverterBeginConversion(sc);
    frames = bytes = 9;
    printf(" convert %d", SoundConverterConvertBuffer(sc, blocks, (unsigned long)packets, samples, &frames, &bytes));
    printf(" %lu %lu", frames, bytes);
    unsigned sum = 0;
    for (unsigned long i = 0; i < bytes / 2 && i < 20000; ++i) sum = sum * 31 + (unsigned short)samples[i];
    printf(" sum %08x first", sum);
    for (int i = 0; i < 8; ++i) printf(" %d", samples[i]);
    printf("\n");
    SoundConverterClose(sc);
}

static unsigned char song[417 * 40];
static ExtendedSoundComponentData part;
static int song_at, song_step, by_size;

static Boolean more(SoundComponentDataPtr *out, void *ref)
{
    (void)ref;
    int left = (int)sizeof(song) - song_at, n = song_step < left ? song_step : left;
    if (!n) return false;
    memset(&part, 0, sizeof(part));
    part.desc.flags = kExtendedSoundData;
    part.desc.format = kMPEGLayer3Format;
    part.desc.numChannels = 2;
    part.desc.sampleSize = 16;
    part.desc.sampleRate = rate44khz;
    part.desc.buffer = song + song_at;
    part.desc.sampleCount = by_size ? 1 : n / 417 * 1152;
    part.recordSize = sizeof(part);
    part.extendedFlags = kExtendedSoundBufferSizeValid | (by_size ? kExtendedSoundSampleCountNotValid : 0);
    part.bufferSize = n;
    song_at += n;
    *out = (SoundComponentDataPtr)&part;
    return true;
}

static void play_song(const char *what, int step, unsigned long room)
{
    static unsigned char atoms[58] = {0, 0, 0, 12, 'f', 'r', 'm', 'a', 'm', 's', 0, 0x55, 0, 0, 0, 38, 'm', 's', 0, 0x55,
                                      0x55, 0, 2, 0, 0x44, 0xac, 0, 0, 0x80, 0x3e, 0, 0, 1, 0, 0, 0, 12, 0, 1, 0, 2, 0, 0, 0,
                                      0xa1, 1, 1, 0, 0x71, 5, 0, 0, 0, 8};
    SoundComponentData in = {0, kMPEGLayer3Format, 2, 16, rate44khz, 0, NULL, 0};
    SoundComponentData out = {0, k16BitNativeEndianFormat, 2, 16, rate44khz, 0, NULL, 0};
    SoundConverter sc = NULL;
    unsigned long frames = 9, bytes = 9, need = 9, flags = 9, total = 0;
    short *pcm = malloc(room);
    int loud = 0, turns = 0;
    printf("mp3 %s: open %d", what, SoundConverterOpen(&in, &out, &sc));
    if (!sc) {
        printf("\n");
        return;
    }
    printf(" parameters %d", SoundConverterSetInfo(sc, siDecompressionParams, atoms));
    printf(" sizes %d", SoundConverterGetBufferSizes(sc, 32768, &frames, &bytes, &need));
    printf(" %lu %lu %lu", frames, bytes, need);
    for (int i = 0; i < 40; ++i) memcpy(song + 417 * i, "\xff\xfb\x90\x04", 4);
    song_at = 0;
    song_step = step;
    SoundConverterBeginConversion(sc);
    SoundConverterFillBufferDataUPP upp = NewSoundConverterFillBufferDataUPP(more);
    do {
        frames = bytes = flags = 9;
        OSErr e = SoundConverterFillBuffer(sc, upp, NULL, pcm, room, &bytes, &frames, &flags);
        if (!turns) printf(" first %d %lu %lu %lx", e, bytes, frames, flags);
        for (unsigned long i = 0; i < bytes / 2; ++i) loud |= pcm[i];
        total += frames;
    } while (!(flags & kSoundConverterDidntFillBuffer) && ++turns < 200);
    printf(" silent %d last flags %lx\n  %s frames in all %lu\n", !loud, flags, what, total);
    SoundConverterEndConversion(sc, pcm, &frames, &bytes);
    SoundConverterClose(sc);
    free(pcm);
}

int main(void)
{
    convert(2, 1, 256, 2);
    convert(2, 2, 512, 2);
    convert(17, 1, 1024, 2);
    convert(17, 2, 2048, 2);
    convert(2, 1, 512, 2);
    convert(2, 2, 1024, 2);
    convert(17, 1, 512, 2);
    convert(17, 2, 1024, 2);
    play_song("at once", sizeof(song), 400000);
    by_size = 1;
    play_song("by size", sizeof(song), 400000);
    play_song("in parts", 417 * 8, 32768);
    return 0;
}
