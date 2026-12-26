// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>

static int quiet, mode, calls;
static ATSUTextLayout current;

static OSStatus during(ATSULayoutOperationSelector operation, ATSULineRef line, URefCon refcon, void *parameters, ATSULayoutOperationCallbackStatus *status)
{
    ++calls;
    *status = kATSULayoutOperationCallbackStatusContinue;
    if (quiet) return noErr;
    ATSLayoutRecord *records = NULL;
    ItemCount count = 0;
    OSStatus err = ATSUDirectGetLayoutDataArrayPtrFromLineRef(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, true, (void **)&records, &count);
    printf("  operation %x refcon %ld extra %d records %d %lu:", (unsigned)operation, (long)refcon, parameters != NULL, (int)err, count);
    for (ItemCount k = 0; !err && k < count; ++k)
        printf(" %s%lu/%x@%.1f", records[k].glyphID == 0xFFFF ? "end" : "", records[k].originalOffset, (unsigned)records[k].flags, mode == 3 ? 0 : records[k].realPos / 65536.0);
    printf("\n");
    if (mode == 1) for (ItemCount k = 0; !err && k < count; ++k) records[k].realPos *= 2;
    if (mode == 2) for (ItemCount k = 0; !err && k + 1 < count; ++k) records[k].glyphID = records[0].glyphID;
    ATSUDirectReleaseLayoutDataArrayPtr(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, (void **)&records);
    ATSUDirectGetLayoutDataArrayPtrFromLineRef(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, false, (void **)&records, &count);
    printf("  again: %lu\n", count);
    if (records) ATSUDirectReleaseLayoutDataArrayPtr(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, (void **)&records);
    return noErr;
}

static ATSUTextLayout layout(const char *text, UniChar *chars, ATSUStyle style, UInt32 which, URefCon refcon)
{
    UniCharCount n = 0, whole = kATSUToTextEnd;
    for (; text[n]; ++n) chars[n] = (unsigned char)text[n] == 0xe9 ? 0x5d0 : (UniChar)text[n];
    ATSUTextLayout l;
    ATSUCreateTextLayoutWithTextPtr(chars, 0, n, n, 1, &whole, &style, &l);
    ATSULayoutOperationOverrideSpecifier over = {which, during};
    ATSUAttributeTag tag = kATSULayoutOperationOverrideTag;
    ByteCount size = sizeof(over);
    ATSUAttributeValuePtr value = &over;
    printf("control %d\n", (int)ATSUSetLayoutControls(l, 1, &tag, &size, &value));
    ATSUSetTextLayoutRefCon(l, refcon);
    current = l;
    return l;
}

static void bounds(const char *what, ATSUTextLayout l)
{
    ATSTrapezoid box;
    ItemCount count = 0;
    int before = calls;
    OSStatus err = ATSUGetGlyphBounds(l, 0, 0, kATSUFromTextBeginning, kATSUToTextEnd, kATSUseFractionalOrigins, 1, &box, &count);
    printf("%s: %d width %.0f, called back %d\n", what, (int)err, (box.upperRight.x - box.upperLeft.x) / 65536.0, calls - before);
}

int main(void)
{
    UniChar chars[64];
    ATSUFontID font = 0;
    ATSUFindFontFromName("Helvetica", 9, kFontFullName, kFontNoPlatformCode, kFontNoScriptCode, kFontNoLanguageCode, &font);
    ATSUStyle style;
    ATSUCreateStyle(&style);
    Fixed points = Long2Fix(20);
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag};
    ByteCount sizes[] = {sizeof(font), sizeof(points)};
    ATSUAttributeValuePtr values[] = {&font, &points};
    printf("font %d style %d\n", font != 0, (int)ATSUSetAttributes(style, 2, tags, sizes, values));

    ATSUTextLayout l = layout("Hi you", chars, style, kATSULayoutOperationPostLayoutAdjustment, 77);
    bounds("first", l);
    bounds("second", l);
    ATSUTextMoved(l, chars);
    bounds("text moved", l);
    ATSUClearLayoutCache(l, kATSUFromTextBeginning);
    bounds("cache cleared", l);
    ATSUDisposeTextLayout(l);

    l = layout("Hi you", chars, style, 0x3f, 78);
    bounds("every operation", l);
    ATSUDisposeTextLayout(l);

    mode = 1;
    l = layout("Hi you", chars, style, kATSULayoutOperationPostLayoutAdjustment, 79);
    bounds("positions doubled", l);
    quiet = 1;
    ItemCount room = 1000;
    char storage[1000];
    ATSUGlyphInfoArray *info = (ATSUGlyphInfoArray *)storage;
    int before = calls;
    ATSUGetGlyphInfo(l, kATSUFromTextBeginning, kATSUToTextEnd, &room, info);
    printf("glyph info: called back %d, last glyph at %.1f\n", calls - before, info->glyphs[info->numGlyphs - 1].idealX);
    quiet = 0;
    ATSUDisposeTextLayout(l);

    mode = 2;
    l = layout("Hi you", chars, style, kATSULayoutOperationPostLayoutAdjustment, 80);
    bounds("glyphs replaced", l);
    room = 1000;
    ATSUGetGlyphInfo(l, kATSUFromTextBeginning, kATSUToTextEnd, &room, info);
    printf("glyph info: %d of %d are the first glyph\n", (info->glyphs[0].glyphID == info->glyphs[1].glyphID) + (info->glyphs[0].glyphID == info->glyphs[3].glyphID), 2);
    ATSUDisposeTextLayout(l);

    mode = 3;
    l = layout("a\xe9\xe9" "b", chars, style, kATSULayoutOperationPostLayoutAdjustment, 81);
    bounds("two directions", l);
    ATSUDisposeTextLayout(l);

    mode = 0;
    l = layout("one two", chars, style, kATSULayoutOperationPostLayoutAdjustment, 82);
    ATSUSetSoftLineBreak(l, 4);
    bounds("two lines", l);
    before = calls;
    ATSUTextMeasurement a, b, c, d;
    ATSUGetUnjustifiedBounds(l, 0, 4, &a, &b, &c, &d);
    printf("measured: called back %d\n", calls - before);
    before = calls;
    Rect image;
    ATSUMeasureTextImage(l, 0, 4, 0, 0, &image);
    printf("image measured: called back %d\n", calls - before);
    ATSUDisposeTextLayout(l);
    ATSUDisposeStyle(style);
    return 0;
}
