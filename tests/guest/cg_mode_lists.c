// sdk: 10.6
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>

static int number(CFDictionaryRef mode, CFStringRef key)
{
    int value = 0;
    CFNumberGetValue(CFDictionaryGetValue(mode, key), kCFNumberIntType, &value);
    return value;
}

static CGDisplayModeRef find(CFArrayRef modes, int w, int h)
{
    for (CFIndex k = 0; k < CFArrayGetCount(modes); ++k) {
        CGDisplayModeRef mode = (CGDisplayModeRef)CFArrayGetValueAtIndex(modes, k);
        if ((int)CGDisplayModeGetWidth(mode) == w && (int)CGDisplayModeGetHeight(mode) == h) return mode;
    }
    return NULL;
}

/* A program of 10.6 looks through one list, an older one through the other: the same sizes are there to switch to. */
int main(void)
{
    CGDirectDisplayID display = CGMainDisplayID();
    int wide = (int)CGDisplayPixelsWide(display), high = (int)CGDisplayPixelsHigh(display);
    CFArrayRef old = CGDisplayAvailableModes(display), new = CGDisplayCopyAllDisplayModes(display, NULL);
    int fit = 0, missing = 0, bad = 0;
    CGDisplayCapture(display);
    for (CFIndex k = 0; k < CFArrayGetCount(old); ++k) {
        CFDictionaryRef entry = CFArrayGetValueAtIndex(old, k);
        int w = number(entry, kCGDisplayWidth), h = number(entry, kCGDisplayHeight);
        if (number(entry, kCGDisplayBitsPerPixel) != 32 || w > wide || h > high) continue;
        ++fit;
        CGDisplayModeRef mode = find(new, w, h);
        if (!mode) {
            ++missing;
            continue;
        }
        CFStringRef encoding = CGDisplayModeCopyPixelEncoding(mode);
        int good = CFEqual(encoding, CFSTR(IO32BitDirectPixels)) && (CGDisplayModeGetIOFlags(mode) & 1) &&
                   CGDisplayModeGetRefreshRate(mode) >= 0 && CGDisplayModeGetRefreshRate(mode) < 1000;
        CFRelease(encoding);
        CGDisplayModeRetain(mode);
        good = good && CGDisplaySetDisplayMode(display, mode, NULL) == kCGErrorSuccess;
        CGDisplayModeRelease(mode);
        good = good && (int)CGDisplayPixelsWide(display) == w && (int)CGDisplayPixelsHigh(display) == h;
        CGDisplayModeRef now = CGDisplayCopyDisplayMode(display);
        good = good && (int)CGDisplayModeGetWidth(now) == w && (int)CGDisplayModeGetHeight(now) == h;
        CGDisplayModeRelease(now);
        bad += !good;
    }
    printf("some sizes %d, missing %d, bad %d\n", fit > 4, missing, bad);

    CGDisplayModeRef mode = find(new, 800, 600);
    CGDisplayConfigRef config;
    printf("800x600 %d, begin %d", mode != NULL, CGBeginDisplayConfiguration(&config));
    printf(", configure %d", CGConfigureDisplayWithDisplayMode(config, display, mode, NULL));
    printf(", complete %d", CGCompleteDisplayConfiguration(config, kCGConfigureForAppOnly));
    printf(", now %dx%d\n", (int)CGDisplayPixelsWide(display), (int)CGDisplayPixelsHigh(display));
    CFRelease(new);
    CGDisplayRelease(display);
    printf("back %d\n", (int)CGDisplayPixelsWide(display) == wide);
    return 0;
}
