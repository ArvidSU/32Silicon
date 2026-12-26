#include <ApplicationServices/ApplicationServices.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>

typedef bool (*glyphs_for_unichars)(CGFontRef, const UniChar *, CGGlyph *, size_t);

static void check(const char *name, CGFontRef font, const CGGlyph *expected, const UniChar *text, size_t count)
{
    glyphs_for_unichars f = (glyphs_for_unichars)dlsym(RTLD_DEFAULT, name);
    printf("%s found %d\n", name, f != NULL);
    if (!f) return;
    CGGlyph glyphs[8] = {0};
    bool ok = f(font, text, glyphs, count);
    int same = 1, nonzero = 1;
    for (size_t k = 0; k < count; ++k) {
        same &= glyphs[k] == expected[k];
        nonzero &= glyphs[k] != 0;
    }
    printf("%s ok %d same as CoreText %d nonzero %d\n", name, ok, same, nonzero);
    UniChar one = 'g';
    CGGlyph single = 0;
    f(font, &one, &single, 1);
    printf("%s one at a time %d\n", name, single == expected[2]);
}

int main(void)
{
    CTFontRef text = CTFontCreateWithName(CFSTR("Helvetica"), 12, NULL);
    CGFontRef font = CTFontCopyGraphicsFont(text, NULL);
    const UniChar chars[] = {'A', 'b', 'g', '7', 0x00e9};
    CGGlyph expected[5] = {0};
    CTFontGetGlyphsForCharacters(text, chars, expected, 5);
    check("CGFontGetGlyphsForUnichars", font, expected, chars, 5);
    check("CGFontGetGlyphsForUnicodes", font, expected, chars, 5);
    CGFontRelease(font);
    CFRelease(text);
    return 0;
}
