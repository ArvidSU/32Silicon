// sdk: 10.6
// The rest of ATSUI and ATS (ATSUnicode*.h, ATSFont.h). Expected values come from the
// header documentation of the 10.6 SDK (ATSUnicodeObjects.h, ATSUnicodeDrawing.h,
// ATSUnicodeFonts.h, ATSUnicodeGlyphs.h, ATSUnicodeFlattening.h, ATSFont.h and ATSTypes.h),
// the ATSUI Reference, the TrueType Reference Manual for the 'name', 'feat' and 'fvar'
// tables, and docs/bridges/apple-events-ats-carbon.md for the choices the documentation
// leaves open. Every font check is a relation or a documented constant, so the host's
// exact font data does not matter.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <string.h>

static ATSUStyle make_style(ATSUFontID font, Fixed size)
{
    ATSUStyle s = NULL;
    ATSUCreateStyle(&s);
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag};
    ByteCount sizes[] = {sizeof(font), sizeof(size)};
    ATSUAttributeValuePtr values[] = {&font, &size};
    ATSUSetAttributes(s, 2, tags, sizes, values);
    return s;
}

static int quads, lines, curves, closes, moves;

static OSStatus q_new(void *data) { ++quads; return noErr; }
static OSStatus q_line(const Float32Point *a, const Float32Point *b, void *data) { ++lines; return noErr; }
static OSStatus q_curve(const Float32Point *a, const Float32Point *c, const Float32Point *b, void *data) { ++curves; return noErr; }
static OSStatus q_close(void *data) { ++closes; return noErr; }
static OSStatus c_move(const Float32Point *a, void *data) { ++moves; return noErr; }
static OSStatus c_line(const Float32Point *a, void *data) { ++lines; return noErr; }
static OSStatus c_curve(const Float32Point *a, const Float32Point *b, const Float32Point *c, void *data) { ++curves; return noErr; }

static int applied;
static OSStatus count_font(ATSFontRef f, void *refcon) { ++applied; return applied == 3 ? -1 : noErr; }

