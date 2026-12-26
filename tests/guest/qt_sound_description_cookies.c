// sdk: 10.6
// The atoms that a decoder's settings go into in a sound description, and the settings that come back out.
#include <stdio.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_qdesign_clips.h"

static void hex(const UInt8 *p, long n)
{
    for (long k = 0; k < n; ++k) printf("%02x", p[k]);
    printf("\n");
}

static void ask(OSType format, const char *name, const void *cookie, int size)
{
    static const QTSoundDescriptionKind kinds[] = {kQTSoundDescriptionKind_Movie_LowestPossibleVersion, kQTSoundDescriptionKind_Movie_Version2};
    AudioStreamBasicDescription a = {44100, format, 0, 278, 4096, 0, 2, 0, 0};
    char code[5] = {format >> 24, format >> 16, format >> 8, format, 0};
    for (int k = 0; k < 2; ++k) {
        SoundDescriptionHandle h = NULL;
        int err = QTSoundDescriptionCreate(&a, NULL, 0, (void *)cookie, size, kinds[k], &h);
        printf("%s %s, kind %d: %d ", code, name, k, err);
        if (!h) {
            printf("\n");
            continue;
        }
        hex((UInt8 *)*h + 36, (*h)->descSize - 36);
        UInt8 back[100];
        ByteCount used = 0;
        err = QTSoundDescriptionGetProperty(h, kQTPropertyClass_SoundDescription, kQTSoundDescriptionPropertyID_MagicCookie, sizeof(back), back, &used);
        printf("  back %d ", err);
        hex(back, used);
        DisposeHandle((Handle)h);
    }
}

static void ask_without(const char *name, OSType format, int bits, UInt32 flags, QTSoundDescriptionKind kind)
{
    int bytes = bits / 8;
    AudioStreamBasicDescription a = {44100, format, flags | kAudioFormatFlagIsPacked, 2 * bytes, 1, 2 * bytes, 2, bits, 0};
    if (format != 'lpcm') a = (AudioStreamBasicDescription){44100, format, 0, 68, 64, 0, 2, 0, 0};
    SoundDescriptionHandle h = NULL;
    int err = QTSoundDescriptionCreate(&a, NULL, 0, NULL, 0, kind, &h);
    ByteCount size = 0;
    UInt8 back[100];
    ByteCount used = 0;
    printf("%s: %d", name, err);
    if (!h) {
        printf("\n");
        return;
    }
    printf(", version %d, %d bytes", (*h)->version, (int)(*h)->descSize);
    err = QTSoundDescriptionGetPropertyInfo(h, kQTPropertyClass_SoundDescription, kQTSoundDescriptionPropertyID_MagicCookie, NULL, &size, NULL);
    printf(", cookie %d %lu", err, size);
    err = QTSoundDescriptionGetProperty(h, kQTPropertyClass_SoundDescription, kQTSoundDescriptionPropertyID_MagicCookie, sizeof(back), back, &used);
    printf(", %d ", err);
    hex(back, used);
    DisposeHandle((Handle)h);
}

int main(void)
{
    static const UInt8 lossless[] = {0,0,16,0, 0,16,40,10, 14,2,0,255, 0,0,32,4, 0,10,196,32, 0,0,172,68};
    static const UInt8 lossless_atoms[] = {0,0,0,12,'f','r','m','a','a','l','a','c',0,0,0,36,'a','l','a','c',0,0,0,0, 0,0,16,0, 0,16,40,10, 14,2,0,255, 0,0,32,4, 0,10,196,32, 0,0,172,68, 0,0,0,8,0,0,0,0};
    EnterMovies();
    ask('QDM2', "with atoms", second_wave, sizeof(second_wave));
    ask('QDMC', "with atoms", first_wave, sizeof(first_wave));
    ask('QDM2', "with text", "abcd1234", 8);
    ask('alac', "with settings", lossless, sizeof(lossless));
    ask('alac', "with atoms", lossless_atoms, sizeof(lossless_atoms));
    ask('aac ', "with text", "abcd1234", 8);
    ask('aach', "with text", "abcd1234", 8);
    ask('samr', "with text", "abcd1234", 8);
    ask('abcd', "with text", "abcd1234", 8);
    ask_without("24-bit little-endian", 'lpcm', 24, kAudioFormatFlagIsSignedInteger, kQTSoundDescriptionKind_Movie_LowestPossibleVersion);
    ask_without("24-bit big-endian", 'lpcm', 24, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsBigEndian, kQTSoundDescriptionKind_Movie_LowestPossibleVersion);
    ask_without("little-endian floats", 'lpcm', 32, kAudioFormatFlagIsFloat, kQTSoundDescriptionKind_Movie_LowestPossibleVersion);
    ask_without("little-endian floats, version 2", 'lpcm', 32, kAudioFormatFlagIsFloat, kQTSoundDescriptionKind_Movie_Version2);
    ask_without("IMA 4:1", 'ima4', 0, 0, kQTSoundDescriptionKind_Movie_LowestPossibleVersion);
    ask_without("IMA 4:1, version 2", 'ima4', 0, 0, kQTSoundDescriptionKind_Movie_Version2);
    ask_without("AAC", 'aac ', 0, 0, kQTSoundDescriptionKind_Movie_LowestPossibleVersion);
    ask_without("AAC, version 2", 'aac ', 0, 0, kQTSoundDescriptionKind_Movie_Version2);
    ask_without("Apple Lossless", 'alac', 0, 0, kQTSoundDescriptionKind_Movie_LowestPossibleVersion);
    return 0;
}
