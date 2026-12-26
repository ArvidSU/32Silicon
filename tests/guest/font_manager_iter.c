// sdk: 10.6
/* Font Manager phase 2: the system and application fonts, iterators, font data, FMSwapFont and the rest.
   docs/specs/text-drawing.md, "Phase 2". Expected output written from the documentation, not from a run:
   - Inside Macintosh: Text (1993), ch. 4 "Font Manager": GetSysFont/GetAppFont return the family ID that is
     mapped to 0 / 1, GetDefFontSize returns 12 while SysFontSize is 0 (its value at startup), RealFont (an
     outline font is available in any size, but FALSE below the 'head' table's smallest readable size, "The
     Font Header Table"), FMSwapFont (one record reused for every call, output metrics without algorithmic
     styles, extra = pixels added by styles), the sfnt font directory ("The Font Directory": version,
     number of tables, entries sorted by tag, checksum = sum of the table's longs, Listing 4-2), the 'head'
     version $00010000, SetPreserveGlyph (default: glyphs are scaled, so GetPreserveGlyph is FALSE).
   - Managing Fonts: QuickDraw (developer.apple.com archive), "Enumerating Font Families and Fonts":
     iterate until FMGetNextFontFamily stops returning noErr, kFMIterationCompleted at the end, filters
     (kFMCurrentFilterFormat, callback and generation selectors), a font family instance size of 0 is an
     outline font, every font belongs to a family on Mac OS X; "Storing a Font Name in a Document".
   - TN2024 "The Mac OS X Font Manager": FMSwapFont's fontHandle is NULL; FMGetFontContainer gives the
     file holding the font; fonts are activated with FMActivateFonts.
   - Apple TrueType Reference Manual, 'head' table: 54 bytes, magic number 0x5F0F3CF5 at offset 12;
     table directory searchRange/entrySelector/rangeShift.
   - Fonts.h: FMFontGetCGFontRefFromFontFamilyInstance (kFMInvalidFontErr when nothing matches),
     FetchFontInfo, FMGetATSFontFamilyRefFromFontFamily, FMGetFontFamilyFromATSFontFamilyRef;
     QuickdrawAPI.h: the LM accessors; MacErrors.h: the kFM error codes.
   Iteration order, the synthesized directory offsets and the error codes for activation are Phase 2
   decisions. Diagnostics go to stderr. */
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wfour-char-constants"

enum { MAX_FAMILIES = 4096, UNKNOWN = 30000 };

static FMFontFamily families[MAX_FAMILIES];
static unsigned char seen[65536];
static void *expected_refcon;
static int refcon_ok = 1;

static void pstr(Str255 out, const char *s)
{
    size_t n = strlen(s);
    out[0] = (unsigned char)n;
    memcpy(out + 1, s, n);
}

static int pequal(const unsigned char *a, const unsigned char *b) { return a[0] == b[0] && !memcmp(a + 1, b + 1, a[0]); }
static unsigned be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }
static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3]; }

static unsigned long checksum(const unsigned char *table, unsigned long length)
{
    unsigned long sum = 0;
    for (unsigned long i = 0; i < length; i += 4) {
        unsigned char word[4] = {0, 0, 0, 0};
        memcpy(word, table + i, length - i < 4 ? length - i : 4);
        sum = (sum + be32(word)) & 0xFFFFFFFFul;
    }
    return sum;
}

static OSStatus family_filter(FMFontFamily family, void *refcon)
{
    if (refcon != expected_refcon) refcon_ok = 0;
    return family == *(FMFontFamily *)refcon ? noErr : 1;
}

static OSStatus font_filter(FMFont font, void *refcon)
{
    if (refcon != expected_refcon) refcon_ok = 0;
    FMFontFamily family = 0;
    FMFontStyle style = 0;
    if (FMGetFontFamilyInstanceFromFont(font, &family, &style) != noErr) return 1;
    return family == *(FMFontFamily *)refcon ? noErr : 1;
}

