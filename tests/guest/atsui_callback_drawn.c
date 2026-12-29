// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ATSUMeasureTextImage says where ATSUDrawText draws, also for text that a layout callback changed. */

enum { SIDE = 300, X = 150, Y = 150 };
static int spread, up;

static OSStatus during(ATSULayoutOperationSelector operation, ATSULineRef line, URefCon refcon, void *parameters, ATSULayoutOperationCallbackStatus *status)
{
    ATSLayoutRecord *records = NULL;
    Fixed *baselines = NULL;
    ItemCount count = 0, deltas = 0;
    ATSUDirectGetLayoutDataArrayPtrFromLineRef(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, false, (void **)&records, &count);
    ATSUDirectGetLayoutDataArrayPtrFromLineRef(line, kATSUDirectDataBaselineDeltaFixedArray, true, (void **)&baselines, &deltas);
    for (ItemCount k = 0; k < count; ++k) records[k].realPos += Long2Fix(spread * (int)k);
    for (ItemCount k = 0; k < deltas; ++k) baselines[k] = Long2Fix(up);
    ATSUDirectReleaseLayoutDataArrayPtr(line, kATSUDirectDataBaselineDeltaFixedArray, (void **)&baselines);
    ATSUDirectReleaseLayoutDataArrayPtr(line, kATSUDirectDataLayoutRecordATSLayoutRecordCurrent, (void **)&records);
    *status = kATSULayoutOperationCallbackStatusHandled;
    return noErr;
}

static void control(ATSUTextLayout layout, ATSUAttributeTag tag, ByteCount size, ATSUAttributeValuePtr value)
{
    ATSUSetLayoutControls(layout, 1, &tag, &size, &value);
}

static Rect inked(const unsigned char *pixels, size_t row)
{
    Rect r = {SIDE, SIDE, 0, 0};
    for (short y = 0; y < SIDE; ++y)
        for (short x = 0; x < SIDE; ++x) {
            const unsigned char *p = pixels + y * row + 4 * x;
            if (p[1] > 0xc0) continue;
            if (y < r.top) r.top = y;
            if (x < r.left) r.left = x;
            if (y + 1 > r.bottom) r.bottom = y + 1;
            if (x + 1 > r.right) r.right = x + 1;
        }
    return r;
}

static int same(const char *where, Rect drawn, Rect measured)
{
    int ok = abs(drawn.left - measured.left) <= 2 && abs(drawn.right - measured.right) <= 2 && abs(drawn.top - measured.top) <= 2 && abs(drawn.bottom - measured.bottom) <= 2;
    if (!ok) printf(" (%s: drawn %d %d %d %d, measured %d %d %d %d)", where, drawn.left, drawn.top, drawn.right, drawn.bottom, measured.left, measured.top, measured.right, measured.bottom);
    return ok;
}

static Rect draw(const char *what, ATSUStyle style, Fixed width, Fract flush, Fixed angle, UniCharArrayOffset from, UniCharCount length)
{
    static const UniChar text[] = {'H', 'e', 'l', 'l', 'o'};
    ATSUTextLayout layout;
    ATSULayoutOperationOverrideSpecifier over = {kATSULayoutOperationPostLayoutAdjustment, during};
    Rect bounds = {0, 0, SIDE, SIDE}, measured;
    ATSUCreateTextLayout(&layout);
    ATSUSetTextPointerLocation(layout, text, 0, 5, 5);
    ATSUSetRunStyle(layout, style, 0, 5);
    if (spread || up) control(layout, kATSULayoutOperationOverrideTag, sizeof(over), &over);
    if (width) control(layout, kATSULineWidthTag, sizeof(width), &width);
    if (width) control(layout, kATSULineFlushFactorTag, sizeof(flush), &flush);
    if (angle) control(layout, kATSULineRotationTag, sizeof(angle), &angle);
    ATSUMeasureTextImage(layout, from, length, Long2Fix(X), Long2Fix(Y), &measured);
    printf("%s:", what);

    GWorldPtr world, old;
    GDHandle device;
    NewGWorld(&world, 32, &bounds, NULL, NULL, 0);
    GetGWorld(&old, &device);
    SetGWorld(world, NULL);
    PixMapHandle map = GetGWorldPixMap(world);
    LockPixels(map);
    EraseRect(&bounds);
    ATSUDrawText(layout, from, length, Long2Fix(X), Long2Fix(Y));
    int port = same("port", inked((unsigned char *)GetPixBaseAddr(map), GetPixRowBytes(map)), measured);
    SetGWorld(old, device);
    DisposeGWorld(world);

    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(NULL, SIDE, SIDE, 8, SIDE * 4, rgb, kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(context, 1, 1, 1, 1);
    CGContextFillRect(context, CGRectMake(0, 0, SIDE, SIDE));
    CGContextSetRGBFillColor(context, 0, 0, 0, 1);
    control(layout, kATSUCGContextTag, sizeof(context), &context);
    ATSUDrawText(layout, from, length, Long2Fix(X), Long2Fix(SIDE - Y));
    int drawn = same("context", inked(CGBitmapContextGetData(context), CGBitmapContextGetBytesPerRow(context)), measured);
    CGContextRelease(context);
    CGColorSpaceRelease(rgb);
    printf(" measured where drawn in a port %d, in a context %d\n", port, drawn);
    ATSUDisposeTextLayout(layout);
    return measured;
}

int main(void)
{
    ATSUFontID font = 0;
    ATSUStyle style;
    Fixed points = Long2Fix(20);
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag};
    ByteCount sizes[] = {sizeof(font), sizeof(points)};
    ATSUAttributeValuePtr values[] = {&font, &points};
    setvbuf(stdout, NULL, _IONBF, 0);
    ATSUFindFontFromName("Helvetica", 9, kFontFullName, kFontNoPlatformCode, kFontNoScriptCode, kFontNoLanguageCode, &font);
    ATSUCreateStyle(&style);
    ATSUSetAttributes(style, 2, tags, sizes, values);
    Rect plain = {0}, raised;
    for (int changed = 0; changed < 2; ++changed) {
        spread = changed ? 5 : 0;
        printf("%s\n", changed ? "changed by a callback" : "as laid out");
        plain = draw("  at the left", style, 0, 0, 0, kATSUFromTextBeginning, kATSUToTextEnd);
        draw("  centred", style, Long2Fix(120), kATSUCenterAlignment, 0, kATSUFromTextBeginning, kATSUToTextEnd);
        draw("  turned", style, 0, 0, Long2Fix(90), kATSUFromTextBeginning, kATSUToTextEnd);
        draw("  centred and turned", style, Long2Fix(120), kATSUCenterAlignment, Long2Fix(-90), kATSUFromTextBeginning, kATSUToTextEnd);
        draw("  the end", style, 0, 0, 0, 3, 2);
    }
    up = 10;
    raised = draw("  raised", style, 0, 0, 0, kATSUFromTextBeginning, kATSUToTextEnd);
    printf("higher by %d\n", plain.top - raised.top);
    return 0;
}
