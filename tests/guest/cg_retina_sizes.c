// sdk: 10.6
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>

/* A game offers the sizes it finds here. On a Retina laptop they go up to the display's pixels, not only to its desktop. */
static int number(CFDictionaryRef mode, CFStringRef key)
{
    int value = 0;
    CFNumberGetValue(CFDictionaryGetValue(mode, key), kCFNumberIntType, &value);
    return value;
}

int main(void)
{
    CGDirectDisplayID display = CGMainDisplayID();
    CFArrayRef modes = CGDisplayAvailableModes(display);
    CFDictionaryRef largest = NULL;
    int desktop = 0, twice = 0;
    printf("desktop %ld x %ld\n", (long)CGDisplayPixelsWide(display), (long)CGDisplayPixelsHigh(display));
    for (CFIndex k = 0; k < CFArrayGetCount(modes); ++k) {
        CFDictionaryRef mode = CFArrayGetValueAtIndex(modes, k);
        int w = number(mode, kCGDisplayWidth), h = number(mode, kCGDisplayHeight);
        if (number(mode, kCGDisplayBitsPerPixel) != 32) continue;
        desktop += w == 1280 && h == 832;
        for (CFIndex j = 0; j < k; ++j) {
            CFDictionaryRef other = CFArrayGetValueAtIndex(modes, j);
            twice += number(other, kCGDisplayWidth) == w && number(other, kCGDisplayHeight) == h && number(other, kCGDisplayBitsPerPixel) == 32;
        }
        if (!largest || w * h > number(largest, kCGDisplayWidth) * number(largest, kCGDisplayHeight)) largest = mode;
    }
    printf("largest %d x %d, desktop size listed %d, listed twice %d\n", number(largest, kCGDisplayWidth), number(largest, kCGDisplayHeight), desktop, twice);
    CGDisplayCapture(display);
    printf("switch %d: now %ld x %ld\n", (int)CGDisplaySwitchToMode(display, largest), (long)CGDisplayPixelsWide(display), (long)CGDisplayPixelsHigh(display));
    CGDisplayRelease(display);
    printf("released: %ld x %ld\n", (long)CGDisplayPixelsWide(display), (long)CGDisplayPixelsHigh(display));
    return 0;
}
