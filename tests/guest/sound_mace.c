// sdk: 10.6
// MACE 3:1 and 6:1 through the Sound Converter: pseudo-random packets, mono and stereo, whole and split over calls,
// the decoder's extremes, and how the fill procedure counts compressed samples. Checksums cover every sample.
// The answers are Mac OS X 10.7.5's.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

enum { PACKETS = 20000 };

static unsigned char packets[PACKETS * 4];
static short samples[PACKETS * 12 + 64];
static unsigned long seed;

static unsigned next(void) { return (unsigned)((seed = seed * 1103515245 + 12345) >> 16) & 0x7fff; }

static unsigned long checksum(const void *data, unsigned long bytes)
{
    unsigned long sum = 0;
    for (unsigned long i = 0; i < bytes; ++i) sum = sum * 31 + ((const unsigned char *)data)[i];
    return sum;
}

static SoundConverter make(OSType from, int channels, OSType to, int out_channels, int bits, unsigned long rate)
{
    SoundComponentData in = {0, from, channels, from == 'ima4' ? 16 : 8, rate22050hz, 0, NULL, 0};
    SoundComponentData out = {0, to, out_channels, bits, rate, 0, NULL, 0};
    SoundConverter sc = NULL;
    OSErr err = SoundConverterOpen(&in, &out, &sc);
    if (err) printf("open %d\n", err);
    return sc;
}

static void decode(const char *label, OSType from, int channels, int count, int split, OSType to, int out_channels, int bits,
                   unsigned long rate)
{
    SoundConverter sc = make(from, channels, to, out_channels, bits, rate);
    if (!sc) return;
    int size = (from == 'MAC3' ? 2 : 1) * channels;
    unsigned long total = 0, frames = 0, all = 0;
    OSErr err = SoundConverterBeginConversion(sc);
    for (int at = 0; !err && at < count; at += split) {
        unsigned long bytes = 0;
        err = SoundConverterConvertBuffer(sc, packets + at * size, count - at < split ? count - at : split,
                                          (char *)samples + total, &frames, &bytes);
        total += bytes;
        all += frames;
    }
    printf("%s: %d, %lu frames %lu bytes %08lx, %d %d\n", label, err, all, total, checksum(samples, total), samples[1000],
           samples[total / 2 - 1]);
    SoundConverterClose(sc);
}

struct feed {
    OSType format;
    int left, count, at;
};

static pascal Boolean more(SoundComponentDataPtr *data, void *refcon)
{
    static SoundComponentData block;
    struct feed *f = refcon;
    if (!f->left) return false;
    memset(&block, 0, sizeof(block));
    block.format = f->format;
    block.numChannels = 1;
    block.sampleSize = f->format == 'ima4' ? 16 : 8;
    block.sampleRate = rate22050hz;
    block.sampleCount = f->count;
    block.buffer = packets + f->at;
    f->at += f->count;
    --f->left;
    *data = &block;
    return true;
}

int main(void)
{
    static const OSType kinds[2] = {'MAC3', 'MAC6'};
    static const char *const names[2] = {"3:1", "6:1"};
    char label[80];
    seed = 1;
    for (int i = 0; i < (int)sizeof(packets); ++i) packets[i] = (unsigned char)next();
    for (int k = 0; k < 2; ++k) {
        for (int channels = 1; channels <= 2; ++channels) {
            for (int split = PACKETS; split; split = split == PACKETS ? 37 : 0) {
                snprintf(label, sizeof(label), "%s %s by %d", names[k], channels == 1 ? "mono" : "stereo", split);
                decode(label, kinds[k], channels, PACKETS, split, k16BitNativeEndianFormat, channels, 16, rate22050hz);
            }
        }
        decode(k ? "6:1 to 8 bits" : "3:1 to 8 bits", kinds[k], 1, 2000, 500, 'raw ', 1, 8, rate22050hz);
        decode(k ? "6:1 mono to stereo" : "3:1 mono to stereo", kinds[k], 1, 2000, 500, 'twos', 2, 16, rate22050hz);
        decode(k ? "6:1 stereo to mono" : "3:1 stereo to mono", kinds[k], 2, 2000, 500, 'sowt', 1, 16, rate22050hz);
        SoundConverter sc = make(kinds[k], 2, 'sowt', 2, 16, rate22050hz);
        unsigned long frames = 0, in = 0, out = 0;
        int err = SoundConverterGetBufferSizes(sc, 1000, &frames, &in, &out);
        printf("%s buffer sizes: %d, %lu packets %lu bytes in, %lu out\n", names[k], err, frames, in, out);
        SoundConverterClose(sc);
    }
    for (int code = 0; code < 256; ++code) {
        memset(packets, code, 100);
        packets[50] = (unsigned char)~code;
        for (int k = 0; k < 2; ++k) {
            SoundConverter sc = make(kinds[k], 1, 'sowt', 1, 16, rate22050hz);
            unsigned long frames = 0, bytes = 0;
            SoundConverterBeginConversion(sc);
            SoundConverterConvertBuffer(sc, packets, k ? 100 : 50, samples + 2000 * k, &frames, &bytes);
            SoundConverterClose(sc);
        }
        if (code % 32 == 31 || code == 0x6b || code == 0x94)
            printf("byte %02x: %08lx %d %d, %08lx %d %d\n", code, checksum(samples, 600), samples[20], samples[299],
                   checksum(samples + 2000, 1200), samples[2020], samples[2599]);
    }
    seed = 1;
    for (int i = 0; i < 400; ++i) packets[i] = (unsigned char)next();
    static const OSType fills[3] = {'MAC3', 'MAC6', 'ima4'};
    static const int counts[3] = {40, 6, 100};
    SoundConverterFillBufferDataUPP upp = NewSoundConverterFillBufferDataUPP(more);
    for (int k = 0; k < 9; ++k) {
        if (k == 6) memset(packets, 0, sizeof(packets));
        struct feed feed = {fills[k / 3], 3, counts[k % 3], 0};
        SoundConverter sc = make(feed.format, 1, 'sowt', 1, 16, rate22050hz);
        unsigned long total = 0, all = 0, flags = 0;
        int err = SoundConverterBeginConversion(sc);
        for (int n = 0; n < 6; ++n) {
            unsigned long bytes = 0, frames = 0;
            err |= SoundConverterFillBuffer(sc, upp, &feed, (char *)samples + total, 700, &bytes, &frames, &flags);
            total += bytes;
            all += frames;
        }
        printf("filled from 3 times %d samples of %s: %d, %lu frames %lu bytes %08lx, flags %lx\n", counts[k % 3],
               k < 3 ? "3:1" : k < 6 ? "6:1" : "IMA", err, all, total, checksum(samples, total), flags);
        SoundConverterClose(sc);
    }
    return 0;
}
