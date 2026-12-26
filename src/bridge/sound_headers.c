#include "sound_internal.h"
#include "carbon_files.h"
#include "../log.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>

#define F SND_FOURCC

enum {
    notCompressed = 0, fixedCompression = -1, variableCompression = -2, threeToOne = 3, sixToOne = 4,
    soundCmd = 80, bufferCmd = 81, dataOffsetFlag = 0x8000, sampledSynth = 5, initMono = 0x80, initStereo = 0xc0,
    initMACE3 = 0x0300, initMACE6 = 0x0400, MACE3snthID = 11, MACE6snthID = 13,
    kMicrosoftADPCM = F('m', 's', 0, 2), kMicrosoftIMA = F('m', 's', 0, 0x11), kMicrosoftMP3 = F('m', 's', 0, 0x55),
};

static const struct codec {
    struct snd_cinfo info;
    const char *name;
} codecs[] = {
    {{F('M', 'A', 'C', '3'), threeToOne, 6, 2, 1}, "MACE 3:1"},
    {{F('M', 'A', 'C', '6'), sixToOne, 6, 1, 1}, "MACE 6:1"},
    {{F('i', 'm', 'a', '4'), fixedCompression, 64, 34, 2}, "IMA 4:1"},
    {{F('u', 'l', 'a', 'w'), fixedCompression, 1, 1, 2}, "\xb5Law 2:1"},
    {{F('a', 'l', 'a', 'w'), fixedCompression, 1, 1, 2}, "ALaw 2:1"},
    {{F('f', 'l', '3', '2'), fixedCompression, 1, 4, 2}, "32-bit Floating Point"},
    {{F('f', 'l', '6', '4'), fixedCompression, 1, 8, 2}, "64-bit Floating Point"},
    {{F('i', 'n', '2', '4'), fixedCompression, 1, 3, 2}, "24-bit Integer"},
    {{F('i', 'n', '3', '2'), fixedCompression, 1, 4, 2}, "32-bit Integer"},
    {{F('d', 'v', 'c', 'a'), fixedCompression, 267, 30000, 2}, "DV"},
    {{F('Q', 'D', 'M', 'C'), fixedCompression, 8192, 278, 2}, "QDesign Music 1 Decoder"},
    {{F('Q', 'D', 'M', '2'), fixedCompression, 4096, 139, 2}, "QDesign Music 2"},
    {{F('Q', 'c', 'l', 'p'), fixedCompression, 160, 35, 2}, "Qualcomm PureVoice\xaa"},
    {{F('.', 'm', 'p', '3'), fixedCompression, 2304, 417, 2}, "MPEG Layer-3 Audio"},
    {{kMicrosoftMP3, fixedCompression, 2304, 417, 2}, "MPEG Layer-3 Audio"},
    {{kMicrosoftADPCM, fixedCompression, 500, 256, 2}, "MS ADPCM"},
    {{kMicrosoftIMA, fixedCompression, 2041, 1024, 2}, "DVI IMA"},
    {{F('m', 'p', '4', 'a'), variableCompression, 1024, 1, 2}, "MPEG-4 Audio"},
    {{F('d', 'v', 'i', ' '), fixedCompression, 5120, 2564, 2}, "DVI 4:1"},
};

static const struct codec *codec_for(uint32_t format)
{
    for (size_t k = 0; k < sizeof(codecs) / sizeof(codecs[0]); ++k)
        if (codecs[k].info.format == format) return &codecs[k];
    return NULL;
}

int snd_compression(int16_t id, uint32_t format, int16_t bits, struct snd_cinfo *out)
{
    if (id == notCompressed) format = F('N', 'O', 'N', 'E');
    else if (id == threeToOne) format = F('M', 'A', 'C', '3');
    else if (id == sixToOne) format = F('M', 'A', 'C', '6');
    else if (id != fixedCompression && id != variableCompression) return 0;
    if (format == F('N', 'O', 'N', 'E')) format = bits == 8 ? F('r', 'a', 'w', ' ') : F('s', 'o', 'w', 't');
    if (format == F('r', 'a', 'w', ' ')) {
        uint16_t bytes = (uint16_t)((bits > 0 ? bits : 0) / 8);
        *out = (struct snd_cinfo){format, notCompressed, 1, bytes, bytes};
        return 1;
    }
    if (format == F('t', 'w', 'o', 's') || format == F('s', 'o', 'w', 't')) {
        uint16_t bytes = bits == 8 ? 1 : 2;
        *out = (struct snd_cinfo){format, bits == 8 ? notCompressed : fixedCompression, 1, bytes, bytes};
        return 1;
    }
    const struct codec *codec = codec_for(format);
    if (codec) *out = codec->info;
    return codec != NULL;
}

