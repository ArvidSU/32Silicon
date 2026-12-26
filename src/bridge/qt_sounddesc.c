#include <AudioToolbox/AudioToolbox.h>
#include <math.h>
#include <stdlib.h>

#include "cf.h"
#include "qt_rest.h"

enum {
    KIND_V1 = QT_FOURCC('m', 'v', 'v', '1'),
    KIND_V2 = QT_FOURCC('m', 'v', 'v', '2'),
    KIND_LOWEST = QT_FOURCC('m', 'v', 'l', 'o'),
    KIND_ANY = QT_FOURCC('m', 'v', 'n', 'y'),
    CLASS_SDES = QT_FOURCC('s', 'd', 'e', 's'),
    ID_LAYOUT = QT_FOURCC('c', 'l', 'a', 'y'),
    ID_COOKIE = QT_FOURCC('k', 'u', 'k', 'i'),
    ID_ASBD = QT_FOURCC('a', 's', 'b', 'd'),
    ID_BITRATE = QT_FOURCC('b', 'r', 'a', 't'),
    ID_TEXT = QT_FOURCC('t', 'e', 'x', 't'),
    ATOM_CHAN = QT_FOURCC('c', 'h', 'a', 'n'),
    ATOM_WAVE = QT_FOURCC('w', 'a', 'v', 'e'),
    ATOM_FRMA = QT_FOURCC('f', 'r', 'm', 'a'),
    ATOM_ESDS = QT_FOURCC('e', 's', 'd', 's'),
    ATOM_ENDA = QT_FOURCC('e', 'n', 'd', 'a'),
    FMT_MP4A = QT_FOURCC('m', 'p', '4', 'a'),
    FMT_MP3 = QT_FOURCC('m', 's', 0, 'U'),
    FMT_ALAC = QT_FOURCC('a', 'l', 'a', 'c'),
    FMT_LPCM = QT_FOURCC('l', 'p', 'c', 'm'),
    codecExtensionNotFoundErr = -8971,
};

struct info {
    AudioStreamBasicDescription asbd;
    const uint8_t *layout;
    uint32_t layout_size;
    const uint8_t *cookie;
    uint32_t cookie_size;
    uint8_t *layout_native;
    int version;
};

static uint32_t base_size(int version) { return version == 2 ? 72 : version == 1 ? 52 : 36; }

static int is_lpcm(const AudioStreamBasicDescription *a) { return a->mFormatID == kAudioFormatLinearPCM; }

