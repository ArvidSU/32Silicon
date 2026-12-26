// sdk: 10.6
// Sound files opened as movies, from a file and from memory: WAVE, AIFF, IMA 4:1, MP3 and AAC, the resource id that comes
// back, how their samples are counted and what they refer to. Expected results are those of Mac OS X 10.7.5.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static unsigned char bytes[100000];
static long size;

static void put(const void *p, long n)
{
    memcpy(bytes + size, p, n);
    size += n;
}

static void big(UInt32 v, int n)
{
    while (n--) bytes[size++] = (unsigned char)(v >> 8 * n);
}

static void little(UInt32 v, int n)
{
    for (; n--; v >>= 8) bytes[size++] = (unsigned char)v;
}

static void wave(int channels, int bits, long frames)
{
    long n = frames * channels * bits / 8;
    size = 0;
    put("RIFF", 4), little(36 + n, 4), put("WAVEfmt ", 8), little(16, 4), little(1, 2), little(channels, 2), little(22050, 4);
    little(22050 * channels * bits / 8, 4), little(channels * bits / 8, 2), little(bits, 2), put("data", 4), little(n, 4);
    for (long k = 0; k < n; ++k) bytes[size++] = (unsigned char)(k * 7);
}

static void aiff(OSType compression, int channels, long packets, int packet)
{
    static const unsigned char rate[10] = {0x40, 0x0d, 0xac, 0x44};
    long n = packets * packet;
    size = 0;
    put("FORM", 4), big(4 + (compression ? 12 + 8 + 24 : 8 + 18) + 16 + n, 4), put(compression ? "AIFC" : "AIFF", 4);
    if (compression) put("FVER", 4), big(4, 4), big(0xa2805140, 4);
    put("COMM", 4), big(compression ? 24 : 18, 4), big(channels, 2), big(packets, 4), big(16, 2), put(rate, 10);
    if (compression) big(compression, 4), big(0, 2);
    put("SSND", 4), big(8 + n, 4), big(0, 8);
    for (long k = 0; k < n; ++k) bytes[size++] = 0;
}

static void mp3(int second, const int *sizes, const int *headers, int kinds, int frames)
{
    size = 0;
    memset(bytes, 0, sizeof(bytes));
    for (int k = 0; k < frames; ++k) {
        bytes[size] = 0xff;
        bytes[size + 1] = (unsigned char)second;
        bytes[size + 2] = (unsigned char)headers[k % kinds];
        bytes[size + 3] = 4;
        size += sizes[k % kinds];
    }
}

static void aac(int frames)
{
    static const unsigned char frame[13] = {0xff, 0xf1, 0x50, 0x80, 0x01, 0xbf, 0xfc, 0x21, 0x20, 0x03, 0x40, 0x68, 0x1c};
    size = 0;
    for (int k = 0; k < frames; ++k) put(frame, sizeof(frame));
}

static void about(Movie movie)
{
    Media media = GetTrackMedia(GetMovieIndTrack(movie, 1));
    SoundDescriptionV1Handle h = (SoundDescriptionV1Handle)NewHandle(0);
    GetMediaSampleDescription(media, 1, (SampleDescriptionHandle)h);
    SoundDescription *d = &(*h)->desc;
    char format[5] = {(char)(d->dataFormat >> 24), (char)(d->dataFormat >> 16), (char)(d->dataFormat >> 8), (char)d->dataFormat};
    if (!format[2]) format[2] = '.';
    Handle ref = NULL;
    OSType type = 0;
    GetMediaDataRef(media, 1, &ref, &type, NULL);
    printf("    %ld tracks, %ld at %ld, media %ld at %ld, %ld samples, %ld bytes of %s in %s\n", GetMovieTrackCount(movie),
           GetMovieDuration(movie), GetMovieTimeScale(movie), GetMediaDuration(media), GetMediaTimeScale(media),
           GetMediaSampleCount(media), GetMediaDataSize(media, 0, GetMediaDuration(media)), format,
           type == HandleDataHandlerSubType ? "memory" : type == rAliasType ? "a file" : "something else");
    printf("    version %d, %d channels, %d bits, compression %d, rate %lx", d->version, d->numChannels, d->sampleSize,
           d->compressionID, (long)d->sampleRate);
    if (d->version == 1 && d->compressionID != variableCompression)
        printf(", %lu samples and %lu bytes a packet, %lu a frame", (*h)->samplesPerPacket, (*h)->bytesPerPacket,
               (*h)->bytesPerFrame);
    printf("\n");
}

static void go(const char *name)
{
    char path[1100];
    getcwd(path, 1000);
    strcat(strcat(path, "/"), name);
    FILE *f = fopen(path, "wb");
    fwrite(bytes, 1, size, f);
    fclose(f);
    Handle ref = NULL, data = NULL;
    OSType type = 0;
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(text, kQTNativeDefaultPathStyle, 0, &ref, &type);
    Movie movie = NULL;
    short id = 77;
    int err = NewMovieFromDataRef(&movie, newMovieActive, &id, ref, type);
    printf("%s: %d id %d\n", name, err, id);
    if (movie) about(movie);
    PtrToHand(bytes, &data, size);
    PtrToHand(&data, &ref, sizeof(data));
    Str255 hint;
    hint[0] = (unsigned char)strlen(name);
    memcpy(hint + 1, name, hint[0]);
    PtrAndHand(hint, ref, hint[0] + 1);
    id = 77;
    movie = NULL;
    err = NewMovieFromDataRef(&movie, newMovieActive, &id, ref, HandleDataHandlerSubType);
    printf("  from memory: %d id %d\n", err, id);
    if (movie) about(movie);
    unlink(path);
}

int main(void)
{
    static const int one[] = {384}, rate[] = {0x94}, sizes[] = {417, 104, 522, 208}, rates[] = {0x90, 0x10, 0xa0, 0x50};
    EnterMovies();
    wave(1, 16, 3000);
    go("sound-import-16.wav");
    wave(2, 8, 500);
    go("sound-import-8.wav");
    aiff(0, 2, 4410, 4);
    go("sound-import.aif");
    aiff('ima4', 2, 100, 68);
    go("sound-import.aifc");
    mp3(0xfb, one, rate, 1, 40);
    go("sound-import-constant.mp3");
    mp3(0xfb, sizes, rates, 4, 40);
    memcpy(bytes + 36, "Xing\0\0\0\1\0\0\0\47", 12);
    go("sound-import-variable.mp3");
    aac(24);
    go("sound-import.aac");

    Movie movie = NewMovie(newMovieActive), reopened = NULL;
    Handle saved = NewHandle(0), ref = NULL;
    PutMovieIntoHandle(movie, saved);
    PtrToHand(&saved, &ref, sizeof(saved));
    short id = 77;
    printf("movie in memory: %d", NewMovieFromDataRef(&reopened, newMovieActive, &id, ref, HandleDataHandlerSubType));
    printf(" id %d\n", id);
    ExitMovies();
    return 0;
}
