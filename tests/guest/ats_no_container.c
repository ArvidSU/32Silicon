// sdk: 10.6
// Valve's games activate their fonts without asking for the container.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    static const char *const paths[] = {"/System/Library/Fonts/Supplemental/Arial.ttf", "/Library/Fonts/Arial.ttf"};
    FSRef ref;
    OSStatus err = fnfErr;
    const char *path = NULL;
    for (int k = 0; k < 2 && err; ++k) err = FSPathMakeRef((const UInt8 *)(path = paths[k]), &ref, NULL);
    printf("file %d\n", (int)err);
    printf("from a file %d\n", (int)ATSFontActivateFromFileReference(&ref, kATSFontContextLocal, kATSFontFormatUnspecified,
                                                                    NULL, kATSOptionFlagsDefault, NULL));
    FILE *f = fopen(path, "rb");
    char *data = malloc(1 << 21);
    size_t size = f ? fread(data, 1, 1 << 21, f) : 0;
    printf("from memory %d\n", (int)ATSFontActivateFromMemory(data, size, kATSFontContextLocal, kATSFontFormatUnspecified,
                                                             NULL, kATSOptionFlagsDefault, NULL));
    return 0;
}