static uint32_t format_code(const AudioStreamBasicDescription *a, int *little_endian_ext)
{
    *little_endian_ext = 0;
    if (a->mFormatID == kAudioFormatMPEG4AAC || a->mFormatID == kAudioFormatMPEG4AAC_HE) return FMT_MP4A;
    if (a->mFormatID == kAudioFormatMPEGLayer3) return FMT_MP3;
    if (!is_lpcm(a)) return a->mFormatID;
    int big = (a->mFormatFlags & kAudioFormatFlagIsBigEndian) != 0;
    int is_float = (a->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    int is_signed = (a->mFormatFlags & kAudioFormatFlagIsSignedInteger) != 0;
    uint32_t bits = a->mBitsPerChannel;
    if (is_float) {
        *little_endian_ext = !big;
        return bits == 64 ? QT_FOURCC('f', 'l', '6', '4') : QT_FOURCC('f', 'l', '3', '2');
    }
    if (bits <= 8 && !is_signed) return QT_FOURCC('r', 'a', 'w', ' ');
    if (bits <= 16) return big ? QT_FOURCC('t', 'w', 'o', 's') : QT_FOURCC('s', 'o', 'w', 't');
    *little_endian_ext = !big;
    return bits <= 24 ? QT_FOURCC('i', 'n', '2', '4') : QT_FOURCC('i', 'n', '3', '2');
}

static uint32_t format_id(uint32_t code)
{
    switch (code) {
    case FMT_MP4A: return kAudioFormatMPEG4AAC;
    case FMT_MP3: return kAudioFormatMPEGLayer3;
    case FMT_LPCM:
    case QT_FOURCC('t', 'w', 'o', 's'):
    case QT_FOURCC('s', 'o', 'w', 't'):
    case QT_FOURCC('r', 'a', 'w', ' '):
    case QT_FOURCC('N', 'O', 'N', 'E'):
    case QT_FOURCC('i', 'n', '2', '4'):
    case QT_FOURCC('i', 'n', '3', '2'):
    case QT_FOURCC('f', 'l', '3', '2'):
    case QT_FOURCC('f', 'l', '6', '4'):
    case 0: return kAudioFormatLinearPCM;
    }
    return code;
}

struct buffer {
    uint8_t *bytes;
    uint32_t size;
};

static void put(struct buffer *b, const void *bytes, uint32_t n)
{
    b->bytes = realloc(b->bytes, b->size + n + 1);
    memcpy(b->bytes + b->size, bytes, n);
    b->size += n;
}

static void put_atom_header(struct buffer *b, uint32_t size, uint32_t type)
{
    uint8_t h[8];
    qt_put32(h, size);
    qt_put32(h + 4, type);
    put(b, h, 8);
}

static void put_layout_atom(struct buffer *b, const uint8_t *layout, uint32_t size)
{
    put_atom_header(b, 12 + size, ATOM_CHAN);
    uint8_t zero[4] = {0};
    put(b, zero, 4);
    for (uint32_t k = 0; k + 4 <= size; k += 4) {
        uint32_t v;
        memcpy(&v, layout + k, 4);
        uint8_t be[4];
        qt_put32(be, v);
        put(b, be, 4);
    }
}

/* AAC goes into an 'esds' atom and Apple Lossless into one of its own; any other cookie is all there is in the 'wave' atom */
static void put_cookie(struct buffer *b, uint32_t code, const uint8_t *cookie, uint32_t size)
{
    int lossless = code == FMT_ALAC && (size < 12 || qt_be32(cookie + 4) != ATOM_FRMA);
    if (code != FMT_MP4A && !lossless) {
        put_atom_header(b, 8 + size, ATOM_WAVE);
        put(b, cookie, size);
        return;
    }
    uint8_t f[4], zero[4] = {0};
    qt_put32(f, code);
    put_atom_header(b, 8 + 12 + (lossless ? 0 : 12) + 12 + size + 8, ATOM_WAVE);
    put_atom_header(b, 12, ATOM_FRMA);
    put(b, f, 4);
    if (!lossless) {
        put_atom_header(b, 12, FMT_MP4A);
        put(b, zero, 4);
    }
    put_atom_header(b, 12 + size, lossless ? FMT_ALAC : ATOM_ESDS);
    put(b, zero, 4);
    put(b, cookie, size);
    put_atom_header(b, 8, 0);
}

static uint8_t *build(const AudioStreamBasicDescription *a, const uint8_t *layout, uint32_t layout_size,
                      const uint8_t *cookie, uint32_t cookie_size, uint32_t kind, uint32_t *out_size, int32_t *err)
{
    *err = paramErr;
    if (!a || a->mChannelsPerFrame < 1 || !(a->mSampleRate > 0)) return NULL;
    int lpcm = is_lpcm(a), little = 0, version;
    uint32_t code = format_code(a, &little);
    int small = a->mChannelsPerFrame <= 2 && a->mSampleRate < 65536;
    if (kind == KIND_V2 || kind == KIND_ANY) {
        version = 2;
    } else if (kind == KIND_V1) {
        if (!small) {
            *err = kQTIncompatibleDescriptionErr;
            return NULL;
        }
        version = 1;
    } else if (kind == KIND_LOWEST) {
        version = small ? 1 : 2;
    } else {
        return NULL;
    }
    struct buffer b = {calloc(1, 72), base_size(version)};
    uint8_t *d = b.bytes;
    int16_t v16 = (int16_t)version;
    memcpy(d + 16, &v16, 2);
    if (version == 2) {
        uint32_t f = lpcm ? FMT_LPCM : code;
        memcpy(d + 4, &f, 4);
        int16_t three = 3, sixteen = 16, minus2 = -2, zero = 0;
        memcpy(d + 24, &three, 2);
        memcpy(d + 26, &sixteen, 2);
        memcpy(d + 28, &minus2, 2);
        memcpy(d + 30, &zero, 2);
        uint32_t u = 65536, own = 72, ch = a->mChannelsPerFrame, x7f = 0x7F000000;
        uint32_t bits = lpcm ? a->mBitsPerChannel : 0, flags = a->mFormatFlags, bpp = a->mBytesPerPacket,
                 fpp = a->mFramesPerPacket;
        double rate = a->mSampleRate;
        memcpy(d + 32, &u, 4);
        memcpy(d + 36, &own, 4);
        memcpy(d + 40, &rate, 8);
        memcpy(d + 48, &ch, 4);
        memcpy(d + 52, &x7f, 4);
        memcpy(d + 56, &bits, 4);
        memcpy(d + 60, &flags, 4);
        memcpy(d + 64, &bpp, 4);
        memcpy(d + 68, &fpp, 4);
    } else {
        memcpy(d + 4, &code, 4);
        int16_t ch = (int16_t)a->mChannelsPerFrame, bits = a->mBitsPerChannel == 8 ? 8 : 16;
        int16_t compression = lpcm || a->mBytesPerPacket ? -1 : -2, packet = 0;
        uint32_t rate = (uint32_t)llround(a->mSampleRate * 65536.0);
        memcpy(d + 24, &ch, 2);
        memcpy(d + 26, &bits, 2);
        memcpy(d + 28, &compression, 2);
        memcpy(d + 30, &packet, 2);
        memcpy(d + 32, &rate, 4);
        uint32_t fpp = lpcm ? 1 : a->mFramesPerPacket, sample = bits / 8;
        uint32_t per_packet = lpcm ? (a->mBitsPerChannel + 7) / 8 : a->mBytesPerPacket / a->mChannelsPerFrame;
        if (!per_packet) per_packet = 1;
        uint32_t per_frame = per_packet * a->mChannelsPerFrame;
        memcpy(d + 36, &fpp, 4);
        memcpy(d + 40, &per_packet, 4);
        memcpy(d + 44, &per_frame, 4);
        memcpy(d + 48, &sample, 4);
        if (little) {
            uint8_t frma[4], one[2] = {0, 1};
            qt_put32(frma, code);
            put_atom_header(&b, 38, ATOM_WAVE);
            put_atom_header(&b, 12, ATOM_FRMA);
            put(&b, frma, 4);
            put_atom_header(&b, 10, ATOM_ENDA);
            put(&b, one, 2);
            put_atom_header(&b, 8, 0);
        }
    }
    if (layout && layout_size >= 12) put_layout_atom(&b, layout, layout_size);
    if (cookie && cookie_size) put_cookie(&b, code, cookie, cookie_size);
    memcpy(b.bytes, &b.size, 4);
    *out_size = b.size;
    *err = noErr;
    return b.bytes;
}

static const uint8_t *find(const uint8_t *p, uint32_t n, uint32_t type, uint32_t *size)
{
    uint32_t at = 0;
    while (at + 8 <= n) {
        uint32_t s = qt_be32(p + at), t = qt_be32(p + at + 4);
        if (s < 8 || at + s > n) break;
        if (t == type) {
            *size = s - 8;
            return p + at + 8;
        }
        at += s;
    }
    return NULL;
}

static int parse(const uint8_t *d, uint32_t size, struct info *out)
{
    memset(out, 0, sizeof(*out));
    if (size < 36) return 0;
    int16_t version;
    memcpy(&version, d + 16, 2);
    out->version = version;
    uint32_t base = base_size(version);
    if (size < base) return 0;
    uint32_t code;
    memcpy(&code, d + 4, 4);
    const uint8_t *ext = d + base;
    uint32_t en = size - base, n;
    AudioStreamBasicDescription *a = &out->asbd;
    a->mFormatID = format_id(code);
    const uint8_t *wave = find(ext, en, ATOM_WAVE, &n);
    uint32_t wn = n;
    const uint8_t *c = NULL;
    if (code == FMT_MP4A) {
        c = wave ? find(wave, wn, ATOM_ESDS, &n) : find(ext, en, ATOM_ESDS, &n);
        if (c && n >= 4) {
            out->cookie = c + 4;
            out->cookie_size = n - 4;
        }
    } else if (wave && !is_lpcm(a)) {
        out->cookie = wave;
        out->cookie_size = wn;
    } else if (version == 2 && (c = find(ext, en, code, &n))) {
        out->cookie = c;
        out->cookie_size = n;
    }
    const uint8_t *chan = find(ext, en, ATOM_CHAN, &n);
    if (chan && n >= 16) {
        out->layout_size = n - 4;
        out->layout_native = malloc(out->layout_size);
        for (uint32_t k = 0; k + 4 <= out->layout_size; k += 4) {
            uint32_t v = qt_be32(chan + 4 + k);
            memcpy(out->layout_native + k, &v, 4);
        }
        out->layout = out->layout_native;
    }
    if (version == 2) {
        double rate;
        uint32_t ch, bits, flags, bpp, fpp;
        memcpy(&rate, d + 40, 8);
        memcpy(&ch, d + 48, 4);
        memcpy(&bits, d + 56, 4);
        memcpy(&flags, d + 60, 4);
        memcpy(&bpp, d + 64, 4);
        memcpy(&fpp, d + 68, 4);
        a->mSampleRate = rate;
        a->mChannelsPerFrame = ch;
        a->mBitsPerChannel = bits;
        a->mFormatFlags = flags;
        a->mBytesPerPacket = bpp;
        a->mFramesPerPacket = fpp;
        if (is_lpcm(a) && fpp) a->mBytesPerFrame = bpp / fpp;
        return 1;
    }
    int16_t ch, bits, compression;
    uint32_t rate;
    memcpy(&ch, d + 24, 2);
    memcpy(&bits, d + 26, 2);
    memcpy(&compression, d + 28, 2);
    memcpy(&rate, d + 32, 4);
    a->mSampleRate = rate / 65536.0;
    a->mChannelsPerFrame = ch > 0 ? (uint32_t)ch : 1;
    if (is_lpcm(a)) {
        const uint8_t *e = find(ext, en, ATOM_ENDA, &n);
        if (!e && wave) e = find(wave, wn, ATOM_ENDA, &n);
        int little = e && n >= 2 && qt_be16(e);
        uint32_t flags = kAudioFormatFlagIsPacked;
        switch (code) {
        case QT_FOURCC('t', 'w', 'o', 's'):
        case QT_FOURCC('N', 'O', 'N', 'E'):
            flags |= kAudioFormatFlagIsSignedInteger | (bits > 8 ? kAudioFormatFlagIsBigEndian : 0);
            break;
        case QT_FOURCC('s', 'o', 'w', 't'): flags |= kAudioFormatFlagIsSignedInteger; break;
        case QT_FOURCC('r', 'a', 'w', ' '): break;
        case QT_FOURCC('i', 'n', '2', '4'): bits = 24; flags |= kAudioFormatFlagIsSignedInteger | (little ? 0 : kAudioFormatFlagIsBigEndian); break;
        case QT_FOURCC('i', 'n', '3', '2'): bits = 32; flags |= kAudioFormatFlagIsSignedInteger | (little ? 0 : kAudioFormatFlagIsBigEndian); break;
        case QT_FOURCC('f', 'l', '3', '2'): bits = 32; flags |= kAudioFormatFlagIsFloat | (little ? 0 : kAudioFormatFlagIsBigEndian); break;
        case QT_FOURCC('f', 'l', '6', '4'): bits = 64; flags |= kAudioFormatFlagIsFloat | (little ? 0 : kAudioFormatFlagIsBigEndian); break;
        }
        a->mFormatFlags = flags;
        a->mBitsPerChannel = (uint32_t)bits;
        a->mFramesPerPacket = 1;
        a->mBytesPerFrame = a->mBytesPerPacket = (uint32_t)(bits + 7) / 8 * a->mChannelsPerFrame;
        return 1;
    }
    if (version == 1) {
        uint32_t fpp, per_frame;
        memcpy(&fpp, d + 36, 4);
        memcpy(&per_frame, d + 44, 4);
        a->mFramesPerPacket = fpp;
        a->mBytesPerPacket = compression == -2 ? 0 : per_frame;
    }
    AudioStreamBasicDescription filled = *a;
    UInt32 sz = sizeof(filled);
    if (!AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, out->cookie_size, out->cookie, &sz, &filled)) {
        if (!filled.mSampleRate) filled.mSampleRate = a->mSampleRate;
        if (!filled.mChannelsPerFrame) filled.mChannelsPerFrame = a->mChannelsPerFrame;
        *a = filled;
    }
    return 1;
}

