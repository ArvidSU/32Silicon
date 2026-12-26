// CGFontGetGlyphsForUnichars and CGFontGetGlyphAdvancesForStyle, the CGFont calls that
// WebKit-based programs of the 10.5 and 10.6 era map text with: glyphs come from the font's
// character map and advances are the glyph advances in the given transform, rounded unless
// the style asks for subpixel positioning. Expected output is written by hand from CoreText's
// answers for the same font.
#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>

bool CGFontGetGlyphsForUnichars(CGFontRef font, const UniChar characters[], CGGlyph glyphs[], size_t count);
bool CGFontGetGlyphAdvancesForStyle(CGFontRef font, const CGAffineTransform *transform, int style,
                                    const CGGlyph glyphs[], size_t count, CGSize advances[]);
void CGFontSetShouldUseMulticache(bool on);

int main(void)
{
    CGFontSetShouldUseMulticache(true);
    CGFontRef font = CGFontCreateWithFontName(CFSTR("Helvetica"));
    printf("font %d\n", font != NULL);
    if (!font) return 0;
    UniChar text[4] = {'A', 'i', 'W', ' '};
    CGGlyph glyphs[4] = {0};
    bool all = CGFontGetGlyphsForUnichars(font, text, glyphs, 4);
    CTFontRef ct = CTFontCreateWithGraphicsFont(font, 12, NULL, NULL);
    CGGlyph expected[4] = {0};
    CTFontGetGlyphsForCharacters(ct, text, expected, 4);
    int same = 1;
    for (int k = 0; k < 4; ++k) same &= glyphs[k] == expected[k] && glyphs[k] != 0;
    printf("glyphs all %d match coretext %d\n", (int)all, same);

    CGSize ct_advances[4];
    CTFontGetAdvancesForGlyphs(ct, kCTFontOrientationHorizontal, glyphs, ct_advances, 4);
    CGAffineTransform m = CGAffineTransformMakeScale(12, 12);
    CGSize fractional[4], whole[4];
    bool ok1 = CGFontGetGlyphAdvancesForStyle(font, &m, 0xd, glyphs, 4, fractional);
    bool ok2 = CGFontGetGlyphAdvancesForStyle(font, &m, 0, glyphs, 4, whole);
    int close = 1, rounded = 1, widths = 1;
    for (int k = 0; k < 4; ++k) {
        close &= fabs(fractional[k].width - ct_advances[k].width) < 0.01 && fractional[k].height == 0;
        rounded &= whole[k].width == round(fractional[k].width);
        widths &= fractional[k].width > 1;
    }
    printf("advances %d %d match coretext %d rounded %d positive %d\n", (int)ok1, (int)ok2, close, rounded, widths);
    printf("W wider than i %d\n", fractional[2].width > fractional[1].width);
    CFRelease(ct);
    CGFontRelease(font);
    return 0;
}
