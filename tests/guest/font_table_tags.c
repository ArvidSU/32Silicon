#include <ApplicationServices/ApplicationServices.h>
#include <stdint.h>
#include <stdio.h>

static void check(const char *what, CFArrayRef tags)
{
    CFIndex n = tags ? CFArrayGetCount(tags) : 0;
    int head = 0, printable = 0;
    for (CFIndex k = 0; k < n; ++k) {
        uint32_t tag = (uint32_t)(uintptr_t)CFArrayGetValueAtIndex(tags, k);
        if (tag == 'head') head = 1;
        int ok = 1;
        for (int b = 0; b < 4; ++b) {
            unsigned ch = (tag >> (8 * b)) & 0xff;
            if (ch < 0x20 || ch > 0x7e) ok = 0;
        }
        printable += ok;
    }
    printf("%s: some %d, head %d, all printable %d\n", what, n > 0, head, n > 0 && printable == n);
    if (tags) CFRelease(tags);
}

int main(void)
{
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 12, NULL);
    check("CTFontCopyAvailableTables", CTFontCopyAvailableTables(font, kCTFontTableOptionNoOptions));
    CGFontRef graphics = CTFontCopyGraphicsFont(font, NULL);
    check("CGFontCopyTableTags", CGFontCopyTableTags(graphics));
    CGFontRelease(graphics);
    CFRelease(font);
    return 0;
}