int main(void)
{
    short geneva = 0;
    GetFNum((const unsigned char *)"\006Geneva", &geneva);
    ATSUFontID font = 0;
    printf("fond to font %d", (int)ATSUFONDtoFontID(geneva, 0, &font));
    short fond = 0;
    Style qd = 9;
    printf(" back %d same %d style %d\n", (int)ATSUFontIDtoFOND(font, &fond, &qd), fond == geneva, qd);
    printf("fond missing %d\n", (int)ATSUFONDtoFontID(12345, 0, &font) == kATSUInvalidFontErr);
    ATSUFONDtoFontID(geneva, 0, &font);

    ATSUStyle a = make_style(font, 12 << 16), b = make_style(font, 12 << 16), e = NULL;
    ATSUStyleComparison cmp = 9;
    ATSUCompareStyles(a, b, &cmp);
    printf("compare equal %d\n", cmp == kATSUStyleEquals);
    Boolean bold = true;
    ATSUAttributeTag bold_tag = kATSUQDBoldfaceTag;
    ByteCount bold_size = 1;
    ATSUAttributeValuePtr bold_value = &bold;
    ATSUSetAttributes(b, 1, &bold_tag, &bold_size, &bold_value);
    ATSUCompareStyles(a, b, &cmp);
    printf("compare contained by %d\n", cmp == kATSUStyleContainedBy);
    ATSUCompareStyles(b, a, &cmp);
    printf("compare contains %d\n", cmp == kATSUStyleContains);
    ATSUAttributeInfo info[8];
    ItemCount count = 0;
    printf("all attributes %d", (int)ATSUGetAllAttributes(b, info, 8, &count));
    printf(" count %d first font %d\n", (int)count, info[0].fTag == kATSUFontTag && info[0].fValueSize == 4);
    ATSUClearAttributes(b, 1, &bold_tag);
    ATSUCompareStyles(a, b, &cmp);
    printf("cleared one equal %d\n", cmp == kATSUStyleEquals);
    ATSUCreateStyle(&e);
    Boolean empty = 9;
    ATSUStyleIsEmpty(e, &empty);
    printf("empty %d", empty);
    ATSUStyleIsEmpty(a, &empty);
    printf(" full %d\n", empty);
    ATSUUnderwriteAttributes(a, e);
    ATSUCompareStyles(a, e, &cmp);
    printf("underwrite equal %d\n", cmp == kATSUStyleEquals);
    Fixed big = 30 << 16;
    ATSUAttributeTag size_tag = kATSUSizeTag;
    ByteCount size_size = 4;
    ATSUAttributeValuePtr size_value = &big;
    ATSUSetAttributes(b, 1, &size_tag, &size_size, &size_value);
    ATSUUnderwriteAttributes(b, e);
    Fixed got = 0;
    ATSUGetAttribute(e, kATSUSizeTag, 4, &got, NULL);
    printf("underwrite keeps %d\n", got == 12 << 16);
    ATSUOverwriteAttributes(b, e);
    ATSUGetAttribute(e, kATSUSizeTag, 4, &got, NULL);
    printf("overwrite replaces %d\n", got == 30 << 16);
    ATSUClearAttributes(e, kATSUClearAll, NULL);
    ATSUStyleIsEmpty(e, &empty);
    printf("clear all empty %d\n", empty);
    ATSUCopyAttributes(a, e);
    ATSUCompareStyles(a, e, &cmp);
    printf("copy equal %d\n", cmp == kATSUStyleEquals);
    ATSUCompareStyles(b, e, &cmp);
    printf("unequal %d\n", cmp == kATSUStyleUnequal);
    printf("refcon %d", (int)ATSUSetStyleRefCon(a, 77));
    URefCon ref = 0;
    ATSUGetStyleRefCon(a, &ref);
    printf(" %d\n", (int)ref);

    ATSUFontFeatureType types[2] = {kLigaturesType, kLetterCaseType};
    ATSUFontFeatureSelector selectors[2] = {kRareLigaturesOnSelector, kSmallCapsSelector};
    printf("features %d", (int)ATSUSetFontFeatures(a, 2, types, selectors));
    ATSUFontFeatureType t = 0;
    ATSUFontFeatureSelector sel = 0;
    ATSUGetFontFeature(a, 1, &t, &sel);
    printf(" second %d %d", t == kLetterCaseType, sel == kSmallCapsSelector);
    printf(" past end %d\n", (int)ATSUGetFontFeature(a, 2, &t, &sel));
    ATSUFontFeatureType all_types[4];
    ATSUFontFeatureSelector all_sel[4];
    ATSUGetAllFontFeatures(a, 4, all_types, all_sel, &count);
    printf("all features %d\n", (int)count);
    ATSUStyle copy = NULL;
    ATSUCreateAndCopyStyle(a, &copy);
    ATSUGetAllFontFeatures(copy, 4, all_types, all_sel, &count);
    ATSUGetStyleRefCon(copy, &ref);
    printf("copy has features %d refcon %d\n", (int)count, (int)ref);
    ATSUCompareStyles(a, copy, &cmp);
    printf("copy compares equal %d\n", cmp == kATSUStyleEquals);
    ATSUClearFontFeatures(copy, 1, types, selectors);
    ATSUGetAllFontFeatures(copy, 4, all_types, all_sel, &count);
    printf("cleared feature %d left %d\n", (int)count, all_types[0] == kLetterCaseType);
    ATSUFontVariationAxis axes[1] = {'wght'};
    ATSUFontVariationValue vals[1] = {0x18000};
    printf("variations %d", (int)ATSUSetVariations(copy, 1, axes, vals));
    ATSUFontVariationValue v = 0;
    printf(" value %d %d", (int)ATSUGetFontVariationValue(copy, 'wght', &v), v == 0x18000);
    printf(" unset %d\n", (int)ATSUGetFontVariationValue(copy, 'wdth', &v));
    ATSUClearFontVariations(copy, kATSUClearAll, NULL);
    ATSUGetAllFontVariations(copy, 1, axes, vals, &count);
    printf("cleared variations %d\n", (int)count);
    ATSUClearStyle(copy);
    ATSUStyleIsEmpty(copy, &empty);
    printf("clear style empty %d\n", empty);

    ItemCount fonts = 0, listed = 0;
    ATSUFontCount(&fonts);
    ATSUFontID ids[4096];
    ATSUGetFontIDs(ids, 4096, &listed);
    int found = 0;
    for (ItemCount k = 0; k < listed && k < 4096; ++k) found |= ids[k] == font;
    printf("font count %d listed %d geneva listed %d\n", fonts > 10, listed == fonts, found);
    ItemCount names = 0;
    ATSUCountFontNames(font, &names);
    char name[64] = {0};
    ByteCount name_len = 0;
    ItemCount name_index = 99;
    OSStatus err = ATSUFindFontName(font, kFontFamilyName, kFontMacintoshPlatform, kFontNoScriptCode, kFontNoLanguageCode,
                                    sizeof(name) - 1, name, &name_len, &name_index);
    printf("names %d find %d %s %d\n", names > 0, (int)err, name, (int)name_len);
    FontNameCode code = 0;
    FontPlatformCode platform = 0;
    char ind[64] = {0};
    ATSUGetIndFontName(font, name_index, sizeof(ind) - 1, ind, &name_len, &code, &platform, NULL, NULL);
    printf("ind name %s code %d platform %d\n", ind, (int)code, (int)platform);
    printf("ind past end %d\n", (int)ATSUGetIndFontName(font, names, 63, ind, &name_len, NULL, NULL, NULL, NULL));
    printf("find none %d\n", (int)ATSUFindFontName(font, 9999, kFontNoPlatformCode, kFontNoScriptCode,
                                                   kFontNoLanguageCode, 0, NULL, &name_len, NULL));
    printf("find no outputs %d\n", (int)ATSUFindFontName(font, kFontFamilyName, kFontNoPlatformCode, kFontNoScriptCode,
                                                         kFontNoLanguageCode, 0, NULL, NULL, NULL));
    ATSUFontID from = 0;
    err = ATSUFindFontFromName("Geneva", 6, kFontFamilyName, kFontMacintoshPlatform, kFontNoScriptCode,
                               kFontNoLanguageCode, &from);
    printf("from name %d same %d\n", (int)err, from == font);
    err = ATSUFindFontFromName("No Such Font", 12, kFontFullName, kFontNoPlatformCode, kFontNoScriptCode,
                               kFontNoLanguageCode, &from);
    printf("from missing %d %d\n", (int)err, (int)from);

    ATSUFontID skia = 0, hoefler = 0;
    ATSUFindFontFromName("Skia", 4, kFontFamilyName, kFontMacintoshPlatform, kFontNoScriptCode, kFontNoLanguageCode, &skia);
    ATSUFindFontFromName("Hoefler Text", 12, kFontFamilyName, kFontMacintoshPlatform, kFontNoScriptCode,
                         kFontNoLanguageCode, &hoefler);
    ItemCount nvar = 0, ninst = 0;
    ATSUCountFontVariations(skia, &nvar);
    ATSUFontVariationAxis axis = 0;
    ATSUFontVariationValue lo = 0, hi = 0, def = 0;
    err = ATSUGetIndFontVariation(skia, 0, &axis, &lo, &hi, &def);
    FontNameCode axis_name = 0;
    ATSUGetFontVariationNameCode(skia, axis, &axis_name);
    printf("skia %d axes %d first %d ordered %d named %d\n", skia != 0, nvar > 0, (int)err, lo <= def && def <= hi,
           axis_name > 255);
    ATSUCountFontInstances(skia, &ninst);
    ATSUFontVariationAxis iaxes[8];
    ATSUFontVariationValue ivals[8];
    ItemCount icount = 0;
    err = ATSUGetFontInstance(skia, 0, 8, iaxes, ivals, &icount);
    FontNameCode inst_name = 0;
    ATSUGetFontInstanceNameCode(skia, 0, &inst_name);
    printf("instances %d first %d axes %d named %d\n", ninst > 0, (int)err, icount == nvar, inst_name > 255);
    printf("variation past end %d\n", (int)ATSUGetIndFontVariation(skia, nvar, &axis, &lo, &hi, &def));
    ATSUStyle skia_style = make_style(skia, 24 << 16);
    v = 0;
    printf("skia default value %d %d\n", (int)ATSUGetFontVariationValue(skia_style, axis, &v), v == def);
    ItemCount ntypes = 0, nsel = 0, asel = 0;
    ATSUCountFontFeatureTypes(hoefler, &ntypes);
    ATSUFontFeatureType ftypes[64];
    ItemCount atypes = 0;
    ATSUGetFontFeatureTypes(hoefler, 64, ftypes, &atypes);
    ATSUCountFontFeatureSelectors(hoefler, ftypes[0], &nsel);
    ATSUFontFeatureSelector fsel[64];
    Boolean defaults[64];
    Boolean exclusive = 9;
    ATSUGetFontFeatureSelectors(hoefler, ftypes[0], 64, fsel, defaults, &asel, &exclusive);
    FontNameCode feat_name = 0, sel_name = 0;
    ATSUGetFontFeatureNameCode(hoefler, ftypes[0], kATSUNoSelector, &feat_name);
    ATSUGetFontFeatureNameCode(hoefler, ftypes[0], fsel[0], &sel_name);
    printf("hoefler %d types %d same %d selectors %d same %d exclusive %d names %d\n", hoefler != 0, ntypes > 0,
           atypes == ntypes, nsel > 0, asel == nsel, exclusive <= 1, feat_name > 255 && sel_name > 255);
    printf("feature type missing %d\n", (int)ATSUCountFontFeatureSelectors(hoefler, 9999, &nsel));
    printf("bad font %d\n", (int)ATSUCountFontFeatureTypes(0x7FFFFFF0, &ntypes));
    ATSCurveType curve = 0;
    ATSUGetNativeCurveType(a, &curve);
    printf("geneva curves %d\n", curve == kATSQuadCurveType);

    static UniChar text[] = {'H', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd', ' ', 'a', 0x301, 'b', '!'};
    UniCharCount runs[2] = {5, 11};
    ATSUStyle styles[2] = {a, b};
    ATSUTextLayout layout = NULL;
    ATSUCreateTextLayoutWithTextPtr(text, 0, 16, 16, 2, runs, styles, &layout);
    ATSUStyle rs = NULL;
    UniCharArrayOffset rstart = 0;
    UniCharCount rlen = 0;
    ATSUGetRunStyle(layout, 7, &rs, &rstart, &rlen);
    printf("run style %d start %d length %d\n", rs == b, (int)rstart, (int)rlen);
    void *where = NULL;
    Boolean handle = 9;
    UniCharArrayOffset toff = 9;
    UniCharCount tlen = 0, ttotal = 0;
    ATSUGetTextLocation(layout, &where, &handle, &toff, &tlen, &ttotal);
    printf("text location %d handle %d offset %d length %d total %d\n", where == text, handle, (int)toff, (int)tlen,
           (int)ttotal);
    ATSUSetTextLayoutRefCon(layout, 5);
    ATSUGetTextLayoutRefCon(layout, &ref);
    printf("layout refcon %d\n", (int)ref);
    Fixed width = 300 << 16, flush = kATSUCenterAlignment;
    ATSUAttributeTag ltags[] = {kATSULineWidthTag, kATSULineFlushFactorTag};
    ByteCount lsizes[] = {4, 4};
    ATSUAttributeValuePtr lvals[] = {&width, &flush};
    ATSUSetLayoutControls(layout, 2, ltags, lsizes, lvals);
    ATSUGetAllLayoutControls(layout, info, 8, &count);
    printf("layout controls %d\n", (int)count);
    ATSUTextLayout second = NULL;
    ATSUCreateAndCopyTextLayout(layout, &second);
    ATSUGetAllLayoutControls(second, info, 8, &count);
    ATSUGetTextLayoutRefCon(second, &ref);
    printf("copied layout controls %d refcon %d\n", (int)count, (int)ref);
    ATSUClearLayoutControls(second, 1, &ltags[1]);
    ATSUGetAllLayoutControls(second, info, 8, &count);
    printf("cleared control %d\n", (int)count);
    ATSUCopyLayoutControls(layout, second);
    ATSUGetAllLayoutControls(second, info, 8, &count);
    printf("copied back %d\n", (int)count);
    Fixed lw = 100 << 16;
    ATSUAttributeTag one_tag = kATSULineWidthTag;
    ByteCount one_size = 4;
    ATSUAttributeValuePtr one_val = &lw;
    printf("line controls %d", (int)ATSUSetLineControls(layout, 6, 1, &one_tag, &one_size, &one_val));
    Fixed lget = 0;
    ByteCount lact = 0;
    printf(" get %d %d size %d", (int)ATSUGetLineControl(layout, 6, kATSULineWidthTag, 4, &lget, &lact), lget == lw,
           (int)lact);
    printf(" unset %d", (int)ATSUGetLineControl(layout, 0, kATSULineWidthTag, 4, &lget, &lact));
    ATSUGetAllLineControls(layout, 6, info, 8, &count);
    printf(" all %d", (int)count);
    ATSUCopyLineControls(layout, 6, second, 0);
    ATSUGetAllLineControls(second, 0, info, 8, &count);
    printf(" copied %d", (int)count);
    ATSUClearLineControls(layout, 6, kATSUClearAll, NULL);
    ATSUGetAllLineControls(layout, 6, info, 8, &count);
    printf(" cleared %d bad start %d\n", (int)count, (int)ATSUGetAllLineControls(layout, 99, info, 8, &count));

    ATSUTab tabs[2] = {{72 << 16, kATSULeftTab}, {144 << 16, kATSURightTab}};
    ATSUSetTabArray(layout, tabs, 2);
    ATSUTab tback[4];
    ItemCount ntabs = 0;
    ATSUGetTabArray(layout, 4, tback, &ntabs);
    printf("tabs %d second %d %d\n", (int)ntabs, tback[1].tabPosition == 144 << 16, tback[1].tabType == kATSURightTab);

    UniCharArrayOffset next = 0;
    ATSUNextCursorPosition(layout, 12, kATSUByCharacter, &next);
    printf("next by character %d", (int)next);
    ATSUNextCursorPosition(layout, 12, kATSUByTypographicCluster, &next);
    printf(" by cluster %d", (int)next);
    ATSUNextCursorPosition(layout, 0, kATSUByWord, &next);
    printf(" by word %d", (int)next);
    ATSUPreviousCursorPosition(layout, 14, kATSUByCluster, &next);
    printf(" previous cluster %d", (int)next);
    ATSUPreviousCursorPosition(layout, 11, kATSUByWord, &next);
    printf(" previous word %d", (int)next);
    ATSURightwardCursorPosition(layout, 3, kATSUByCharacter, &next);
    printf(" rightward %d", (int)next);
    ATSULeftwardCursorPosition(layout, 3, kATSUByCharacter, &next);
    printf(" leftward %d", (int)next);
    ATSUNextCursorPosition(layout, 16, kATSUByCharacter, &next);
    printf(" at end %d out of range %d\n", (int)next, (int)ATSUNextCursorPosition(layout, 17, kATSUByCharacter, &next));

    ATSUCaret main_caret, other;
    Boolean split = 9;
    ATSUOffsetToCursorPosition(layout, 5, true, kATSUByCharacter, &main_caret, &other, &split);
    UniCharArrayOffset primary = 0, secondary = 0;
    Boolean leading = 9;
    ATSUPositionToOffset(layout, main_caret.fX + (1 << 16), 0, &primary, &leading, &secondary);
    printf("caret round trip %d leading %d split %d vertical %d\n", (int)primary, leading, split,
           main_caret.fX == main_caret.fDeltaX && main_caret.fY < 0 && main_caret.fDeltaY > 0);
    ATSUOffsetToCursorPosition(layout, 14, true, kATSUByCluster, &main_caret, &other, &split);
    ATSUCaret mid;
    ATSUOffsetToCursorPosition(layout, 13, true, kATSUByCharacter, &mid, &other, &split);
    primary = 0;
    ATSUPositionToCursorOffset(layout, mid.fX, 0, kATSUByCluster, &primary, &leading, &secondary);
    printf("cluster snapped %d\n", (int)primary);

    ByteCount gsize = 0;
    ATSUGetGlyphInfo(layout, 0, 5, &gsize, NULL);
    ATSUGlyphInfoArray *glyphs = malloc(gsize);
    ByteCount gsize2 = gsize;
    ATSUGetGlyphInfo(layout, 0, 5, &gsize2, glyphs);
    printf("glyph info size %d whole line %d layout %d chars %d %d style %d ascending %d\n", gsize == 8 + 28 * glyphs->numGlyphs,
           glyphs->numGlyphs >= 15,
           glyphs->layout == layout, (int)glyphs->glyphs[0].charIndex, (int)glyphs->glyphs[4].charIndex,
           glyphs->glyphs[0].style == a, glyphs->glyphs[1].idealX > glyphs->glyphs[0].idealX);
    ATSTrapezoid box;
    ItemCount nbox = 0;
    ATSUGetGlyphBounds(layout, 10 << 16, 50 << 16, 0, 5, kATSUseFractionalOrigins, 1, &box, &nbox);
    printf("glyph bounds %d left %d top %d right %d\n", (int)nbox, box.upperLeft.x >= 10 << 16, box.upperLeft.y < 50 << 16,
           box.upperRight.x > box.upperLeft.x && box.lowerRight.y > 50 << 16);
    ATSLayoutRecord *records = NULL;
    ItemCount nrec = 0;
    err = ATSUDirectGetLayoutDataArrayPtrFromTextLayout(layout, 0, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent,
                                                        (void **)&records, &nrec);
    printf("direct records %d count %d terminator %d\n", (int)err, nrec >= 15,
           records && (records[nrec - 1].flags & kATSGlyphInfoTerminatorGlyph) != 0);
    ATSUDirectReleaseLayoutDataArrayPtr(NULL, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, (void **)&records);
    printf("direct released %d line ref %d\n", records == NULL,
           (int)ATSUDirectGetLayoutDataArrayPtrFromLineRef(NULL, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, false,
                                                           (void **)&records, &nrec));
    ATSUStyle common = NULL;
    ATSUCreateStyle(&common);
    ATSUGetContinuousAttributes(layout, 0, 16, common);
    ATSUGetAllAttributes(common, info, 8, &count);
    printf("continuous %d font %d\n", (int)count, info[0].fTag == kATSUFontTag);
    ATSUGetContinuousAttributes(layout, 6, 4, common);
    ATSUCompareStyles(common, b, &cmp);
    printf("continuous one run %d\n", cmp == kATSUStyleEquals);

    ATSUTextLayout brk = NULL;
    static UniChar words[] = {'o', 'n', 'e', ' ', 't', 'w', 'o', ' ', 't', 'h', 'r', 'e', 'e', ' ', 'f', 'o', 'u', 'r'};
    UniCharCount wrun = 18;
    ATSUCreateTextLayoutWithTextPtr(words, 0, 18, 18, 1, &wrun, &a, &brk);
    Fixed narrow = 0;
    UniCharArrayOffset line_break = 0;
    ATSUTextMeasurement before, after, asc, desc;
    ATSUGetUnjustifiedBounds(brk, 0, 8, &before, &after, &asc, &desc);
    narrow = after + (1 << 16);
    err = ATSUBreakLine(brk, 0, narrow, true, &line_break);
    printf("break line %d at %d\n", (int)err, (int)line_break);
    ItemCount nbreaks = 0;
    UniCharArrayOffset breaks[8];
    ATSUGetSoftLineBreaks(brk, kATSUFromTextBeginning, kATSUToTextEnd, 8, breaks, &nbreaks);
    printf("soft breaks %d first %d\n", (int)nbreaks, (int)breaks[0]);
    ATSUBatchBreakLines(brk, 0, 18, narrow, &nbreaks);
    ATSUGetSoftLineBreaks(brk, kATSUFromTextBeginning, kATSUToTextEnd, 8, breaks, &nbreaks);
    printf("batch breaks %d at %d %d\n", (int)nbreaks, (int)breaks[0], (int)breaks[1]);
    ATSUClearSoftLineBreaks(brk, kATSUFromTextBeginning, kATSUToTextEnd);
    ATSUSetSoftLineBreak(brk, 4);
    ATSUGetSoftLineBreaks(brk, 0, 18, 8, breaks, &nbreaks);
    printf("set break %d %d\n", (int)nbreaks, (int)breaks[0]);
    ATSUTextInserted(brk, 2, 3);
    ATSUGetTextLocation(brk, NULL, NULL, NULL, &tlen, &ttotal);
    ATSUGetSoftLineBreaks(brk, 0, kATSUToTextEnd, 8, breaks, &nbreaks);
    printf("inserted length %d total %d break %d\n", (int)tlen, (int)ttotal, (int)breaks[0]);
    ATSUTextDeleted(brk, 0, 3);
    ATSUGetTextLocation(brk, NULL, NULL, NULL, &tlen, &ttotal);
    ATSUGetSoftLineBreaks(brk, 0, kATSUToTextEnd, 8, breaks, &nbreaks);
    UniCharCount run_len = 0;
    ATSUGetRunStyle(brk, 0, &rs, &rstart, &run_len);
    printf("deleted length %d total %d break %d run %d\n", (int)tlen, (int)ttotal, (int)breaks[0], (int)run_len);
    static UniChar moved[18];
    memcpy(moved, words, sizeof(moved));
    ATSUTextMoved(brk, moved);
    ATSUGetTextLocation(brk, &where, NULL, NULL, NULL, NULL);
    printf("moved %d\n", where == moved);

    GlyphID gid = glyphs->glyphs[0].glyphID;
    ATSGlyphIdealMetrics ideal;
    ATSUGlyphGetIdealMetrics(a, 1, &gid, 0, &ideal);
    ATSGlyphScreenMetrics screen;
    ATSUGlyphGetScreenMetrics(a, 1, &gid, 0, false, false, &screen);
    printf("ideal advance %d screen %d size %d\n", ideal.advance.x > 1 && ideal.advance.y == 0, screen.deviceAdvance.x > 1,
           screen.height > 0 && screen.width > 0);
    OSStatus cb = 1;
    ATSUGlyphGetQuadraticPaths(a, gid, q_new, q_line, q_curve, q_close, NULL, &cb);
    printf("quadratic paths new %d close %d drawn %d result %d\n", quads > 0, closes == quads, lines + curves > 0, (int)cb);
    lines = curves = closes = 0;
    ATSUGlyphGetCubicPaths(a, gid, c_move, c_line, c_curve, q_close, NULL, &cb);
    printf("cubic paths move %d close %d drawn %d\n", moves > 0, closes == moves, lines + curves > 0);
    ByteCount psize = 0;
    ATSUGlyphGetCurvePaths(a, gid, &psize, NULL);
    ATSUCurvePaths *paths = malloc(psize);
    ByteCount psize2 = psize;
    ATSUGlyphGetCurvePaths(a, gid, &psize2, paths);
    printf("curve paths %d contours %d\n", psize2 == psize, (int)paths->contours == quads);
    ByteCount small = 4;
    printf("curve paths small %d\n", (int)ATSUGlyphGetCurvePaths(a, gid, &small, paths));

    ATSUStyleRunInfo rinfo[2] = {{5, 0}, {11, 1}};
    ATSUStyle pair[2] = {a, b};
    ByteCount flat = 0;
    printf("flatten size %d", (int)ATSUFlattenStyleRunsToStream(kATSUDataStreamUnicodeStyledText, 0, 2, rinfo, 2, pair, 0,
                                                                  NULL, &flat));
    void *stream = malloc(flat);
    printf(" flatten %d\n", (int)ATSUFlattenStyleRunsToStream(kATSUDataStreamUnicodeStyledText, 0, 2, rinfo, 2, pair, flat,
                                                               stream, &flat));
    const UInt32 *sp = stream;
    printf("ustl version %d size %d\n", (int)sp[0], sp[1] == flat);
    ItemCount nrun = 0, nsty = 0;
    ATSUUnflattenStyleRunsFromStream(kATSUDataStreamUnicodeStyledText, 0, flat, stream, 0, 0, NULL, NULL, &nrun, &nsty);
    printf("unflatten counts %d %d\n", (int)nrun, (int)nsty);
    ATSUStyleRunInfo rback[2];
    ATSUStyle sback[2];
    err = ATSUUnflattenStyleRunsFromStream(kATSUDataStreamUnicodeStyledText, 0, flat, stream, 2, 2, rback, sback, &nrun,
                                           &nsty);
    ATSUStyleComparison c0 = 9, c1 = 9;
    ATSUCompareStyles(sback[0], a, &c0);
    ATSUCompareStyles(sback[1], b, &c1);
    printf("unflatten %d runs %d %d %d styles %d %d\n", (int)err, (int)rback[0].runLength, (int)rback[1].runLength,
           (int)rback[1].styleObjectIndex, c0 == kATSUStyleEquals, c1 == kATSUStyleEquals);
    printf("bad format %d bad stream %d\n",
           (int)ATSUFlattenStyleRunsToStream('xxxx', 0, 2, rinfo, 2, pair, flat, stream, &flat),
           (int)ATSUUnflattenStyleRunsFromStream(kATSUDataStreamUnicodeStyledText, 0, 8, "\0\0\0\2\0\0\0\x60", 0, 0, NULL,
                                                 NULL, &nrun, &nsty));

    ATSUFontFallbacks fb = NULL;
    printf("fallbacks %d", (int)ATSUCreateFontFallbacks(&fb));
    ATSUFontID fbfonts[2] = {font, from};
    printf(" set %d", (int)ATSUSetObjFontFallbacks(fb, 1, fbfonts, kATSUSequentialFallbacksPreferred));
    ATSUFontFallbackMethod method = 9;
    ItemCount nfb = 0;
    ATSUGetObjFontFallbacks(fb, 2, fbfonts, &method, &nfb);
    printf(" get %d %d %d", (int)nfb, (int)method, fbfonts[0] == font);
    printf(" bad font %d", (int)ATSUSetObjFontFallbacks(fb, 1, (ATSUFontID[]){0x7FFFFFF0}, kATSUSequentialFallbacksPreferred));
    printf(" dispose %d again %d\n", (int)ATSUDisposeFontFallbacks(fb), (int)ATSUDisposeFontFallbacks(fb));

    enum { W = 80, H = 30 };
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef g = CGBitmapContextCreate(NULL, W, H, 8, W * 4, rgb, kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(g, 1, 1, 1, 1);
    CGContextFillRect(g, CGRectMake(0, 0, W, H));
    ATSUAttributeTag ctx_tag = kATSUCGContextTag;
    ByteCount ctx_size = sizeof(g);
    ATSUAttributeValuePtr ctx_val = &g;
    ATSUSetLayoutControls(brk, 1, &ctx_tag, &ctx_size, &ctx_val);
    ATSUHighlightText(brk, 2 << 16, 20 << 16, 0, 3);
    const unsigned char *px = CGBitmapContextGetData(g);
    int dark = 0;
    for (int k = 0; k < W * H; ++k) dark += px[4 * k] < 50;
    ATSUUnhighlightText(brk, 2 << 16, 20 << 16, 0, 3);
    int dark2 = 0;
    for (int k = 0; k < W * H; ++k) dark2 += px[4 * k] < 50;
    printf("highlight %d unhighlight %d\n", dark > 50, dark2 == 0);

    ATSFontRef ats = ATSFontFindFromName(CFSTR("Geneva"), kATSOptionFlagsDefault);
    CFStringRef ats_name = NULL;
    ATSFontGetName(ats, 0, &ats_name);
    char buf[64] = {0};
    if (ats_name) CFStringGetCString(ats_name, buf, 64, kCFStringEncodingUTF8);
    printf("ats find %d name %s\n", ats == FMGetATSFontRefFromFont(font), buf);
    ATSFontMetrics m;
    printf("metrics %d", (int)ATSFontGetHorizontalMetrics(ats, 0, &m));
    printf(" ascent %d descent %d leading %d max %d x %d cap %d\n", m.ascent > 0.5 && m.ascent < 1.5, m.descent < 0,
           m.leading >= 0, m.maxAdvanceWidth > 0, m.xHeight > 0 && m.xHeight < m.capHeight, m.capHeight < m.ascent);
    printf("vertical %d\n", (int)ATSFontGetVerticalMetrics(ats, 0, &m));
    ByteCount tsize = 0;
    printf("table %d head %d\n", (int)ATSFontGetTable(ats, 'head', 0, 0, NULL, &tsize), (int)tsize);
    ATSFontIterator it = NULL;
    ATSFontRef r;
    int n = 0;
    printf("iterator %d", (int)ATSFontIteratorCreate(kATSFontContextLocal, NULL, NULL, kATSOptionFlagsUnRestrictedScope, &it));
    while (ATSFontIteratorNext(it, &r) == noErr) ++n;
    printf(" count same %d end %d", n == (int)fonts, (int)ATSFontIteratorNext(it, &r));
    ATSFontIteratorReset(kATSFontContextLocal, NULL, NULL, kATSOptionFlagsUnRestrictedScope, &it);
    printf(" reset next %d", (int)ATSFontIteratorNext(it, &r));
    printf(" release %d null %d\n", (int)ATSFontIteratorRelease(&it), it == NULL);
    ATSFontFamilyRef fam = ATSFontFamilyFindFromName(CFSTR("Geneva"), 0);
    Str255 qdname;
    ATSFontFamilyGetQuickDrawName(fam, qdname);
    CFStringRef fname = NULL;
    ATSFontFamilyGetName(fam, 0, &fname);
    buf[0] = 0;
    if (fname) CFStringGetCString(fname, buf, 64, kCFStringEncodingUTF8);
    printf("family %d qd %.*s name %s encoding %d generation %d\n", fam == FMGetATSFontFamilyRefFromFontFamily(geneva),
           qdname[0], qdname + 1, buf, (int)ATSFontFamilyGetEncoding(fam), ATSFontFamilyGetGeneration(fam) >= 1);
    printf("qd find %d missing %d\n", ATSFontFamilyFindFromQuickDrawName(qdname) == fam,
           (int)ATSFontFamilyFindFromName(CFSTR("No Such Family"), 0));
    ATSFontFamilyIterator fit = NULL;
    ATSFontFamilyRef fr;
    int nf = 0, saw = 0;
    ATSFontFamilyIteratorCreate(kATSFontContextLocal, NULL, NULL, kATSOptionFlagsUnRestrictedScope, &fit);
    while (ATSFontFamilyIteratorNext(fit, &fr) == noErr) {
        ++nf;
        saw |= fr == fam;
    }
    ATSFontFamilyIteratorRelease(&fit);
    printf("families %d geneva %d\n", nf > 10, saw);
    ATSFontFilter filter = {0, kATSFontFilterSelectorFontFamily, {0}};
    filter.filter.fontFamilyFilter = fam;
    ATSFontIteratorCreate(kATSFontContextLocal, &filter, NULL, kATSOptionFlagsUnRestrictedScope, &it);
    int nfam = 0, all_geneva = 1;
    while (ATSFontIteratorNext(it, &r) == noErr) {
        ++nfam;
        short ffond = 0;
        FMFontStyle fst;
        FMGetFontFamilyInstanceFromFont(r, &ffond, &fst);
        all_geneva &= ffond == geneva;
    }
    ATSFontIteratorRelease(&it);
    printf("family filter %d all %d\n", nfam >= 1, all_geneva);
    printf("generation %d font %d\n", ATSGetGeneration() >= 1, ATSFontGetGeneration(ats) >= 1);
    printf("enabled %d", ATSFontIsEnabled(ats));
    ATSFontSetEnabled(ats, 0, false);
    printf(" disabled %d", ATSFontIsEnabled(ats));
    n = 0;
    ATSFontIteratorCreate(kATSFontContextLocal, NULL, NULL, kATSOptionFlagsUnRestrictedScope, &it);
    while (ATSFontIteratorNext(it, &r) == noErr) ++n;
    ATSFontIteratorRelease(&it);
    printf(" skipped %d", n == (int)fonts - 1);
    ATSFontSetEnabled(ats, 0, true);
    printf(" again %d bad %d\n", ATSFontIsEnabled(ats), (int)ATSFontSetEnabled(0x7FFFFFF0, 0, false));
    applied = 0;
    printf("apply %d count %d\n", (int)ATSFontApplyFunction(count_font, NULL), applied);
    ATSFontContainerRef container = 0;
    printf("container %d", (int)ATSFontGetContainer(ats, 0, &container));
    ATSFontRef in[64];
    ItemCount nin = 0;
    ATSFontFindFromContainer(container, 0, 64, in, &nin);
    int has = 0;
    for (ItemCount k = 0; k < nin && k < 64; ++k) has |= in[k] == ats;
    printf(" fonts %d has %d deactivate %d\n", nin >= 1, has, (int)ATSFontDeactivate(container, NULL, 0));
    printf("family resource %d\n", (int)ATSFontGetFontFamilyResource(ats, 0, NULL, &tsize));
    printf("auto %d app %d", (int)ATSFontGetGlobalAutoActivationSetting(),
           (int)ATSFontGetAutoActivationSettingForApplication(NULL));
    printf(" set %d", (int)ATSFontSetAutoActivationSettingForApplication(kATSFontAutoActivationDisabled, NULL));
    printf(" now %d bad %d\n", (int)ATSFontGetAutoActivationSettingForApplication(NULL),
           (int)ATSFontSetGlobalAutoActivationSetting(3));
    ATSFontNotificationRef note = NULL;
    printf("notify %d", (int)ATSFontNotificationSubscribe((ATSNotificationCallback)q_close, 0, NULL, &note));
    printf(" action %d bad %d", (int)ATSFontNotify(kATSFontNotifyActionFontsChanged, NULL), (int)ATSFontNotify(7, NULL));
    printf(" unsubscribe %d again %d\n", (int)ATSFontNotificationUnsubscribe(note), (int)ATSFontNotificationUnsubscribe(note));
    return 0;
}
