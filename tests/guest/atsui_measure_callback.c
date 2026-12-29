// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>

/* Qt 4.5 and 4.6 take their glyphs from a layout callback and call nothing but ATSUMeasureTextImage to get it called. */

struct seen {
    int calls, glyphs, spread;
    double width;
};

static OSStatus during(ATSULayoutOperationSelector operation, ATSULineRef line, URefCon refcon, void *parameters, ATSULayoutOperationCallbackStatus *status)
{
    struct seen *seen = (struct seen *)refcon;
    ATSLayoutRecord *records = NULL;
    Fixed *baselines = NULL;
    ItemCount count = 0, deltas = 0;
    ++seen->calls;
    if (ATSUDirectGetLayoutDataArrayPtrFromLineRef(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, false, (void **)&records, &count)) return noErr;
    ATSUDirectGetLayoutDataArrayPtrFromLineRef(line, kATSUDirectDataBaselineDeltaFixedArray, true, (void **)&baselines, &deltas);
    seen->glyphs = (int)count - 1;
    seen->width = Fix2X(records[count - 1].realPos - records[0].realPos);
    for (ItemCount k = 0; seen->spread && k < count; ++k) records[k].realPos *= seen->spread;
    if (baselines) ATSUDirectReleaseLayoutDataArrayPtr(line, kATSUDirectDataBaselineDeltaFixedArray, (void **)&baselines);
    ATSUDirectReleaseLayoutDataArrayPtr(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, (void **)&records);
    *status = kATSULayoutOperationCallbackStatusHandled;
    return noErr;
}

static int measure(const char *what, ATSUTextLayout layout, struct seen *seen, UniCharArrayOffset from, UniCharCount length)
{
    Rect box = {0, 0, 0, 0};
    int before = seen->calls;
    OSStatus err = ATSUMeasureTextImage(layout, from, length, 0, 0, &box);
    printf("%s: %d, called back %d, glyphs %d, box %s\n", what, (int)err, seen->calls - before, seen->glyphs, box.right > box.left && box.bottom > box.top ? "filled" : "empty");
    return box.right - box.left;
}

int main(void)
{
    static const UniChar first[] = {'S', 't', 'a', 'r', 't', ' ', 'G', 'a', 'm', 'e'}, second[] = {'Q', 'u', 'i', 't'};
    ATSUFontID font = 0;
    ATSUFindFontFromName("Helvetica", 9, kFontFullName, kFontNoPlatformCode, kFontNoScriptCode, kFontNoLanguageCode, &font);
    ATSUStyle style;
    ATSUTextLayout layout;
    ATSUCreateStyle(&style);
    Fixed points = Long2Fix(20);
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag};
    ByteCount sizes[] = {sizeof(font), sizeof(points)};
    ATSUAttributeValuePtr values[] = {&font, &points};
    ATSUSetAttributes(style, 2, tags, sizes, values);

    struct seen seen = {0, 0, 0, 0};
    ATSUCreateTextLayout(&layout);
    ATSUSetTextPointerLocation(layout, first, 0, 10, 10);
    ATSUSetTextLayoutRefCon(layout, (URefCon)&seen);
    ATSULayoutOperationOverrideSpecifier over = {kATSULayoutOperationPostLayoutAdjustment, during};
    ATSUAttributeTag tag = kATSULayoutOperationOverrideTag;
    ByteCount size = sizeof(over);
    ATSUAttributeValuePtr value = &over;
    ATSUSetLayoutControls(layout, 1, &tag, &size, &value);
    ATSUSetRunStyle(layout, style, 0, 10);

    int plain = measure("first", layout, &seen, kATSUFromTextBeginning, kATSUToTextEnd);
    printf("as wide as its image %d\n", abs(plain - (int)seen.width) <= 4);
    measure("again", layout, &seen, kATSUFromTextBeginning, kATSUToTextEnd);
    ATSUClearLayoutCache(layout, kATSUFromTextBeginning);
    measure("cache cleared", layout, &seen, kATSUFromTextBeginning, kATSUToTextEnd);

    ATSUSetTextPointerLocation(layout, second, 0, 4, 4);
    ATSUSetRunStyle(layout, style, 0, 4);
    measure("other text", layout, &seen, kATSUFromTextBeginning, kATSUToTextEnd);

    ATSUSetTextPointerLocation(layout, first, 0, 10, 10);
    ATSUSetRunStyle(layout, style, 0, 10);
    seen.spread = 2;
    int wide = measure("positions doubled", layout, &seen, kATSUFromTextBeginning, kATSUToTextEnd);
    printf("image wider by the added space %d\n", abs(wide - plain - (int)seen.width) <= 14);

    ATSUDisposeTextLayout(layout);
    ATSUDisposeStyle(style);
    return 0;
}
