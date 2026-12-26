#include <stdio.h>
#include "qt_decls.h"

extern void GetFNum(ConstStr255Param name, short *family);
extern OSStatus FMGetFontFromFontFamilyInstance(FMFontFamily family, FMFontStyle style, FMFont *font,
                                                FMFontStyle *intrinsic);
extern OSStatus ATSUCreateStyle(ATSUStyle *style);
extern OSStatus ATSUDisposeStyle(ATSUStyle style);
extern OSStatus ATSUSetAttributes(ATSUStyle style, ItemCount count, const ATSUAttributeTag *tags,
                                  const ByteCount *sizes, const ATSUAttributeValuePtr *values);
extern OSStatus ATSUCreateTextLayoutWithTextPtr(ConstUniCharArrayPtr text, UniCharArrayOffset offset,
                                                UniCharCount length, UniCharCount total, ItemCount runs,
                                                const UniCharCount *run_lengths, ATSUStyle *styles,
                                                ATSUTextLayout *layout);
extern OSStatus ATSUDisposeTextLayout(ATSUTextLayout layout);
extern OSStatus ATSUSetLayoutControls(ATSUTextLayout layout, ItemCount count, const ATSUAttributeTag *tags,
                                      const ByteCount *sizes, const ATSUAttributeValuePtr *values);
extern OSStatus ATSUSetTransientFontMatching(ATSUTextLayout layout, Boolean transient);
extern OSStatus ATSUMatchFontsToText(ATSUTextLayout layout, UniCharArrayOffset start, UniCharCount length,
                                     ATSUFontID *font, UniCharArrayOffset *offset, UniCharCount *changed);
extern OSStatus ATSUDrawText(ATSUTextLayout layout, UniCharArrayOffset offset, UniCharCount length,
                             ATSUTextMeasurement x, ATSUTextMeasurement y);
extern void CGContextSetFillColor(CGContextRef context, const CGFloat *components);

enum { WIDTH = 120, HEIGHT = 40 };

static int count_red(const unsigned char *p, int from, int to)
{
    int n = 0;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = from; x < to; ++x) {
            const unsigned char *px = p + 4 * (y * WIDTH + x);
            if (px[0] > 180 && px[1] < 120 && px[2] < 120) ++n;
        }
    return n;
}

int main(void)
{
    short geneva = 0;
    GetFNum((const unsigned char *)"\006Geneva", &geneva);
    FMFont font = 0;
    OSStatus err = FMGetFontFromFontFamilyInstance(geneva, 0, &font, NULL);
    printf("font %d %d\n", (int)err, font != 0);

    ATSUStyle style = NULL;
    printf("style %d\n", (int)ATSUCreateStyle(&style));
    Fixed size = 24 << 16;
    RGBColor red = {0xFFFF, 0, 0};
    ATSUAttributeTag tags[] = {kATSUFontTag, kATSUSizeTag, kATSUColorTag};
    ByteCount sizes[] = {sizeof(font), sizeof(size), sizeof(red)};
    ATSUAttributeValuePtr values[] = {&font, &size, &red};
    printf("attributes %d\n", (int)ATSUSetAttributes(style, 3, tags, sizes, values));

    ATSUStyle bad = NULL;
    ATSUCreateStyle(&bad);
    FMFont nonsense = 0x7FFFFFF0;
    ByteCount font_size = sizeof(nonsense);
    ATSUAttributeValuePtr nonsense_value = &nonsense;
    ATSUAttributeTag font_tag = kATSUFontTag;
    printf("invalid font %d\n", (int)ATSUSetAttributes(bad, 1, &font_tag, &font_size, &nonsense_value));
    ATSUDisposeStyle(bad);

    static UniChar text[] = {'H', 'i'};
    UniCharCount run = 2;
    ATSUTextLayout layout = NULL;
    printf("layout %d\n", (int)ATSUCreateTextLayoutWithTextPtr(text, 0, 2, 2, 1, &run, &style, &layout));

    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(NULL, WIDTH, HEIGHT, 8, WIDTH * 4, rgb, kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(context, 1, 1, 1, 1);
    CGContextFillRect(context, CGRectMake(0, 0, WIDTH, HEIGHT));
    ATSUAttributeTag control = kATSUCGContextTag;
    ByteCount control_size = sizeof(context);
    ATSUAttributeValuePtr control_value = &context;
    printf("controls %d\n", (int)ATSUSetLayoutControls(layout, 1, &control, &control_size, &control_value));
    printf("transient %d\n", (int)ATSUSetTransientFontMatching(layout, true));
    ATSUFontID matched = 0;
    UniCharArrayOffset changed_offset = 99;
    UniCharCount changed_length = 99;
    printf("match %d\n", (int)ATSUMatchFontsToText(layout, 0, 2, &matched, &changed_offset, &changed_length));
    printf("draw %d\n", (int)ATSUDrawText(layout, 0, 2, 10 << 16, 10 << 16));

    const unsigned char *p = CGBitmapContextGetData(context);
    printf("red left %d, red right %d\n", count_red(p, 0, 60) > 20, count_red(p, 70, WIDTH));

    CGContextSetFillColorSpace(context, rgb);
    CGFloat blue[] = {0, 0, 1, 1};
    CGContextSetFillColor(context, blue);
    CGContextFillRect(context, CGRectMake(110, 0, 10, 10));
    const unsigned char *corner = p + 4 * ((HEIGHT - 5) * WIDTH + 115);
    printf("fill color %d %d %d\n", corner[0], corner[1], corner[2]);

    ATSUDisposeTextLayout(layout);
    ATSUDisposeStyle(style);
    return 0;
}