int snd_is_compressed(uint32_t format)
{
    return format == F('M', 'A', 'C', '3') || format == F('M', 'A', 'C', '6') || format == F('i', 'm', 'a', '4') ||
           format == F('u', 'l', 'a', 'w') || format == F('a', 'l', 'a', 'w');
}

static const char *compression_name(uint32_t format)
{
    if (format == F('r', 'a', 'w', ' ')) return "";
    if (format == F('t', 'w', 'o', 's')) return "16-bit Big Endian";
    if (format == F('s', 'o', 'w', 't')) return "16-bit Little Endian";
    const struct codec *codec = codec_for(format);
    return codec ? codec->name : NULL;
}

void snd_x80_words(uint32_t rate, uint16_t words[5])
{
    memset(words, 0, 5 * sizeof(*words));
    if (!rate) return;
    int top = 31;
    while (!(rate & (1u << top))) --top;
    uint64_t mantissa = (uint64_t)rate << (63 - top);
    words[0] = (uint16_t)(16383 + top - 16);
    for (int k = 0; k < 4; ++k) words[1 + k] = (uint16_t)(mantissa >> (48 - 16 * k));
}

uint32_t snd_x80_fixed(const uint16_t words[5])
{
    uint64_t mantissa = 0;
    for (int k = 0; k < 4; ++k) mantissa = mantissa << 16 | words[1 + k];
    int exponent = (words[0] & 0x7fff) - 16383 - 63 + 16;
    if ((words[0] & 0x8000) || !mantissa) return 0;
    long double v = ldexpl((long double)mantissa, exponent);
    if (v >= 4294967295.0L) return 0xffffffffu;
    return (uint32_t)llroundl(v);
}

static void put_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void put_be32(uint8_t *p, uint32_t v)
{
    put_be16(p, (uint16_t)(v >> 16));
    put_be16(p + 2, (uint16_t)v);
}

static uint16_t get_be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t get_be32(const uint8_t *p) { return (uint32_t)get_be16(p) << 16 | get_be16(p + 2); }

int16_t snd_header_offset(uint32_t data, uint32_t size, uint32_t *offset)
{
    *offset = 0;
    if (!data || size < 6) return snd_badFormat;
    int16_t format = (int16_t)gr16(data);
    uint32_t at;
    if (format == 1) at = 4 + 6u * gr16(data + 2);
    else if (format == 2) at = 4;
    else return snd_badFormat;
    if (at + 2 > size) return snd_badFormat;
    uint32_t count = gr16(data + at);
    at += 2;
    for (uint32_t k = 0; k < count && at + 8 <= size; ++k, at += 8) {
        uint16_t cmd = gr16(data + at);
        if ((cmd & dataOffsetFlag) && ((cmd & 0x7fff) == soundCmd || (cmd & 0x7fff) == bufferCmd)) {
            *offset = gr32(data + at + 4);
            return snd_noErr;
        }
    }
    return snd_badFormat;
}

struct parsed {
    uint32_t format;
    uint16_t channels, bits;
    uint32_t rate, count, frames, data;
};

