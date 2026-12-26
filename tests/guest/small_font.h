// A TrueType font made in memory, so that measured and drawn text is the same on every system: 1000 units per em,
// ascent 800, descent 200, line gap 100. Every letter is a box from 50 to its advance less 50; capitals are 700 high and
// advance 400 + 20 for each letter after A, small letters are 500 high and advance 300 + 10 for each, those from q to y start
// at -200. A space advances 250, and the pair AV is kerned by -100.
#include <CoreFoundation/CoreFoundation.h>
#include <string.h>

enum { SMALL_GLYPHS = 56, SMALL_NOTDEF = 0, SMALL_SPACE = 1, SMALL_CAPITAL = 2, SMALL_LETTER = 28, SMALL_PERIOD = 54, SMALL_HYPHEN = 55 };

static void sf16(CFMutableDataRef d, int v)
{
    UInt8 b[2] = {(UInt8)(v >> 8), (UInt8)v};
    CFDataAppendBytes(d, b, 2);
}
static void sf32(CFMutableDataRef d, UInt32 v) { sf16(d, (int)(v >> 16)), sf16(d, (int)(v & 0xffff)); }
static int sf_advance(int g)
{
    if (g == SMALL_NOTDEF) return 500;
    if (g == SMALL_SPACE) return 250;
    if (g < SMALL_LETTER) return 400 + 20 * (g - SMALL_CAPITAL);
    return g < SMALL_PERIOD ? 300 + 10 * (g - SMALL_LETTER) : 250;
}
static int sf_top(int g) { return g == SMALL_SPACE ? 0 : g < SMALL_LETTER ? 700 : g < SMALL_PERIOD ? 500 : g == SMALL_PERIOD ? 100 : 300; }
static int sf_bottom(int g) { return g >= SMALL_LETTER + 16 && g < SMALL_LETTER + 25 ? -200 : g == SMALL_HYPHEN ? 200 : 0; }

