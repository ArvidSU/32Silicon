// sdk: 10.6
// The system font is found again by the name it gives, as Firefox does.
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>

int main(void)
{
    CTFontRef system = CTFontCreateUIFontForLanguage(kCTFontSystemFontType, 13, NULL);
    CFStringRef name = CTFontCopyPostScriptName(system);
    CGFontRef font = CGFontCreateWithFontName(name);
    printf("system font by name: %s\n", font && CGFontGetNumberOfGlyphs(font) > 100 ? "found" : "missing");
    printf("unknown name: %s\n", CGFontCreateWithFontName(CFSTR("No Such Font 32")) ? "found" : "missing");
    return 0;
}