static int16_t parse_header(uint32_t h, struct parsed *out)
{
    memset(out, 0, sizeof(*out));
    if (!h || !gr32(h)) return snd_badFormat;
    uint32_t data = gr32(h), size = gr32(h + 4), offset;
    int16_t err = snd_header_offset(data, size, &offset);
    if (err) return err;
    if (offset > size || size - offset < 22) return snd_badFormat;
    uint32_t sh = data + offset;
    uint8_t encode = gr8(sh + 20);
    out->rate = gr32(sh + 8);
    if (encode == 0x00) {
        out->format = F('r', 'a', 'w', ' ');
        out->channels = 1;
        out->bits = 8;
        out->count = out->frames = gr32(sh + 4);
        out->data = offset + 22;
        return snd_noErr;
    }
    if ((encode != 0xff && encode != 0xfe) || size - offset < 64) return snd_badFormat;
    out->channels = (uint16_t)gr32(sh + 4);
    out->frames = out->count = gr32(sh + 22);
    out->data = offset + 64;
    if (encode == 0xff) {
        out->bits = gr16(sh + 48);
        out->format = out->bits == 8 ? F('r', 'a', 'w', ' ') : F('t', 'w', 'o', 's');
        return snd_noErr;
    }
    uint32_t format = gr32(sh + 40);
    int16_t id = (int16_t)gr16(sh + 56);
    out->bits = gr16(sh + 62);
    if (id == notCompressed) {
        if (format == F('r', 'a', 'w', ' ') && out->bits != 8) format = F('t', 'w', 'o', 's');
        else if (format != F('t', 'w', 'o', 's') && format != F('s', 'o', 'w', 't')) format = F('N', 'O', 'N', 'E');
        id = fixedCompression;
    } else if (!format) {
        format = F('N', 'O', 'N', 'E');
    }
    struct snd_cinfo ci;
    out->format = format;
    if (!snd_compression(id, format, (int16_t)out->bits, &ci)) return siInvalidCompression_;
    out->format = ci.format;
    uint64_t count = (uint64_t)out->frames * ci.samples_per_packet;
    out->count = count > 0xffffffffu ? 0xffffffffu : (uint32_t)count;
    return snd_noErr;
}

BRIDGE(b_GetSoundHeaderOffset)
{
    uint32_t h = A(c, 0), offset = 0;
    int16_t err = !h ? snd_nilHandleErr : gr32(h) ? snd_header_offset(gr32(h), gr32(h + 4), &offset) : snd_badFormat;
    if (h && A(c, 1)) gw32(A(c, 1), err ? 0 : offset);
    R32(c, (uint32_t)(int32_t)err);
}

static void store_info(uint32_t d, uint32_t format, uint16_t channels, uint16_t bits, uint32_t rate, uint32_t count)
{
    if (!d) return;
    gw32(d, 0);
    gw32(d + 4, format);
    gw16(d + 8, channels);
    gw16(d + 10, bits);
    gw32(d + 12, rate);
    gw32(d + 16, count);
    gw32(d + 20, 0);
    gw32(d + 24, 0);
}

BRIDGE(b_ParseSndHeader)
{
    struct parsed p;
    int16_t err = A(c, 0) ? parse_header(A(c, 0), &p) : snd_nilHandleErr;
    if (!err || err == siInvalidCompression_) {
        store_info(A(c, 1), p.format, p.channels, p.bits, p.rate, p.count);
        if (A(c, 2)) gw32(A(c, 2), p.frames);
        if (A(c, 3)) gw32(A(c, 3), p.data);
    }
    R32(c, (uint32_t)(int32_t)err);
}

static void put_words(uint32_t at, uint32_t rate)
{
    uint16_t words[5];
    snd_x80_words(rate, words);
    for (int k = 0; k < 5; ++k) put_be16(g2h(at + 2 * k), words[k]);
}