static CFMutableDataRef sf_table(UInt32 tag, const char *family)
{
    CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
    switch (tag) {
    case 'OS/2': {
        sf16(d, 2), sf16(d, 420), sf16(d, 400), sf16(d, 5), sf16(d, 0);
        static const short more[] = {650, 600, 0, 75, 650, 600, 0, 350, 50, 250, 0};
        for (int k = 0; k < 11; ++k) sf16(d, more[k]);
        for (int k = 0; k < 10; ++k) CFDataAppendBytes(d, (const UInt8 *)"\2\0\5\3\0\0\0\0\0\0" + k, 1);
        sf32(d, 1), sf32(d, 0), sf32(d, 0), sf32(d, 0);
        CFDataAppendBytes(d, (const UInt8 *)"TEST", 4);
        sf16(d, 0x40), sf16(d, 32), sf16(d, 122);
        sf16(d, 800), sf16(d, -200), sf16(d, 100), sf16(d, 800), sf16(d, 200);
        sf32(d, 1), sf32(d, 0), sf16(d, 500), sf16(d, 700), sf16(d, 0), sf16(d, 32), sf16(d, 2);
        break;
    }
    case 'cmap': {
        static const int first[] = {10, 32, 45, 46, 65, 97, 0xffff}, last[] = {13, 32, 45, 46, 90, 122, 0xffff}, glyph[] = {SMALL_SPACE, SMALL_SPACE, SMALL_HYPHEN, SMALL_PERIOD, SMALL_CAPITAL, SMALL_LETTER, 0};
        sf16(d, 0), sf16(d, 2), sf16(d, 1), sf16(d, 0), sf32(d, 20), sf16(d, 3), sf16(d, 1), sf32(d, 20 + 262);
        sf16(d, 0), sf16(d, 262), sf16(d, 0);
        for (int c = 0; c < 256; ++c) {
            UInt8 g = 0;
            for (int k = 0; k < 6; ++k)
                if (c >= first[k] && c <= last[k]) g = (UInt8)(k ? glyph[k] + c - first[k] : SMALL_SPACE);
            CFDataAppendBytes(d, &g, 1);
        }
        sf16(d, 4), sf16(d, 16 + 8 * 7), sf16(d, 0), sf16(d, 14), sf16(d, 8), sf16(d, 2), sf16(d, 6);
        for (int k = 0; k < 7; ++k) sf16(d, k ? last[k] : first[k]);
        sf16(d, 0);
        for (int k = 0; k < 7; ++k) sf16(d, first[k]);
        for (int k = 0; k < 7; ++k) sf16(d, k == 6 ? 1 : glyph[k] - first[k]);
        for (int k = 0; k < 7; ++k) sf16(d, 0);
        break;
    }
    case 'glyf':
        for (int g = 0; g < SMALL_GLYPHS; ++g) {
            if (g == SMALL_SPACE) continue;
            int left = 50, right = sf_advance(g) - 50, top = sf_top(g), bottom = sf_bottom(g);
            sf16(d, 1), sf16(d, left), sf16(d, bottom), sf16(d, right), sf16(d, top), sf16(d, 3), sf16(d, 0);
            CFDataAppendBytes(d, (const UInt8 *)"\1\1\1\1", 4);
            sf16(d, left), sf16(d, 0), sf16(d, right - left), sf16(d, 0);
            sf16(d, bottom), sf16(d, top - bottom), sf16(d, 0), sf16(d, bottom - top);
            sf16(d, 0);
        }
        break;
    case 'loca':
        for (int g = 0, at = 0; g <= SMALL_GLYPHS; ++g) {
            sf32(d, (UInt32)at);
            if (g != SMALL_SPACE) at += 36;
        }
        break;
    case 'head':
        sf32(d, 0x10000), sf32(d, 0x10000), sf32(d, 0), sf32(d, 0x5f0f3cf5), sf16(d, 3), sf16(d, 1000);
        sf32(d, 0), sf32(d, 0xc0000000), sf32(d, 0), sf32(d, 0xc0000000);
        sf16(d, 50), sf16(d, -200), sf16(d, 850), sf16(d, 700), sf16(d, 0), sf16(d, 8), sf16(d, 2), sf16(d, 1), sf16(d, 0);
        break;
    case 'hhea':
        sf32(d, 0x10000), sf16(d, 800), sf16(d, -200), sf16(d, 100), sf16(d, 900), sf16(d, 50), sf16(d, 50), sf16(d, 850), sf16(d, 1), sf16(d, 0), sf16(d, 0);
        for (int k = 0; k < 5; ++k) sf16(d, 0);
        sf16(d, SMALL_GLYPHS);
        break;
    case 'hmtx':
        for (int g = 0; g < SMALL_GLYPHS; ++g) sf16(d, sf_advance(g)), sf16(d, g == SMALL_SPACE ? 0 : 50);
        break;
    case 'kern':
        sf16(d, 0), sf16(d, 1), sf16(d, 0), sf16(d, 20), sf16(d, 1), sf16(d, 1), sf16(d, 6), sf16(d, 0), sf16(d, 0);
        sf16(d, SMALL_CAPITAL), sf16(d, SMALL_CAPITAL + 21), sf16(d, -100);
        break;
    case 'maxp':
        sf32(d, 0x10000), sf16(d, SMALL_GLYPHS), sf16(d, 4), sf16(d, 1), sf16(d, 0), sf16(d, 0), sf16(d, 1);
        for (int k = 0; k < 8; ++k) sf16(d, 0);
        break;
    case 'name': {
        char full[64], plain[64];
        strcpy(full, family), strcat(full, " Regular");
        int n = 0;
        for (const char *p = family; *p; ++p)
            if (*p != ' ') plain[n++] = *p;
        plain[n] = 0;
        const char *text[] = {family, "Regular", full, full, "Version 1.0", plain};
        int size = 0;
        sf16(d, 0), sf16(d, 6), sf16(d, 6 + 6 * 12);
        for (int k = 0; k < 6; ++k) {
            sf16(d, 1), sf16(d, 0), sf16(d, 0), sf16(d, k + 1), sf16(d, (int)strlen(text[k])), sf16(d, size);
            size += (int)strlen(text[k]);
        }
        for (int k = 0; k < 6; ++k) CFDataAppendBytes(d, (const UInt8 *)text[k], (CFIndex)strlen(text[k]));
        break;
    }
    case 'post':
        sf32(d, 0x20000), sf32(d, 0), sf16(d, -100), sf16(d, 50), sf32(d, 0), sf32(d, 0), sf32(d, 0), sf32(d, 0), sf32(d, 0), sf16(d, SMALL_GLYPHS);
        for (int g = 0; g < SMALL_GLYPHS; ++g)
            sf16(d, g == SMALL_NOTDEF ? 0 : g == SMALL_SPACE ? 3 : g < SMALL_LETTER ? 36 + g - SMALL_CAPITAL : g < SMALL_PERIOD ? 68 + g - SMALL_LETTER : g == SMALL_PERIOD ? 17 : 16);
        break;
    }
    return d;
}

static CFDataRef small_font(const char *family)
{
    static const UInt32 tags[] = {'OS/2', 'cmap', 'glyf', 'head', 'hhea', 'hmtx', 'kern', 'loca', 'maxp', 'name', 'post'};
    enum { TABLES = 11 };
    CFMutableDataRef tables[TABLES], d = CFDataCreateMutable(NULL, 0);
    sf32(d, 0x10000), sf16(d, TABLES), sf16(d, 128), sf16(d, 3), sf16(d, TABLES * 16 - 128);
    UInt32 at = 12 + 16 * TABLES;
    for (int k = 0; k < TABLES; ++k) {
        tables[k] = sf_table(tags[k], family);
        UInt32 size = (UInt32)CFDataGetLength(tables[k]), total = 0;
        while (CFDataGetLength(tables[k]) & 3) CFDataAppendBytes(tables[k], (const UInt8 *)"", 1);
        for (CFIndex j = 0; j < CFDataGetLength(tables[k]); ++j) total += (UInt32)CFDataGetBytePtr(tables[k])[j] << (24 - 8 * (j & 3));
        sf32(d, tags[k]), sf32(d, total), sf32(d, at), sf32(d, size);
        at += (UInt32)CFDataGetLength(tables[k]);
    }
    for (int k = 0; k < TABLES; ++k) {
        CFDataAppendBytes(d, CFDataGetBytePtr(tables[k]), CFDataGetLength(tables[k]));
        CFRelease(tables[k]);
    }
    return d;
}
