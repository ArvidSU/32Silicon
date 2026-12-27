/* The names of voices are Mac Roman in a VoiceDescription (SpeechSynthesis.h: Str63): none is UTF-8 read as Mac Roman, and a
 * name too long for the buffer given leaves the rest of it alone. */
#include <stdio.h>
#include <string.h>

struct voice { unsigned creator, id; };
struct description { int length; struct voice voice; int version; unsigned char name[64], comment[256]; short rest[5]; int reserved[4]; } __attribute__((packed));
extern short CountVoices(short *count);
extern short GetIndVoice(short index, struct voice *voice);
extern short GetVoiceDescription(const struct voice *voice, struct description *info, long length);

/* A UTF-8 lead byte followed by a continuation byte. */
static int utf8(const unsigned char *s)
{
    for (int k = 1; k < s[0]; ++k)
        if (s[k] >= 0xC2 && s[k] <= 0xF4 && (s[k + 1] & 0xC0) == 0x80) return 1;
    return 0;
}

int main(void)
{
    short count = 0;
    int described = 0, wrong = 0, spilled = 0;
    CountVoices(&count);
    for (short k = 1; k <= count; ++k) {
        struct voice voice;
        struct description d;
        memset(&d, 0, sizeof(d));
        if (GetIndVoice(k, &voice) || GetVoiceDescription(&voice, &d, sizeof(d))) continue;
        described += d.name[0] > 0;
        wrong += utf8(d.name) || utf8(d.comment);
        memset(&d, 0x55, sizeof(d));
        GetVoiceDescription(&voice, &d, 16);
        spilled += d.name[0] != 0x55 || d.comment[0] != 0x55;
    }
    printf("size %d, all described %d, in UTF-8 %d, past the end %d\n", (int)sizeof(struct description), described == count, wrong, spilled);
    return 0;
}