BRIDGE(b_SetupSndHeader)
{
    uint32_t h = A(c, 0);
    int16_t channels = (int16_t)A(c, 1), bits = (int16_t)A(c, 3);
    uint32_t rate = A(c, 2), compression = A(c, 4), bytes = A(c, 6), length_out = A(c, 7);
    uint8_t base = (uint8_t)A(c, 5);
    if (!compression) compression = F('N', 'O', 'N', 'E');
    struct snd_cinfo ci;
    if (!snd_compression(fixedCompression, compression, bits, &ci)) {
        if (length_out) gw16(length_out, 84);
        R32(c, (uint32_t)(int32_t)siInvalidCompression_);
        return;
    }
    int mace = compression == F('M', 'A', 'C', '3') ? threeToOne : compression == F('M', 'A', 'C', '6') ? sixToOne : 0;
    int standard = compression == F('N', 'O', 'N', 'E') && channels == 1 && bits == 8;
    uint32_t length = standard ? 42 : 84;
    if (!h || !gr32(h) || gr32(h + 4) < length) {
        R32(c, (uint32_t)(int32_t)snd_memFullErr);
        return;
    }
    uint32_t p = gr32(h), sh = p + 20;
    memset(g2h(p), 0, length);
    gw16(p, 1);
    gw16(p + 2, 1);
    gw16(p + 4, sampledSynth);
    gw32(p + 6, (channels == 2 ? initStereo : initMono) | (mace == threeToOne ? initMACE3 : mace ? initMACE6 : 0));
    gw16(p + 10, 1);
    gw16(p + 12, bufferCmd | dataOffsetFlag);
    gw16(p + 14, 0);
    gw32(p + 16, 20);
    gw32(sh + 8, rate);
    gw8(sh + 21, base);
    if (standard) {
        gw32(sh + 4, bytes);
    } else if (compression == F('N', 'O', 'N', 'E')) {
        uint32_t frame = (uint32_t)(channels > 0 ? channels : 1) * (uint32_t)bits;
        gw32(sh + 4, (uint32_t)channels);
        gw8(sh + 20, 0xff);
        gw32(sh + 22, frame ? (uint32_t)((uint64_t)bytes * 8 / frame) : 0);
        put_words(sh + 26, rate);
        gw16(sh + 48, (uint16_t)bits);
    } else {
        uint32_t frame = (uint32_t)ci.bytes_per_packet * (uint32_t)(channels > 0 ? channels : 1);
        gw32(sh + 4, (uint32_t)channels);
        gw8(sh + 20, 0xfe);
        gw32(sh + 22, frame ? bytes / frame : 0);
        put_words(sh + 26, rate);
        gw32(sh + 40, mace ? 0 : compression);
        gw16(sh + 56, (uint16_t)(mace ? mace : fixedCompression));
        gw16(sh + 58, (uint16_t)(mace ? ci.bytes_per_packet * 8 : 0));
        gw16(sh + 60, mace == threeToOne ? MACE3snthID : mace ? MACE6snthID : 0);
        gw16(sh + 62, (uint16_t)(ci.id < 0 ? 16 : bits));
    }
    if (length_out) gw16(length_out, (uint16_t)length);
    R32(c, 0);
}

BRIDGE(b_GetCompressionInfo)
{
    int16_t id = (int16_t)A(c, 0), channels = (int16_t)A(c, 2), bits = (int16_t)A(c, 3);
    uint32_t info = A(c, 4);
    struct snd_cinfo ci;
    if (!info) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    if (!snd_compression(id, A(c, 1), bits, &ci)) {
        gw32(info + 4, A(c, 1));
        R32(c, (uint32_t)(int32_t)siInvalidCompression_);
        return;
    }
    gw32(info, 20);
    gw32(info + 4, ci.format);
    gw16(info + 8, (uint16_t)ci.id);
    gw16(info + 10, ci.samples_per_packet);
    gw16(info + 12, ci.bytes_per_packet);
    gw16(info + 14, (uint16_t)(ci.bytes_per_packet * channels));
    gw16(info + 16, ci.bytes_per_sample);
    gw16(info + 18, 0);
    R32(c, 0);
}

BRIDGE(b_GetCompressionName)
{
    const char *name = compression_name(A(c, 0));
    uint32_t out = A(c, 1);
    if (out && name) {
        size_t n = strlen(name);
        gw8(out, (uint8_t)n);
        if (n) memcpy(g2h(out + 1), name, n);
    }
    R32(c, name ? 0 : (uint32_t)(int32_t)siInvalidCompression_);
}

static const char *aifc_name(uint32_t compression)
{
    switch (compression) {
    case F('M', 'A', 'C', '3'): return "MACE 3-to-1";
    case F('M', 'A', 'C', '6'): return "MACE 6-to-1";
    case F('r', 'a', 'w', ' '): case F('t', 'w', 'o', 's'): case F('s', 'o', 'w', 't'): case F('f', 'l', '3', '2'):
    case F('f', 'l', '6', '4'): case F('i', 'n', '2', '4'): case F('i', 'n', '3', '2'): return " ";
    default: return "unknown";
    }
}