static void info_free(struct info *i) { free(i->layout_native); }

uint32_t qt_sound_desc_create(const uint8_t *asbd, const uint8_t *layout, uint32_t layout_size, const uint8_t *cookie,
                              uint32_t cookie_size, uint32_t kind, int32_t *err)
{
    AudioStreamBasicDescription a;
    if (!asbd) {
        *err = paramErr;
        return 0;
    }
    memcpy(&a, asbd, sizeof(a));
    uint32_t size = 0;
    uint8_t *bytes = build(&a, layout, layout_size, cookie, cookie_size, kind, &size, err);
    if (!bytes) return 0;
    uint32_t h = qt_handle_from(bytes, size);
    free(bytes);
    return h;
}

BRIDGE(b_QTSoundDescriptionCreate)
{
    uint32_t out = A(c, 6);
    int32_t err = paramErr;
    uint32_t h = 0;
    if (out)
        h = qt_sound_desc_create(AP(c, 0), AP(c, 1), A(c, 1) ? A(c, 2) : 0, AP(c, 3), A(c, 3) ? A(c, 4) : 0, A(c, 5),
                                 &err);
    if (out) gw32(out, h);
    R32(c, (uint32_t)err);
}

static int description(uint32_t h, struct info *i)
{
    uint8_t *d = qt_handle_data(h);
    return d && parse(d, s32_handle_size(h), i);
}

