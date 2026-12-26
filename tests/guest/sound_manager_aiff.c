// sdk: 10.6
// SetupAIFFHeader and ParseAIFFHeader. Expected results come from Inside Macintosh: Sound
// (1994) p. 3-171 (SetupAIFFHeader: AIFF for uncompressed and AIFF-C for compressed sounds,
// "written starting at the current file position ... left at the end of the header", the
// Form, Format Version, Common and Sound Data chunks with no sound data), p. 2-61 and the
// AIFF-C specification (chunk layouts, big-endian, 80-bit extended rates, the FVER
// timestamp 0xA2805140, pstrings padded to even length, compression names), p. 2-60 (22254.54545 Hz
// is $400DADDD1745D145826B), and the Sound Manager 3.x notes (ParseAIFFHeader's outputs,
// "flags Always returns 0", "buffer Always returns 0"). The rest is docs/specs/sound-manager.md's
// decisions (Phase 1). Files are made only under $TMPDIR.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void path_for(char *out, size_t size, const char *name)
{
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !tmp[0]) tmp = "/tmp/";
    snprintf(out, size, "%s%s%s", tmp, tmp[strlen(tmp) - 1] == '/' ? "" : "/", name);
}

static short open_file(const char *name, const unsigned char *bytes, size_t count)
{
    char path[1024];
    path_for(path, sizeof(path), name);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    if (count) fwrite(bytes, 1, count, f);
    fclose(f);
    FSRef ref;
    FSSpec spec;
    short refnum = 0;
    if (FSPathMakeRef((const UInt8 *)path, &ref, NULL) || FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &spec, NULL) ||
        FSpOpenDF(&spec, fsRdWrPerm, &refnum))
        return 0;
    return refnum;
}

static void dump(const char *label, const char *name, int count)
{
    char path[1024];
    unsigned char bytes[128];
    path_for(path, sizeof(path), name);
    FILE *f = fopen(path, "rb");
    int got = f ? (int)fread(bytes, 1, (size_t)count, f) : 0;
    if (f) fclose(f);
    printf("%s:", label);
    for (int k = 0; k < got; ++k) printf("%s%02x", k % 16 ? "" : " ", bytes[k]);
    printf("\n");
}

static void parse_at(const char *label, short refnum, long start)
{
    SoundComponentData d;
    unsigned long frames = 99, offset = 99;
    long mark = -1;
    memset(&d, 0xee, sizeof(d));
    SetFPos(refnum, fsFromStart, start);
    OSErr e = ParseAIFFHeader(refnum, &d, &frames, &offset);
    GetFPos(refnum, &mark);
    unsigned long f = e ? 0 : (unsigned long)d.format;
    if (e) {
        printf("%s: %d\n", label, e);
        return;
    }
    printf("%s: %d flags %ld format '%c%c%c%c' channels %d size %d rate %08lx count %ld buffer %s reserved %ld frames %lu "
           "offset %lu mark %ld\n",
           label, e, (long)d.flags, (int)(f >> 24 & 0xff), (int)(f >> 16 & 0xff), (int)(f >> 8 & 0xff),
           (int)(f & 0xff), d.numChannels, d.sampleSize, (unsigned long)d.sampleRate, (long)d.sampleCount,
           d.buffer ? "set" : "NULL", (long)d.reserved, frames, offset, mark);
}

static void parse(const char *label, short refnum) { parse_at(label, refnum, 0); }

static size_t put(unsigned char *p, const char *id, unsigned long size)
{
    memcpy(p, id, 4);
    p[4] = (unsigned char)(size >> 24), p[5] = (unsigned char)(size >> 16), p[6] = (unsigned char)(size >> 8);
    p[7] = (unsigned char)size;
    return 8;
}