BRIDGE(b_SetupAIFFHeader)
{
    int fd = s32_fork_fd((int16_t)A(c, 0));
    int16_t channels = (int16_t)A(c, 1), bits = (int16_t)A(c, 3);
    uint32_t rate = A(c, 2), compression = A(c, 4) ? A(c, 4) : F('N', 'O', 'N', 'E'), bytes = A(c, 5),
             frames = A(c, 6);
    if (fd < 0) {
        R32(c, (uint32_t)(int32_t)snd_fnOpnErr);
        return;
    }
    int plain = compression == F('N', 'O', 'N', 'E');
    const char *name = aifc_name(compression);
    uint32_t frame_bits = (uint32_t)(channels > 0 ? channels : 1);
    struct snd_cinfo ci;
    if (plain || !strcmp(name, " ")) {
        frame_bits *= (uint32_t)bits;
    } else if (snd_compression(fixedCompression, compression, bits, &ci)) {
        frame_bits *= 8u * ci.bytes_per_packet;
        if (ci.bytes_per_sample == 2) bits = 16;
    } else {
        frame_bits = 0;
    }
    if (frame_bits) frames = (uint32_t)((uint64_t)bytes * 8 / frame_bits);
    uint8_t head[128];
    size_t n = 12;
    memcpy(head, "FORM", 4);
    memcpy(head + 8, plain ? "AIFF" : "AIFC", 4);
    if (!plain) {
        memcpy(head + n, "FVER", 4);
        put_be32(head + n + 4, 4);
        put_be32(head + n + 8, 0xa2805140);
        n += 12;
    }
    size_t name_length = strlen(name), pstring = (1 + name_length + 1) & ~(size_t)1;
    uint32_t comm = plain ? 18 : (uint32_t)(22 + pstring);
    memcpy(head + n, "COMM", 4);
    put_be32(head + n + 4, comm);
    uint8_t *cm = head + n + 8;
    put_be16(cm, (uint16_t)channels);
    put_be32(cm + 2, frames);
    put_be16(cm + 6, (uint16_t)bits);
    uint16_t words[5];
    snd_x80_words(rate, words);
    for (int k = 0; k < 5; ++k) put_be16(cm + 8 + 2 * k, words[k]);
    if (!plain) {
        put_be32(cm + 18, compression);
        memset(cm + 22, 0, pstring);
        cm[22] = (uint8_t)name_length;
        memcpy(cm + 23, name, name_length);
    }
    n += 8 + comm;
    memcpy(head + n, "SSND", 4);
    put_be32(head + n + 4, 8 + bytes);
    put_be32(head + n + 8, 0);
    put_be32(head + n + 12, 0);
    n += 16;
    put_be32(head + 4, (uint32_t)(n - 8 + bytes + (bytes & 1)));
    ssize_t wrote = write(fd, head, n);
    int16_t err = wrote == (ssize_t)n ? 0 : wrote < 0 && errno == EBADF ? -61 : s32_errno_oserr(errno);
    R32(c, (uint32_t)(int32_t)err);
}