BRIDGE(b_QTSoundDescriptionConvert)
{
    uint32_t out = A(c, 3);
    struct info i;
    if (A(c, 0) != KIND_ANY || !out || !description(A(c, 1), &i)) {
        qt_clear32(out);
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t err;
    uint32_t size = 0;
    uint8_t *bytes = build(&i.asbd, i.layout, i.layout_size, i.cookie, i.cookie_size, A(c, 2), &size, &err);
    info_free(&i);
    gw32(out, bytes ? qt_handle_from(bytes, size) : 0);
    free(bytes);
    R32(c, (uint32_t)err);
}

static uint32_t default_layout(const AudioStreamBasicDescription *a, uint8_t out[12])
{
    memset(out, 0, 12);
    uint32_t n = a->mChannelsPerFrame, tag = n == 1   ? kAudioChannelLayoutTag_Mono
                                             : n == 2 ? kAudioChannelLayoutTag_Stereo
                                                      : (kAudioChannelLayoutTag_DiscreteInOrder | n);
    memcpy(out, &tag, 4);
    return 12;
}

static int bit_rate(const AudioStreamBasicDescription *a, uint32_t *out)
{
    if (is_lpcm(a)) {
        *out = (uint32_t)llround(a->mSampleRate * a->mChannelsPerFrame * a->mBitsPerChannel);
        return 1;
    }
    if (a->mBytesPerPacket && a->mFramesPerPacket) {
        *out = (uint32_t)llround(a->mBytesPerPacket * 8.0 * a->mSampleRate / a->mFramesPerPacket);
        return 1;
    }
    return 0;
}

static CFStringRef summary(const AudioStreamBasicDescription *a)
{
    char kind[64], channels[32];
    if (is_lpcm(a)) {
        int is_float = (a->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
        const char *endian = a->mBitsPerChannel <= 8 ? ""
                             : (a->mFormatFlags & kAudioFormatFlagIsBigEndian) ? " (Big Endian)" : " (Little Endian)";
        snprintf(kind, sizeof(kind), "%u-bit %s%s", (unsigned)a->mBitsPerChannel,
                 is_float ? "Float" : (a->mFormatFlags & kAudioFormatFlagIsSignedInteger) ? "Integer"
                                                                                                    : "Unsigned Integer",
                 endian);
    } else {
        const char *name = NULL;
        switch (a->mFormatID) {
        case kAudioFormatMPEG4AAC: name = "AAC"; break;
        case kAudioFormatMPEGLayer3: name = "MPEG Layer 3"; break;
        case kAudioFormatAppleLossless: name = "Apple Lossless"; break;
        case kAudioFormatAppleIMA4: name = "IMA 4:1"; break;
        case kAudioFormatULaw: name = "μ-Law 2:1"; break;
        case kAudioFormatALaw: name = "A-Law 2:1"; break;
        case kAudioFormatMACE3: name = "MACE 3:1"; break;
        case kAudioFormatMACE6: name = "MACE 6:1"; break;
        case kAudioFormatAMR: name = "AMR Narrowband"; break;
        case kAudioFormatQDesign2: name = "QDesign Music 2"; break;
        case kAudioFormatQDesign: name = "QDesign"; break;
        case kAudioFormatQUALCOMM: name = "Qualcomm PureVoice™"; break;
        case kAudioFormatAC3: name = "AC3"; break;
        case QT_FOURCC('a', 'g', 's', 'm'): name = "Apple GSM 10:1"; break;
        case 0x6D730002: name = "Microsoft ADPCM"; break;
        case 0x6D730011: name = "DVI ADPCM"; break;
        }
        if (name) snprintf(kind, sizeof(kind), "%s", name);
        else {
            uint8_t f[5] = {(uint8_t)(a->mFormatID >> 24), (uint8_t)(a->mFormatID >> 16), (uint8_t)(a->mFormatID >> 8),
                            (uint8_t)a->mFormatID, 0};
            for (int k = 0; k < 4; ++k)
                if (f[k] < 32 || f[k] > 126) f[k] = '?';
            snprintf(kind, sizeof(kind), "'%s'", f);
        }
    }
    if (a->mChannelsPerFrame == 1) snprintf(channels, sizeof(channels), "Mono");
    else if (a->mChannelsPerFrame == 2) snprintf(channels, sizeof(channels), "Stereo");
    else snprintf(channels, sizeof(channels), "%u Channels", (unsigned)a->mChannelsPerFrame);
    char text[160];
    snprintf(text, sizeof(text), "%s, %s, %.3f kHz", kind, channels, a->mSampleRate / 1000.0);
    return CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
}

struct property {
    uint32_t id, type, size;
    int settable, cf;
};

static const struct property properties[] = {
    {ID_ASBD, QT_PT_STRUCT, sizeof(AudioStreamBasicDescription), 0, 0},
    {ID_LAYOUT, QT_PT_STRUCT, 0, 1, 0},
    {ID_COOKIE, QT_PT_DATA, 0, 1, 0},
    {ID_BITRATE, QT_PT_UI32, 4, 0, 0},
    {ID_TEXT, QT_PT_CF, 4, 0, 1},
};

static const struct property *find_property(uint32_t cls, uint32_t id)
{
    if (cls != CLASS_SDES) return NULL;
    for (size_t k = 0; k < sizeof(properties) / sizeof(properties[0]); ++k)
        if (properties[k].id == id) return &properties[k];
    return NULL;
}

static uint32_t value_size(const struct property *p, const struct info *i)
{
    if (p->id == ID_LAYOUT) return i->layout ? i->layout_size : 12;
    if (p->id == ID_COOKIE) return i->cookie_size;
    return p->size;
}

static int32_t no_cookie(const struct info *i)
{
    return is_lpcm(&i->asbd) && i->version != 2 ? kQTPropertyAskLaterErr : codecExtensionNotFoundErr;
}

BRIDGE(b_QTSoundDescriptionGetPropertyInfo)
{
    const struct property *p = find_property(A(c, 1), A(c, 2));
    struct info i;
    if (!description(A(c, 0), &i)) {
        qt_prop_info(A(c, 3), A(c, 4), A(c, 5), 0, 0, 0);
        R32(c, (uint32_t)paramErr);
        return;
    }
    uint32_t brat;
    if (!p || (p->id == ID_BITRATE && !bit_rate(&i.asbd, &brat))) {
        info_free(&i);
        qt_prop_info(A(c, 3), A(c, 4), A(c, 5), 0, 0, 0);
        R32(c, (uint32_t)kQTPropertyNotSupportedErr);
        return;
    }
    if (p->id == ID_COOKIE && !i.cookie_size && no_cookie(&i) == codecExtensionNotFoundErr) {
        info_free(&i);
        qt_prop_info(A(c, 3), A(c, 4), A(c, 5), 0, 0, 0);
        R32(c, (uint32_t)codecExtensionNotFoundErr);
        return;
    }
    uint32_t flags = QT_PF_GET_NOW | (p->settable ? QT_PF_SET_NOW : 0) | (p->cf ? QT_PF_CF | QT_PF_RELEASE : 0);
    qt_prop_info(A(c, 3), A(c, 4), A(c, 5), p->type, value_size(p, &i), flags);
    info_free(&i);
    R32(c, noErr);
}

BRIDGE(b_QTSoundDescriptionGetProperty)
{
    const struct property *p = find_property(A(c, 1), A(c, 2));
    uint32_t size = A(c, 3), out = A(c, 4), used = A(c, 5);
    struct info i;
    if (!description(A(c, 0), &i)) {
        qt_clear32(used);
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t err = kQTPropertyNotSupportedErr;
    uint8_t layout[12];
    uint32_t brat;
    if (p) {
        switch (p->id) {
        case ID_ASBD: err = qt_prop_out(size, out, used, &i.asbd, sizeof(i.asbd), 0); break;
        case ID_LAYOUT:
            if (i.layout) err = qt_prop_out(size, out, used, i.layout, i.layout_size, 1);
            else err = qt_prop_out(size, out, used, layout, default_layout(&i.asbd, layout), 1);
            break;
        case ID_COOKIE: err = i.cookie_size ? qt_prop_out(size, out, used, i.cookie, i.cookie_size, 1) : no_cookie(&i); break;
        case ID_BITRATE:
            if (bit_rate(&i.asbd, &brat)) err = qt_prop_out(size, out, used, &brat, 4, 0);
            break;
        case ID_TEXT:
            if (size != 4) {
                err = kQTPropertyBadValueSizeErr;
                break;
            }
            CFStringRef text = summary(&i.asbd);
            uint32_t g = s32_cf_to_guest(text);
            err = qt_prop_out(size, out, used, &g, 4, 0);
            break;
        }
    }
    if (err) qt_clear32(used);
    info_free(&i);
    R32(c, (uint32_t)err);
}

static int32_t rewrite(uint32_t h, const struct info *i, const uint8_t *layout, uint32_t layout_size,
                       const uint8_t *cookie, uint32_t cookie_size)
{
    uint8_t *d = qt_handle_data(h);
    uint32_t size = s32_handle_size(h), base = base_size(i->version);
    uint32_t code;
    memcpy(&code, d + 4, 4);
    struct buffer b = {NULL, 0};
    put(&b, d, base);
    uint32_t at = base;
    while (at + 8 <= size) {
        uint32_t n = qt_be32(d + at), type = qt_be32(d + at + 4);
        if (n < 8 || at + n > size) break;
        int cookie_atom = type == ATOM_WAVE || (i->version == 2 && type == code && code != FMT_LPCM) ||
                          (code == FMT_MP4A && type == ATOM_ESDS);
        if (type != ATOM_CHAN && !cookie_atom) put(&b, d + at, n);
        at += n;
    }
    if (layout && layout_size >= 12) put_layout_atom(&b, layout, layout_size);
    if (cookie && cookie_size) {
        uint32_t real = i->version == 2 && code == FMT_LPCM ? i->asbd.mFormatID : code;
        put_cookie(&b, real, cookie, cookie_size);
    }
    memcpy(b.bytes, &b.size, 4);
    int32_t err = qt_handle_set(h, b.bytes, b.size);
    free(b.bytes);
    return err;
}

BRIDGE(b_QTSoundDescriptionSetProperty)
{
    const struct property *p = find_property(A(c, 1), A(c, 2));
    uint32_t size = A(c, 3), in = A(c, 4);
    struct info i;
    if (!description(A(c, 0), &i)) {
        R32(c, (uint32_t)paramErr);
        return;
    }
    int32_t err;
    if (!p) err = kQTPropertyNotSupportedErr;
    else if (!p->settable) err = kQTPropertyReadOnlyErr;
    else if (size && !in) err = paramErr;
    else if (p->id == ID_LAYOUT && size < 12) err = kQTPropertyBadValueSizeErr;
    else {
        uint8_t *value = size ? malloc(size) : NULL;
        if (size) memcpy(value, g2h(in), size);
        uint8_t *cookie = i.cookie_size ? malloc(i.cookie_size) : NULL;
        uint32_t cookie_size = i.cookie_size;
        if (cookie) memcpy(cookie, i.cookie, cookie_size);
        if (p->id == ID_LAYOUT) err = rewrite(A(c, 0), &i, value, size, cookie, cookie_size);
        else err = rewrite(A(c, 0), &i, i.layout, i.layout_size, value, size);
        free(cookie);
        free(value);
    }
    info_free(&i);
    R32(c, (uint32_t)err);
}

static const struct bridge_def defs[] = {
    BFN("_QTSoundDescriptionCreate", b_QTSoundDescriptionCreate),
    BFN("_QTSoundDescriptionConvert", b_QTSoundDescriptionConvert),
    BFN("_QTSoundDescriptionGetProperty", b_QTSoundDescriptionGetProperty),
    BFN("_QTSoundDescriptionGetPropertyInfo", b_QTSoundDescriptionGetPropertyInfo),
    BFN("_QTSoundDescriptionSetProperty", b_QTSoundDescriptionSetProperty),
};

void qt_sounddesc_register(void) { bridge_register(defs, sizeof(defs) / sizeof(defs[0])); }