int main(void)
{
    short ref = open_file("scp-plain.aiff", NULL, 0);
    printf("open: %s\n", ref ? "yes" : "no");
    if (!ref) return 0;
    OSErr e = SetupAIFFHeader(ref, 1, rate22050hz, 16, kSoundNotCompressed, 2000, 0);
    long mark = -1;
    GetFPos(ref, &mark);
    printf("AIFF header: %d mark %ld\n", e, mark);
    static unsigned char data[2000];
    long count = sizeof(data);
    FSWrite(ref, &count, data);
    parse("parse AIFF", ref);
    parse_at("parse from inside the header", ref, 7);
    FSClose(ref);
    dump("AIFF bytes", "scp-plain.aiff", 54);

    ref = open_file("scp-mace.aifc", NULL, 0);
    static const unsigned char junk[5] = {1, 2, 3, 4, 5};
    count = sizeof(junk);
    FSWrite(ref, &count, junk);
    e = SetupAIFFHeader(ref, 1, rate22khz, 8, kMACE3Compression, 1200, 0);
    GetFPos(ref, &mark);
    printf("AIFF-C header after 5 bytes: %d mark %ld\n", e, mark);
    parse_at("parse after 5 bytes", ref, 5);
    FSClose(ref);
    char path[1024];
    path_for(path, sizeof(path), "scp-mace.aifc");
    FILE *f = fopen(path, "rb");
    unsigned char bytes[128];
    int got = f ? (int)fread(bytes, 1, sizeof(bytes), f) : 0;
    if (f) fclose(f);
    printf("AIFF-C bytes:");
    for (int k = 5; k < got && k < 5 + 82; ++k) printf("%s%02x", (k - 5) % 16 ? "" : " ", bytes[k]);
    printf("\n");
    ref = open_file("scp-mace2.aifc", bytes + 5, got > 5 ? (size_t)(got - 5) : 0);
    parse("parse AIFF-C", ref);
    FSClose(ref);

    ref = open_file("scp-bad.aiff", NULL, 0);
    e = SetupAIFFHeader(ref, 1, rate22050hz, 16, 'zzzz', 2000, 0);
    printf("unknown compression: %d\n", e);
    FSClose(ref);
    dump("unknown compression", "scp-bad.aiff", 78);
    ref = open_file("scp-ulaw.aifc", NULL, 0);
    e = SetupAIFFHeader(ref, 2, rate44khz, 8, kULawCompression, 2000, 0);
    FSClose(ref);
    dump("uLaw", "scp-ulaw.aifc", 78);
    ref = open_file("scp-twos.aifc", NULL, 0);
    e = SetupAIFFHeader(ref, 2, rate44khz, 16, k16BitBigEndianFormat, 2000, 0);
    FSClose(ref);
    dump("'twos'", "scp-twos.aifc", 72);
    printf("not open: %d\n", SetupAIFFHeader(12345, 1, rate22050hz, 16, kSoundNotCompressed, 2000, 0));

    unsigned char file[256];
    size_t n = 12;
    memset(file, 0, sizeof(file));
    memcpy(file + 8, "AIFC", 4);
    n += put(file + n, "NAME", 5);
    memcpy(file + n, "hello", 5);
    n += 6;
    n += put(file + n, "COMM", 24);
    unsigned char *c = file + n;
    c[1] = 2, c[5] = 10, c[7] = 16;
    memcpy(c + 8, "\x40\x0e\xac\x44\x00\x00\x00\x00\x00\x00", 10);
    memcpy(c + 18, "sowt", 4);
    n += 24;
    n += put(file + n, "SSND", 8 + 4 + 40);
    file[n + 3] = 4;
    n += 8 + 4 + 40;
    put(file, "FORM", (unsigned long)(n - 8));
    ref = open_file("scp-sowt.aifc", file, n);
    parse("parse little-endian AIFF-C", ref);
    FSClose(ref);

    memset(file, 0, sizeof(file));
    n = 12;
    memcpy(file + 8, "AIFC", 4);
    n += put(file + n, "FVER", 4);
    file[n] = 0xa2, file[n + 1] = 0x80, file[n + 2] = 0x51, file[n + 3] = 0x40;
    n += 4;
    n += put(file + n, "COMM", 30);
    c = file + n;
    c[1] = 1, c[5] = 3, c[7] = 32;
    memcpy(c + 8, "\x40\x0e\xbb\x80\x00\x00\x00\x00\x00\x00", 10);
    memcpy(c + 18, "fl32", 4);
    c[22] = 7;
    memcpy(c + 23, "Float32", 7);
    n += 30;
    n += put(file + n, "SSND", 8 + 12);
    n += 8 + 12;
    put(file, "FORM", (unsigned long)(n - 8));
    ref = open_file("scp-float.aifc", file, n);
    parse("parse float AIFF-C", ref);
    FSClose(ref);

    static const unsigned char wave[44] = {'R', 'I', 'F', 'F', 36, 0, 0, 0, 'W', 'A', 'V', 'E'};
    ref = open_file("scp-wave.wav", wave, sizeof(wave));
    parse("parse a WAVE file", ref);
    FSClose(ref);
    return 0;
}