BRIDGE(b_ParseAIFFHeader)
{
    int fd = s32_fork_fd((int16_t)A(c, 0));
    uint32_t info = A(c, 1), frames_out = A(c, 2), offset_out = A(c, 3);
    if (fd < 0) {
        R32(c, (uint32_t)(int32_t)snd_fnOpnErr);
        return;
    }
    off_t at = lseek(fd, 0, SEEK_CUR), end = lseek(fd, 0, SEEK_END);
    uint8_t head[12];
    if (at < 0 || pread(fd, head, 12, at) != 12 || memcmp(head, "FORM", 4)) {
        R32(c, (uint32_t)(int32_t)snd_badFileFormat);
        return;
    }
    int compressed_form = !memcmp(head + 8, "AIFC", 4);
    if (!compressed_form && memcmp(head + 8, "AIFF", 4)) {
        R32(c, (uint32_t)(int32_t)snd_paramErr);
        return;
    }
    int have_comm = 0, have_ssnd = 0;
    uint16_t channels = 0, bits = 0;
    uint32_t frames = 0, rate = 0, format = F('t', 'w', 'o', 's'), data = 0;
    at += 12;
    while (at + 8 <= end) {
        uint8_t chunk[8 + 26];
        if (pread(fd, chunk, 8, at) != 8) break;
        uint32_t size = get_be32(chunk + 4);
        if (!memcmp(chunk, "COMM", 4)) {
            size_t want = compressed_form ? 22 : 18;
            if (size < want) {
                R32(c, (uint32_t)(int32_t)snd_paramErr);
                return;
            }
            if (pread(fd, chunk + 8, want, at + 8) != (ssize_t)want) break;
            const uint8_t *cm = chunk + 8;
            channels = get_be16(cm);
            frames = get_be32(cm + 2);
            bits = (uint16_t)((get_be16(cm + 6) + 7) & ~7);
            uint16_t words[5];
            for (int k = 0; k < 5; ++k) words[k] = get_be16(cm + 8 + 2 * k);
            rate = snd_x80_fixed(words);
            if (compressed_form && get_be32(cm + 18) != F('N', 'O', 'N', 'E')) format = get_be32(cm + 18);
            have_comm = 1;
        } else if (!memcmp(chunk, "SSND", 4)) {
            data = (uint32_t)(at + 16);
            have_ssnd = 1;
        }
        at += 8 + (off_t)size + (size & 1);
    }
    if (!have_comm || !have_ssnd) {
        R32(c, (uint32_t)(int32_t)snd_badFileFormat);
        return;
    }
    struct snd_cinfo ci;
    int known = snd_compression(fixedCompression, format, (int16_t)bits, &ci);
    uint64_t count = (uint64_t)frames * (known ? ci.samples_per_packet : 1);
    store_info(info, format, channels, bits, rate, count > 0xffffffffu ? 0xffffffffu : (uint32_t)count);
    if (frames_out) gw32(frames_out, frames);
    if (offset_out) gw32(offset_out, data);
    lseek(fd, at < end ? at : end, SEEK_SET);
    R32(c, known ? 0 : (uint32_t)(int32_t)siInvalidCompression_);
}

struct decode_feed {
    const uint8_t *bytes;
    uint32_t packets, bytes_per_packet;
    int done;
};

static OSStatus decode_input(AudioConverterRef converter, UInt32 *packets, AudioBufferList *io,
                             AudioStreamPacketDescription **descriptions, void *refcon)
{
    struct decode_feed *f = refcon;
    if (descriptions) *descriptions = NULL;
    if (f->done || !f->packets) {
        *packets = 0;
        io->mBuffers[0].mData = NULL;
        io->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }
    f->done = 1;
    *packets = f->packets;
    io->mBuffers[0].mData = (void *)f->bytes;
    io->mBuffers[0].mDataByteSize = f->packets * f->bytes_per_packet;
    return noErr;
}

static int16_t *decode_packets(const AudioStreamBasicDescription *in, const uint8_t *bytes, uint32_t packets, uint32_t *frames)
{
    uint32_t channels = in->mChannelsPerFrame;
    AudioStreamBasicDescription out = {0};
    out.mFormatID = kAudioFormatLinearPCM;
    out.mSampleRate = in->mSampleRate;
    out.mChannelsPerFrame = channels;
    out.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    out.mBitsPerChannel = 16;
    out.mFramesPerPacket = 1;
    out.mBytesPerFrame = out.mBytesPerPacket = 2 * channels;
    AudioConverterRef converter = NULL;
    if (AudioConverterNew(in, &out, &converter)) return NULL;
    uint64_t total = (uint64_t)packets * in->mFramesPerPacket;
    if (total > (1u << 28)) total = 1u << 28;
    int16_t *samples = calloc((size_t)(total ? total : 1), 2 * channels);
    if (!samples) {
        AudioConverterDispose(converter);
        return NULL;
    }
    struct decode_feed feed = {bytes, packets, in->mBytesPerPacket, 0};
    UInt32 got = (UInt32)total;
    AudioBufferList list = {1, {{channels, (UInt32)(total * 2 * channels), samples}}};
    OSStatus s = AudioConverterFillComplexBuffer(converter, decode_input, &feed, &got, &list, NULL);
    AudioConverterDispose(converter);
    if (s && !got) {
        free(samples);
        return NULL;
    }
    *frames = got;
    return samples;
}