static int count_instances(FMFontFamily family)
{
    FMFontFamilyInstanceIterator it;
    memset(&it, 0, sizeof it);
    if (FMCreateFontFamilyInstanceIterator(family, &it) != noErr) return -1;
    int count = 0;
    FMFont font;
    while (count < 10000 && FMGetNextFontFamilyInstance(&it, &font, NULL, NULL) == noErr) ++count;
    FMDisposeFontFamilyInstanceIterator(&it);
    return count;
}

static int count_fonts(const FMFilter *filter, void *refcon)
{
    FMFontIterator it;
    memset(&it, 0, sizeof it);
    if (FMCreateFontIterator(filter, refcon, kFMDefaultOptions, &it) != noErr) return -1;
    int count = 0;
    FMFont font;
    while (count < 100000 && FMGetNextFont(&it, &font) == noErr) ++count;
    FMDisposeFontIterator(&it);
    return count;
}

static int count_families(const FMFilter *filter, void *refcon, FMFontFamily *only)
{
    FMFontFamilyIterator it;
    memset(&it, 0, sizeof it);
    if (FMCreateFontFamilyIterator(filter, refcon, kFMDefaultOptions, &it) != noErr) return -1;
    int count = 0;
    FMFontFamily family;
    while (count < MAX_FAMILIES && FMGetNextFontFamily(&it, &family) == noErr) {
        if (only) *only = family;
        ++count;
    }
    FMDisposeFontFamilyIterator(&it);
    return count;
}

static int font_file(const FSSpec *spec)
{
    static const char *const kinds[] = {".ttf", ".ttc", ".otf", ".otc", ".dfont"};
    int n = spec->name[0];
    for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; ++k) {
        int m = (int)strlen(kinds[k]);
        if (n > m && !strncasecmp((const char *)spec->name + 1 + n - m, kinds[k], (size_t)m)) return 1;
    }
    return 0;
}