int16_t *snd_decode(struct snd_decoder *state, uint32_t format, uint32_t channels, double rate, const uint8_t *bytes,
                    uint32_t packets, uint32_t *frames)
{
    *frames = 0;
    if (!channels || channels > 2 || rate <= 0) return NULL;
    if (snd_is_mace(format)) {
        size_t count = (size_t)packets * 6 * channels;
        int16_t *wide = malloc(count * 2 + 1);
        if (!wide) return NULL;
        int8_t *bytes_out = (int8_t *)wide + count;
        snd_mace_decode(state->mace, format, channels, bytes, packets, bytes_out);
        for (size_t k = 0; k < count; ++k) wide[k] = (int16_t)(bytes_out[k] * 256 | (uint8_t)bytes_out[k]);
        *frames = packets * 6;
        return wide;
    }
    AudioStreamBasicDescription in = {0};
    in.mFormatID = format;
    in.mSampleRate = rate;
    in.mChannelsPerFrame = channels;
    UInt32 n = sizeof(in);
    if (AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, &n, &in) || !in.mBytesPerPacket ||
        !in.mFramesPerPacket)
        return NULL;
    return decode_packets(&in, bytes, packets, frames);
}

int snd_is_wave_adpcm(uint32_t format) { return format == kMicrosoftADPCM || format == kMicrosoftIMA; }

int16_t *snd_decode_blocks(uint32_t format, uint32_t channels, double rate, const uint8_t *bytes, uint32_t blocks,
                           uint32_t block_bytes, uint32_t block_frames, uint32_t *frames)
{
    AudioStreamBasicDescription in = {rate, format, 0, block_bytes, block_frames, 0, channels, 0, 0};
    *frames = 0;
    if (!channels || channels > 2 || rate <= 0 || !block_bytes || !block_frames) return NULL;
    return decode_packets(&in, bytes, blocks, frames);
}

int snd_is_mp3(uint32_t format) { return format == kMicrosoftMP3 || format == F('.', 'm', 'p', '3'); }

void snd_mp3_reset(struct snd_mp3 *state)
{
    if (state->converter) AudioConverterDispose(state->converter);
    free(state->bytes);
    memset(state, 0, sizeof(*state));
}

static uint32_t mp3_frame(const uint8_t *b, AudioStreamBasicDescription *in)
{
    static const uint16_t kbits[2][15] = {{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320},
                                          {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}};
    static const uint32_t rates[3] = {44100, 48000, 32000};
    uint32_t version = b[1] >> 3 & 3, bits = b[2] >> 4, rate = b[2] >> 2 & 3;
    if (b[0] != 0xff || (b[1] & 0xe6) != 0xe2 || version == 1 || !bits || bits == 15 || rate == 3) return 0;
    uint32_t hz = rates[rate] >> (version == 3 ? 0 : version == 2 ? 1 : 2), frames = version == 3 ? 1152 : 576;
    *in = (AudioStreamBasicDescription){hz, kAudioFormatMPEGLayer3, 0, 0, frames, 0, b[3] >> 6 == 3 ? 1 : 2, 0, 0};
    return frames / 8 * kbits[version != 3][bits] * 1000 / hz + (b[2] >> 1 & 1);
}

enum { mp3_decoder_delay = 529 };

struct mp3_feed {
    const uint8_t *bytes;
    AudioStreamPacketDescription *packets;
    uint32_t count, at;
};

static OSStatus mp3_input(AudioConverterRef converter, UInt32 *packets, AudioBufferList *io,
                          AudioStreamPacketDescription **descriptions, void *refcon)
{
    struct mp3_feed *f = refcon;
    if (f->at == f->count) {
        *packets = 0;
        io->mBuffers[0].mData = NULL;
        io->mBuffers[0].mDataByteSize = 0;
        return 'more';
    }
    AudioStreamPacketDescription *p = &f->packets[f->at++];
    *packets = 1;
    io->mBuffers[0].mData = (void *)(f->bytes + p->mStartOffset);
    io->mBuffers[0].mDataByteSize = p->mDataByteSize;
    p->mStartOffset = 0;
    if (descriptions) *descriptions = p;
    return noErr;
}

int16_t *snd_mp3_decode(struct snd_mp3 *state, uint32_t channels, const uint8_t *bytes, uint32_t size, uint32_t *frames)
{
    *frames = 0;
    if (size > state->room - state->size) {
        uint8_t *more = realloc(state->bytes, (size_t)state->size + size);
        if (!more) return NULL;
        state->bytes = more;
        state->room = state->size + size;
    }
    if (size) memcpy(state->bytes + state->size, bytes, size);
    state->size += size;
    struct mp3_feed feed = {state->bytes, malloc((state->size / 24 + 1) * sizeof(*feed.packets)), 0, 0};
    uint32_t at = 0, total = 0;
    int first = !state->converter;
    while (feed.packets && at + 4 <= state->size) {
        AudioStreamBasicDescription in;
        uint32_t length = mp3_frame(state->bytes + at, &in);
        if (length < 24 || (state->converter && (in.mSampleRate != state->in.mSampleRate ||
                                                 in.mChannelsPerFrame != state->in.mChannelsPerFrame))) {
            ++at;
            continue;
        }
        if (length > state->size - at) break;
        if (!state->converter) {
            AudioStreamBasicDescription out = {in.mSampleRate, kAudioFormatLinearPCM,
                                               kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2 * channels, 1,
                                               2 * channels, channels, 16, 0};
            state->in = in;
            if (AudioConverterNew(&in, &out, &state->converter)) {
                state->converter = NULL;
                break;
            }
            *frames = mp3_decoder_delay;
        }
        feed.packets[feed.count++] = (AudioStreamPacketDescription){at, 0, length};
        total += in.mFramesPerPacket;
        at += length;
    }
    if (*frames > total) *frames = total;
    int16_t *samples = calloc((size_t)total + 1, 2 * channels);
    while (samples && feed.count && *frames < total) {
        UInt32 got = total - *frames;
        AudioBufferList list = {1, {{channels, got * 2 * channels, samples + (size_t)*frames * channels}}};
        OSStatus s = AudioConverterFillComplexBuffer(state->converter, mp3_input, &feed, &got, &list, NULL);
        *frames += got;
        if (s || !got) break;
    }
    /* Intel's decoder keeps its newest frame back until more data comes. */
    if (samples && first && state->converter && *frames < total) {
        size_t held = (size_t)(total - *frames) * channels;
        memmove(samples + held, samples, (size_t)*frames * 2 * channels);
        memset(samples, 0, held * 2);
        *frames = total;
    }
    free(feed.packets);
    memmove(state->bytes, state->bytes + at, state->size - at);
    state->size -= at;
    return samples;
}

static const struct bridge_def defs[] = {
    BFN("_GetSoundHeaderOffset", b_GetSoundHeaderOffset),
    BFN("_ParseSndHeader", b_ParseSndHeader),
    BFN("_SetupSndHeader", b_SetupSndHeader),
    BFN("_GetCompressionInfo", b_GetCompressionInfo),
    BFN("_GetCompressionName", b_GetCompressionName),
    BFN("_SetupAIFFHeader", b_SetupAIFFHeader),
    BFN("_ParseAIFFHeader", b_ParseAIFFHeader),
    BFN("_NewSoundParamUPP", bridge_upp_new),
    BFN("_DisposeSoundParamUPP", bridge_upp_dispose),
    BFN("_InvokeSoundParamUPP", bridge_upp_invoke1),
    BFN("_NewSoundConverterFillBufferDataUPP", bridge_upp_new),
    BFN("_DisposeSoundConverterFillBufferDataUPP", bridge_upp_dispose),
    BFN("_InvokeSoundConverterFillBufferDataUPP", bridge_upp_invoke2),
    BFN("_InvokeSndCallBackUPP", bridge_upp_invoke2),
    BFN("_InvokeSICompletionUPP", bridge_upp_invoke1),
    BFN("_InvokeSIInterruptUPP", bridge_upp_invoke4),
};

void bridge_sound_headers_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