int main(void)
{
    Rect bounds;
    SetRect(&bounds, 0, 0, 64, 16);
    GWorldPtr world = NULL;
    if (NewGWorld(&world, 32, &bounds, NULL, NULL, 0) != noErr || !world) {
        printf("no gworld\n");
        return 0;
    }
    SetGWorld(world, NULL);
    Str255 name, n0, n1, sys_name, app_name, hello;
    short geneva = 0;
    pstr(name, "Geneva");
    GetFNum(name, &geneva);
    pstr(hello, "Hello");

    short sys = GetSysFont(), app = GetAppFont();
    GetFontName(0, n0);
    GetFontName(1, n1);
    GetFontName(sys, sys_name);
    GetFontName(app, app_name);
    printf("system font named like 0 %d, found by that name %d; application font named like 1 %d, found by that "
           "name %d\n",
           n0[0] > 0 && pequal(sys_name, n0), FMGetFontFamilyFromName(n0) == sys, n1[0] > 0 && pequal(app_name, n1),
           FMGetFontFamilyFromName(n1) == app);
    TextSize(12);
    TextFont(0);
    short w0 = StringWidth(hello);
    TextFont(sys);
    short ws = StringWidth(hello);
    printf("default size %d, the system font's ID measures like 0 %d\n", GetDefFontSize(), w0 == ws);

    FMFont font = 0;
    FMGetFontFromFontFamilyInstance(geneva, 0, &font, NULL);
    unsigned char head[64];
    memset(head, 0, sizeof head);
    ByteCount got = 0, head_size = 0;
    OSStatus head_err = FMGetFontTable(font, 'head', 0, 54, head, &got);
    OSStatus size_err = FMGetFontTable(font, 'head', 0, 0, NULL, &head_size);
    ByteCount partial = 0;
    unsigned char magic[4] = {0, 0, 0, 0};
    FMGetFontTable(font, 'head', 12, 4, magic, &partial);
    ByteCount missing_size = 77;
    OSStatus missing = FMGetFontTable(font, 'zzzz', 0, 0, NULL, &missing_size);
    printf("head table %d, read %lu, size %d %lu, version %d, magic %d %lu, missing table %d\n", (int)head_err,
           (unsigned long)got, (int)size_err, (unsigned long)head_size, be32(head) == 0x00010000ul,
           be32(magic) == 0x5F0F3CF5ul, (unsigned long)partial, (int)missing);
    unsigned lowest = be16(head + 46);
    printf("real font: geneva 12 %d, system 12 %d, unknown %d, size 0 %d, negative %d, 1000 %d, smallest readable "
           "size respected %d\n",
           RealFont(geneva, 12), RealFont(0, 12), RealFont(UNKNOWN, 12), RealFont(geneva, 0), RealFont(geneva, -1),
           RealFont(geneva, 1000),
           lowest > 0 && RealFont(geneva, (short)lowest) && (lowest <= 1 || !RealFont(geneva, (short)(lowest - 1))));

    FourCharCode format = 0;
    OSStatus format_err = FMGetFontFormat(font, &format);
    ByteCount dir_size = 0;
    OSStatus dir_err = FMGetFontTableDirectory(font, 0, NULL, &dir_size);
    unsigned char *dir = calloc(1, dir_size > 12 && dir_size < 65536 ? dir_size : 16);
    ByteCount dir_got = 0;
    if (dir_size > 12 && dir_size < 65536) FMGetFontTableDirectory(font, dir_size, dir, &dir_got);
    unsigned tables = be16(dir + 4);
    unsigned power = 1, log2 = 0;
    while (power * 2 <= tables) {
        power *= 2;
        ++log2;
    }
    int header_ok = tables > 0 && dir_size == 12 + 16ul * tables && dir_got == dir_size &&
                    be16(dir + 6) == power * 16 && be16(dir + 8) == log2 && be16(dir + 10) == tables * 16 - power * 16;
    int sorted = 1, chained = tables > 0 && be32(dir + 12 + 8) == 12 + 16ul * tables, head_entry = 0, hhea_sum = 0;
    for (unsigned i = 0; i < tables && header_ok; ++i) {
        const unsigned char *e = dir + 12 + 16 * i;
        if (i > 0 && be32(e - 16) >= be32(e)) sorted = 0;
        if (i > 0 && be32(e + 8) != be32(e - 8) + ((be32(e - 4) + 3) & ~3ul)) chained = 0;
        if (be32(e) == 'head' && be32(e + 12) == 54) head_entry = 1;
        if (be32(e) == 'hhea') {
            unsigned long length = be32(e + 12);
            unsigned char *table = calloc(1, length + 4);
            ByteCount read = 0;
            if (FMGetFontTable(font, 'hhea', 0, length, table, &read) == noErr && read == length)
                hhea_sum = checksum(table, length) == be32(e + 4);
            free(table);
        }
    }
    int version_ok = format == 'OTTO' ? be32(dir) == 'OTTO' : be32(dir) == 0x00010000ul;
    printf("format %d known %d; directory %d, header %d, version %d, sorted %d, offsets %d, head entry %d, hhea "
           "checksum %d\n",
           (int)format_err, format == 'true' || format == 'OTTO' || format == 'typ1', (int)dir_err, header_ok,
           version_ok, sorted, chained, head_entry, hhea_sum);
    free(dir);

    FMFontFamilyIterator it;
    memset(&it, 0, sizeof it);
    OSStatus create = FMCreateFontFamilyIterator(NULL, NULL, kFMDefaultOptions, &it);
    int count = 0, distinct = 1, names = 1, zero_or_one = 0, has_geneva = 0, has_sys = 0;
    FMFontFamily family = 0;
    OSStatus status;
    while ((status = FMGetNextFontFamily(&it, &family)) == noErr && count < MAX_FAMILIES) {
        if (seen[(unsigned short)family]++) distinct = 0;
        Str255 family_name;
        family_name[0] = 0;
        if (FMGetFontFamilyName(family, family_name) != noErr || !family_name[0] ||
            FMGetFontFamilyFromName(family_name) != family) {
            names = 0;
            fprintf(stderr, "family %d does not round-trip: %.*s\n", family, family_name[0], family_name + 1);
        }
        if (family == 0 || family == 1) zero_or_one = 1;
        if (family == geneva) has_geneva = 1;
        if (family == sys) has_sys = 1;
        families[count++] = family;
    }
    FMFontFamily after = 123;
    OSStatus again = FMGetNextFontFamily(&it, &after);
    printf("families: create %d, more than ten %d, each once %d, names round trip %d, none is 0 or 1 %d, geneva %d, "
           "system %d, end %d, again %d %d\n",
           (int)create, count > 10, distinct, names, !zero_or_one, has_geneva, has_sys, (int)status, (int)again,
           after == kInvalidFontFamily);
    OSStatus reset = FMResetFontFamilyIterator(NULL, NULL, kFMDefaultOptions, &it);
    int recount = 0;
    while (recount <= MAX_FAMILIES && FMGetNextFontFamily(&it, &family) == noErr) ++recount;
    OSStatus disposed = FMDisposeFontFamilyIterator(&it);
    OSStatus used = FMGetNextFontFamily(&it, &family);
    FMFontFamilyIterator blank;
    memset(&blank, 0, sizeof blank);
    OSStatus never = FMGetNextFontFamily(&blank, &family);
    printf("reset %d same count %d, dispose %d, after dispose %d, never created %d\n", (int)reset, recount == count,
           (int)disposed, (int)used, (int)never);

    FMFontFamilyInstanceIterator instances;
    memset(&instances, 0, sizeof instances);
    OSStatus inst_create = FMCreateFontFamilyInstanceIterator(geneva, &instances);
    int inst_count = 0, back = 1, outline = 1, first_plain = -1;
    FMFont inst_font = 0;
    FMFontStyle inst_style = -1;
    FMFontSize inst_size = -1;
    while ((status = FMGetNextFontFamilyInstance(&instances, &inst_font, &inst_style, &inst_size)) == noErr &&
           inst_count < 1000) {
        FMFontFamily f = 0;
        FMFontStyle st = -1;
        if (FMGetFontFamilyInstanceFromFont(inst_font, &f, &st) != noErr || f != geneva || st != inst_style) back = 0;
        if (inst_size != 0) outline = 0;
        if (first_plain < 0 && inst_style == 0) first_plain = inst_font == font;
        ++inst_count;
    }
    FMResetFontFamilyInstanceIterator(geneva, &instances);
    OSStatus no_outputs = FMGetNextFontFamilyInstance(&instances, &inst_font, NULL, NULL);
    FMDisposeFontFamilyInstanceIterator(&instances);
    FMFontFamilyInstanceIterator bad;
    memset(&bad, 0, sizeof bad);
    printf("geneva instances: create %d, some %d, each back to geneva %d, size 0 %d, first plain is the chosen face "
           "%d, end %d, without style and size %d, unknown family %d\n",
           (int)inst_create, inst_count > 0, back, outline, first_plain == 1, (int)status, (int)no_outputs,
           (int)FMCreateFontFamilyInstanceIterator(UNKNOWN, &bad));

    int instance_total = 0;
    for (int i = 0; i < count; ++i) {
        int k = count_instances(families[i]);
        if (k > 0) instance_total += k;
    }
    FMFontIterator fonts;
    memset(&fonts, 0, sizeof fonts);
    OSStatus font_create = FMCreateFontIterator(NULL, NULL, kFMLocalIterationScope, &fonts);
    int font_count = 0, valid = 1;
    FMFont each = 0;
    while ((status = FMGetNextFont(&fonts, &each)) == noErr && font_count < 100000) {
        FMFontFamily f;
        FMFontStyle st;
        if (FMGetFontFamilyInstanceFromFont(each, &f, &st) != noErr) valid = 0;
        ++font_count;
    }
    FMDisposeFontIterator(&fonts);
    printf("fonts: create %d, as many as the families' instances %d, each in a family %d, end %d\n", (int)font_create,
           font_count > 0 && font_count == instance_total, valid, (int)status);

    FMFilter filter;
    memset(&filter, 0, sizeof filter);
    filter.format = kFMCurrentFilterFormat;
    filter.selector = kFMFontTechnologyFilterSelector;
    int by_technology = 0;
    const FourCharCode technologies[3] = {'true', 'OTTO', 'typ1'};
    for (int k = 0; k < 3; ++k) {
        filter.filter.fontTechnologyFilter = technologies[k];
        int c = count_fonts(&filter, NULL);
        if (c > 0) by_technology += c;
    }
    FMFontFamily target = geneva, only = 0;
    expected_refcon = &target;
    filter.selector = kFMFontFamilyCallbackFilterSelector;
    filter.filter.fontFamilyCallbackFilter = NewFMFontFamilyCallbackFilterUPP(family_filter);
    int family_callback = count_families(&filter, &target, &only);
    filter.selector = kFMFontCallbackFilterSelector;
    filter.filter.fontCallbackFilter = NewFMFontCallbackFilterUPP(font_filter);
    int font_callback = count_fonts(&filter, &target);
    FMFontFamilyIterator mismatch;
    memset(&mismatch, 0, sizeof mismatch);
    OSStatus wrong_kind = FMCreateFontFamilyIterator(&filter, &target, kFMDefaultOptions, &mismatch);
    filter.format = 1;
    OSStatus wrong_format = FMCreateFontFamilyIterator(&filter, &target, kFMDefaultOptions, &mismatch);
    printf("filters: technologies cover every font %d, family callback %d %d, font callback is geneva's instances "
           "%d, refcon %d, font callback on families %d, format 1 %d\n",
           by_technology == font_count && font_count > 0, family_callback, only == geneva,
           font_callback == inst_count && inst_count > 0, refcon_ok, (int)wrong_kind, (int)wrong_format);

    FMGeneration generation = FMGetGeneration(), font_generation = 0, family_generation = 0, dummy = 0;
    OSStatus fg = FMGetFontGeneration(font, &font_generation);
    OSStatus ffg = FMGetFontFamilyGeneration(geneva, &family_generation);
    memset(&filter, 0, sizeof filter);
    filter.format = kFMCurrentFilterFormat;
    filter.selector = kFMGenerationFilterSelector;
    filter.filter.generationFilter = family_generation;
    FMFontFamilyIterator gen_it;
    memset(&gen_it, 0, sizeof gen_it);
    int gen_has_geneva = 0, gen_count = 0;
    if (FMCreateFontFamilyIterator(&filter, NULL, kFMDefaultOptions, &gen_it) == noErr) {
        while (gen_count < MAX_FAMILIES && FMGetNextFontFamily(&gen_it, &family) == noErr) {
            if (family == geneva) gen_has_geneva = 1;
            ++gen_count;
        }
        FMDisposeFontFamilyIterator(&gen_it);
    }
    printf("generation valid %d, font %d %d, family %d %d, generation filter finds geneva %d, invalid font %d, "
           "unknown family %d\n",
           generation != kInvalidGeneration, (int)fg, font_generation != 0 && font_generation <= generation, (int)ffg,
           family_generation != 0 && family_generation <= generation, gen_has_geneva,
           (int)FMGetFontGeneration(kInvalidFont, &dummy), (int)FMGetFontFamilyGeneration(UNKNOWN, &dummy));

    TextEncoding encoding = 0x7777;
    OSStatus enc = FMGetFontFamilyTextEncoding(geneva, &encoding);
    printf("text encoding %d mac roman %d, unknown family %d\n", (int)enc, encoding == kTextEncodingMacRoman,
           (int)FMGetFontFamilyTextEncoding(UNKNOWN, &encoding));

    ATSFontFamilyRef ats = FMGetATSFontFamilyRefFromFontFamily(geneva);
    printf("ats family ref %d, back %d, ID 0 maps like the system family %d, unknown %d, unspecified ref %d\n", ats != 0,
           FMGetFontFamilyFromATSFontFamilyRef(ats) == geneva,
           FMGetATSFontFamilyRefFromFontFamily(0) == FMGetATSFontFamilyRefFromFontFamily(sys) &&
               FMGetATSFontFamilyRefFromFontFamily(sys) != 0,
           FMGetATSFontFamilyRefFromFontFamily(UNKNOWN) == kATSFontFamilyRefUnspecified,
           FMGetFontFamilyFromATSFontFamilyRef(kATSFontFamilyRefUnspecified) == kInvalidFontFamily);

    CGFontRef cg = NULL, cg_none = (CGFontRef)1;
    FMFontStyle cg_style = -1, none_style = -1;
    OSStatus cg_err = FMFontGetCGFontRefFromFontFamilyInstance(geneva, 0, &cg, &cg_style);
    OSStatus cg_bad = FMFontGetCGFontRefFromFontFamilyInstance(UNKNOWN, 0, &cg_none, &none_style);
    printf("cg font %d, a CGFont %d, style %d, unknown family %d\n", (int)cg_err,
           cg && CFGetTypeID(cg) == CGFontGetTypeID(), cg_style, (int)cg_bad);

    FSSpec container, from_instance, unused;
    memset(&container, 0, sizeof container);
    memset(&from_instance, 0x55, sizeof from_instance);
    OSStatus ce = FMGetFontContainer(font, &container);
    OSStatus ce2 = FMGetFontContainerFromFontFamilyInstance(geneva, 0, 12, &from_instance);
    printf("container %d, a font file %d, from the instance %d same %d, invalid font %d, unknown family %d\n", (int)ce,
           font_file(&container), (int)ce2,
           container.vRefNum == from_instance.vRefNum && container.parID == from_instance.parID &&
               pequal(container.name, from_instance.name),
           (int)FMGetFontContainer(kInvalidFont, &unused),
           (int)FMGetFontContainerFromFontFamilyInstance(UNKNOWN, 0, 12, &unused));

    FSRef ref;
    FSSpec plist;
    memset(&plist, 0, sizeof plist);
    OSStatus pe = FSPathMakeRef((const UInt8 *)"/System/Library/CoreServices/SystemVersion.plist", &ref, NULL);
    if (!pe) pe = FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &plist, NULL);
    FMGeneration before = FMGetGeneration();
    OSStatus act_null = FMActivateFonts(NULL, NULL, NULL, kFMDefaultOptions);
    OSStatus act_plist = pe ? 999 : FMActivateFonts(&plist, NULL, NULL, kFMLocalActivationContext);
    OSStatus act_again = ce ? 999 : FMActivateFonts(&container, NULL, NULL, kFMLocalActivationContext);
    FMGeneration after_gen = FMGetGeneration();
    OSStatus deact = ce ? 999 : FMDeactivateFonts(&container, NULL, NULL, kFMDefaultOptions);
    OSStatus deact_plist = pe ? 999 : FMDeactivateFonts(&plist, NULL, NULL, kFMDefaultOptions);
    printf("activate: no container %d, not a font %d, already available %d, generation kept %d; deactivate a font "
           "this process did not activate %d, not a font %d\n",
           (int)act_null, (int)act_plist, (int)act_again, after_gen == before, (int)deact, (int)deact_plist);

    FMInput in;
    memset(&in, 0, sizeof in);
    in.family = geneva;
    in.size = 12;
    in.face = 0;
    in.needBits = true;
    in.numer.h = in.numer.v = 1;
    in.denom = in.numer;
    TextFont(geneva);
    TextSize(12);
    TextFace(0);
    FontInfo info;
    GetFontInfo(&info);
    FMOutPtr out = FMSwapFont(&in);
    if (out) {
        printf("swap font: record 1, error %d, no handle %d, metrics %d, style %d, extra %d, scale kept %d\n",
               out->errNum, out->fontHandle == NULL,
               out->ascent == info.ascent && out->descent == info.descent && out->widMax == info.widMax &&
                   out->leading == info.leading,
               out->curStyle, out->extra,
               out->numer.h == 1 && out->numer.v == 1 && out->denom.h == 1 && out->denom.v == 1);
        in.face = extend;
        FMOutPtr wide = FMSwapFont(&in);
        int extra_wide = wide ? wide->extra : -99;
        in.face = condense;
        FMOutPtr narrow = FMSwapFont(&in);
        int extra_narrow = narrow ? narrow->extra : -99;
        FMFont bold_font = 0;
        FMFontStyle intrinsic = -1;
        FMGetFontFromFontFamilyInstance(geneva, bold, &bold_font, &intrinsic);
        in.face = bold;
        in.size = 0;
        FMOutPtr heavy = FMSwapFont(&in);
        printf("swap font: one record %d, extend %d, condense %d, bold style is the face's own %d\n",
               wide == out && narrow == out && heavy == out, extra_wide, extra_narrow, heavy && heavy->curStyle == intrinsic);
    } else {
        printf("swap font: record 0\n");
    }
    FontInfo fetched, unknown_info;
    memset(&fetched, 0x55, sizeof fetched);
    OSErr fetch = FetchFontInfo(geneva, 12, 0, &fetched);
    printf("fetch font info %d, same as GetFontInfo %d, unknown family %d\n", (int)fetch,
           !memcmp(&fetched, &info, sizeof info), (int)FetchFontInfo(UNKNOWN, 12, 0, &unknown_info));

    printf("preserve glyph %d", GetPreserveGlyph());
    SetPreserveGlyph(true);
    printf(" %d\n", GetPreserveGlyph());
    SetPreserveGlyph(false);
    SetFScaleDisable(true);
    SetFScaleDisable(false);

    Handle h = NewHandle(4);
    printf("low memory: last FOND %d", LMGetLastFOND() == NULL);
    LMSetLastFOND(h);
    printf(" %d, width list %d", LMGetLastFOND() == h, LMGetWidthListHand() == NULL);
    LMSetLastFOND(NULL);
    LMSetWidthListHand(h);
    printf(" %d", LMGetWidthListHand() == h);
    LMSetWidthListHand(NULL);
    TextFont(geneva);
    TextSize(12);
    TextFace(0);
    SpaceExtra(0x20000);
    FMetricRec metrics;
    memset(&metrics, 0, sizeof metrics);
    FontMetrics(&metrics);
    WidthTable *table = metrics.wTabHandle ? *(WidthTable **)metrics.wTabHandle : NULL;
    int same = table != NULL;
    for (int k = 33; same && k < 127; ++k) same = table->tabData[k] == CharWidth(k) << 16;
    printf(", width table %d, the handle in low memory %d, its pointer %d, widths are CharWidth's %d", table != NULL,
           LMGetWidthTabHandle() == (Handle)metrics.wTabHandle, LMGetWidthPtr() == (Ptr)table, same);
    if (table)
        printf(", space with extra %d %x, family %d size %d face %d, factors %d %d, table size %d",
               table->tabData[' '] == CharWidth(' ') << 16, (unsigned)table->sExtra, table->fID, table->fSize, table->face,
               table->vFactor, table->hFactor, table->tabSize);
    SpaceExtra(0);
    LMSetLastSPExtra(0x12345);
    printf(", last space extra %d\n", LMGetLastSPExtra() == 0x12345);
    DisposeHandle(h);
    return 0;
}
